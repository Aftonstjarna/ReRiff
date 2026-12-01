#!/usr/bin/env python3
"""Read the latest ReRiff client state from logs/ReRiff-game.log.

This is the read-only phase of the development inspect bridge. It turns the
existing trace lines into one JSON object so a playtest can be checked without
grepping a large log. It does not send input or capture screenshots.
"""
import argparse
import json
import re
from pathlib import Path

PREFIX = re.compile(r"^\[([^\]]+)\] \[[^\]]*\] (.*)$")
TRACK = re.compile(
    r"^Track prewarm: manager=(\S+) road=(\S+) track_len=([0-9.]+) "
    r"strips=(\d+) progress=([0-9.]+) main_cursor=(-?\d+) total=(-?\d+) "
    r"chunks=(\d+)"
)
CHUNKS = re.compile(r"^Road chunks built: range=(-?\d+)\.\.(-?\d+) total_blocks=(\d+) added=(\d+) all=(\d+)")
RELEASE = re.compile(r"^Retention release window: ([0-9.]+) world units")
TRACE = re.compile(r"^Culling trace frame (\d+) (.*)")
OCCLUDERS = re.compile(r"occluders=(\d+)/(\d+)/(\d+)")
STRIP = re.compile(
    r"^Culling strip type=(\d+) pool=(\d+) mesh_v=(\d+) mesh_t=(\d+) "
    r"mesh_visible=(\d+) cursor=(-?\d+)"
)
ALIAS = re.compile(r"^Custom string alias: ([^=]+)=(.*)\.$")
SKIPPED = re.compile(r"^(Road chunks skipped|.*REFUSED.*)")
FAILED = re.compile(r"(?i)(failed;|: failed|refused:)")
NUMBER = re.compile(r"(\w+)=(\S+)")


def _number(value):
    value = value.strip().rstrip(".;")
    try:
        return int(value)
    except ValueError:
        try:
            return float(value)
        except ValueError:
            return value


def _kv(message):
    return {key: _number(value) for key, value in NUMBER.findall(message)}


def parse_log(path):
    state = {
        "log": str(path),
        "updated": None,
        "track": None,
        "retention": None,
        "road_chunks": None,
        "release_window_world": None,
        "culling": None,
        "strips": {},
        "aliases": {},
        "warnings": [],
        "post_track_warnings": [],
    }
    with open(path, "r", encoding="utf-8", errors="replace") as handle:
        for raw in handle:
            line = raw.rstrip("\r\n")
            match = PREFIX.match(line)
            if match:
                timestamp, message = match.groups()
                state["updated"] = timestamp
            else:
                message = line
            message = message.strip()
            if not message:
                continue

            if message.startswith("Track prewarm:"):
                found = TRACK.match(message)
                if found:
                    state["track"] = {
                        "manager": found.group(1),
                        "road": found.group(2),
                        "track_len": float(found.group(3)),
                        "strips": int(found.group(4)),
                        "progress": float(found.group(5)),
                        "main_cursor": int(found.group(6)),
                        "total_blocks": int(found.group(7)),
                        "chunks": int(found.group(8)),
                    }
                    state["post_track_warnings"] = []
                continue

            if message.startswith("Track visual retention tier="):
                values = _kv(message)
                window = re.search(r"window=(\d+) behind \+ (\d+) ahead", message)
                if window:
                    values["window_behind"] = int(window.group(1))
                    values["window_ahead"] = int(window.group(2))
                state["retention"] = values
                continue

            if message.startswith("Road chunks built:"):
                found = CHUNKS.match(message)
                if found:
                    state["road_chunks"] = {
                        "range_start": int(found.group(1)),
                        "range_end": int(found.group(2)),
                        "total_blocks": int(found.group(3)),
                        "added": int(found.group(4)),
                        "all": int(found.group(5)),
                    }
                continue

            if message.startswith("Retention release window:"):
                found = RELEASE.match(message)
                if found:
                    state["release_window_world"] = float(found.group(1))
                continue

            if message.startswith("Culling trace frame "):
                found = TRACE.match(message)
                if found:
                    values = _kv(found.group(2))
                    occluders = OCCLUDERS.search(found.group(2))
                    if occluders:
                        values["occluders"] = {
                            "buildings": int(occluders.group(1)),
                            "foreign_blocks": int(occluders.group(2)),
                            "chunks": int(occluders.group(3)),
                        }
                    state["culling"] = {"frame": int(found.group(1)), **values}
                continue

            if message.startswith("Culling strip type="):
                found = STRIP.match(message)
                if found:
                    key = found.group(1)
                    state["strips"].setdefault(key, {})
                    state["strips"][key].update({
                        "pool": int(found.group(2)),
                        "mesh_v": int(found.group(3)),
                        "mesh_t": int(found.group(4)),
                        "mesh_visible": int(found.group(5)),
                        "cursor": int(found.group(6)),
                    })
                continue

            if message.startswith("Custom string alias:"):
                found = ALIAS.match(message)
                if found:
                    state["aliases"][found.group(1).strip()] = found.group(2)
                continue

            if SKIPPED.match(message) or FAILED.search(message):
                warning = {"time": state["updated"], "line": message}
                state["warnings"].append(warning)
                state["post_track_warnings"].append(warning)
                state["warnings"] = state["warnings"][-50:]
                state["post_track_warnings"] = state["post_track_warnings"][-50:]

    return state


def check_state(state):
    problems = []
    if not state["track"]:
        problems.append("no Track prewarm line")
    elif state["road_chunks"] and state["road_chunks"]["all"] != state["track"]["chunks"]:
        problems.append(
            "road chunk count %d does not match prewarm chunks %d"
            % (state["road_chunks"]["all"], state["track"]["chunks"])
        )
    for warning in state["post_track_warnings"]:
        text = warning["line"]
        if "Road chunks skipped" in text:
            problems.append("road chunks skipped after the latest prewarm: " + text)
        elif "REFUSED" in text or "refused" in text:
            problems.append("patch refusal after the latest prewarm: " + text)
    return problems


def summary(state):
    track = state["track"] or {}
    retention = state["retention"] or {}
    culling = state["culling"] or {}
    occluders = culling.get("occluders", {})
    lines = [
        "track: %s m, %s blocks, %s chunks" % (
            track.get("track_len", "?"), track.get("total_blocks", "?"), track.get("chunks", "?")),
        "retention: tier=%s window=%s behind + %s ahead" % (
            retention.get("tier", "?"), retention.get("window_behind", "?"), retention.get("window_ahead", "?")),
        "occluders: buildings=%s foreign=%s chunks=%s" % (
            occluders.get("buildings", "?"), occluders.get("foreign_blocks", "?"), occluders.get("chunks", "?")),
        "aliases: %d; warnings: %d; updated: %s" % (
            len(state["aliases"]), len(state["warnings"]), state["updated"] or "?"),
    ]
    return "\n".join(lines)


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--log", default="logs/ReRiff-game.log", help="path to ReRiff-game.log")
    parser.add_argument("--json", action="store_true", help="print the parsed state as JSON")
    parser.add_argument("--check", action="store_true", help="exit non-zero on chunk loss or a patch refusal")
    args = parser.parse_args(argv)

    path = Path(args.log)
    if not path.is_file():
        parser.error("log not found: %s" % path)
    state = parse_log(path)

    if args.check:
        problems = check_state(state)
        for problem in problems:
            print("FAIL: " + problem)
        if problems:
            return 1
        print("PASS: no skipped road chunks or patch refusals")
        return 0
    if args.json:
        print(json.dumps(state, indent=2, sort_keys=True))
    else:
        print(summary(state))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
