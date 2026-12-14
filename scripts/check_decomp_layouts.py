#!/usr/bin/env python3
"""Verify ExperimentalMenu/game_layouts.h offsets stay synced with RiffRacerDecomp."""
from __future__ import annotations

import argparse
import os
from pathlib import Path
import re
import sys

ROOT = Path(__file__).resolve().parents[1]

OFFSET_ASSERT_RE = re.compile(
    r'RR_LAYOUT_ASSERT\(\s*offsetof\(\s*(\w+)\s*,\s*(\w+)\s*\)\s*==\s*(0x[0-9a-fA-F]+|\d+)\s*,'
)
SIZE_ASSERT_RE = re.compile(
    r'RR_LAYOUT_ASSERT\(\s*sizeof\(\s*(\w+)\s*\)\s*==\s*(0x[0-9a-fA-F]+|\d+)\s*,'
)


def _parse_c_layouts(header: Path) -> tuple[dict[tuple[str, str], int], dict[str, int]]:
    text = header.read_text(encoding="utf-8")
    offsets: dict[tuple[str, str], int] = {}
    sizes: dict[str, int] = {}
    for struct_name, field_name, val in OFFSET_ASSERT_RE.findall(text):
        offsets[(struct_name, field_name)] = int(val, 0)
    for struct_name, val in SIZE_ASSERT_RE.findall(text):
        sizes[struct_name] = int(val, 0)
    return offsets, sizes


def _parse_ui_constants(ui_hpp: Path) -> dict[str, int]:
    text = ui_hpp.read_text(encoding="utf-8")
    consts: dict[str, int] = {}
    for name, val in re.findall(
        r"inline constexpr std::uint32_t\s+(k\w+)\s*=\s*(0x[0-9a-fA-F]+|\d+)u?;",
        text,
    ):
        consts[name] = int(val, 0)
    return consts


def _parse_cpp_static_asserts(hpp: Path) -> tuple[dict[tuple[str, str], int], dict[str, int]]:
    text = hpp.read_text(encoding="utf-8")
    offsets: dict[tuple[str, str], int] = {}
    sizes: dict[str, int] = {}
    for struct_name, field_name, val in re.findall(
        r"static_assert\(\s*offsetof\(\s*(\w+)\s*,\s*(\w+)\s*\)\s*==\s*(0x[0-9a-fA-F]+|\d+)\s*,",
        text,
    ):
        offsets[(struct_name, field_name)] = int(val, 0)
    for struct_name, val in re.findall(
        r"static_assert\(\s*sizeof\(\s*(\w+)\s*\)\s*==\s*(0x[0-9a-fA-F]+|\d+)\s*,",
        text,
    ):
        sizes[struct_name] = int(val, 0)
    return offsets, sizes


def _parse_render_field_comments(render_hpp: Path) -> dict[str, int]:
    text = render_hpp.read_text(encoding="utf-8")
    fields: dict[str, int] = {}
    for name, val in re.findall(
        r"^\s*(?:const\s+)?[\w:<>]+\*?\s+(\w+)(?:\[\d+\])*\s*(?:=\s*[^;]+|\{\})?;\s*//\s*\+(0x[0-9a-fA-F]+)",
        text,
        re.MULTILINE,
    ):
        fields[name] = int(val, 0)
    return fields


def _parse_struct_field_comments(hpp: Path, struct_name: str) -> dict[str, int]:
    text = hpp.read_text(encoding="utf-8")
    m = re.search(rf"struct\s+{re.escape(struct_name)}\s*\{{(.*?)\n\}};", text, re.DOTALL)
    if not m:
        return {}
    fields: dict[str, int] = {}
    for name, val in re.findall(
        r"^\s*(?:const\s+)?[\w:<>]+\*?\s+(\w+)(?:\[\d+\])*\s*(?:=\s*[^;]+|\{\})?;\s*//\s*\+(0x[0-9a-fA-F]+)",
        m.group(1),
        re.MULTILINE,
    ):
        fields[name] = int(val, 0)
    return fields


def verify_against_decomp(root: Path, decomp_dir: Path) -> list[str]:
    header = root / "ExperimentalMenu" / "game_layouts.h"
    if not header.is_file():
        return [f"missing {header}"]

    ui_hpp = decomp_dir / "Decomp" / "recovered" / "subsystems" / "ui" / "ui.hpp"
    render_hpp = decomp_dir / "Decomp" / "recovered" / "subsystems" / "render" / "render.hpp"
    decode_hpp = decomp_dir / "Decomp" / "recovered" / "subsystems" / "decode_worker" / "decode_worker.hpp"
    types_hpp = decomp_dir / "Decomp" / "recovered" / "subsystems" / "common" / "types.hpp"
    input_font_hpp = decomp_dir / "Decomp" / "recovered" / "subsystems" / "input_font" / "input_font.hpp"

    for req in (ui_hpp, render_hpp, decode_hpp, types_hpp, input_font_hpp):
        if not req.is_file():
            return [f"missing decomp header: {req}"]

    c_offsets, c_sizes = _parse_c_layouts(header)
    ui_consts = _parse_ui_constants(ui_hpp)
    sprite_mgr_fields = _parse_struct_field_comments(ui_hpp, "UiSpriteManager")
    types_offsets, types_sizes = _parse_cpp_static_asserts(types_hpp)
    decode_offsets, decode_sizes = _parse_cpp_static_asserts(decode_hpp)
    font_offsets, font_sizes = _parse_cpp_static_asserts(input_font_hpp)
    render_fields = _parse_render_field_comments(render_hpp)

    errors: list[str] = []

    def check_offset(c_pair: tuple[str, str], expected: int | None, label: str) -> None:
        actual = c_offsets.get(c_pair)
        if actual is None:
            errors.append(f"game_layouts.h missing offsetof({c_pair[0]}, {c_pair[1]})")
        elif expected is None:
            errors.append(f"decomp missing expected constant for {label}")
        elif actual != expected:
            errors.append(f"drift: {c_pair[0]}.{c_pair[1]} is {hex(actual)}, expected {hex(expected)} ({label})")

    def check_size(c_name: str, expected: int | None, label: str) -> None:
        actual = c_sizes.get(c_name)
        if actual is None:
            errors.append(f"game_layouts.h missing sizeof({c_name})")
        elif expected is None:
            errors.append(f"decomp missing expected sizeof for {label}")
        elif actual != expected:
            errors.append(f"drift: sizeof({c_name}) is {hex(actual)}, expected {hex(expected)} ({label})")

    check_size("RrInlineNarrowText", types_sizes.get("InlineNarrowText"), "types.hpp InlineNarrowText")
    check_size("RrDecodeWorkerThread", decode_sizes.get("DecodeWorkerThread"), "decode_worker.hpp DecodeWorkerThread")
    check_size("RrFontGlyph", font_sizes.get("FontGlyph"), "input_font.hpp FontGlyph")

    ui_map = {
        ("RrUiItem", "id"): "kUiItemIdOffset",
        ("RrUiItem", "parent"): "kUiItemParentOffset",
        ("RrUiItem", "x"): "kUiItemPosOffset",
        ("RrUiItem", "width"): "kUiItemSizeOffset",
        ("RrUiItem", "shortcut_mask"): "kUiItemButtonId40Offset",
        ("RrUiItem", "scale_x"): "kUiItemScaleOffset",
        ("RrUiItem", "dirty_flags"): "kUiItemDirtyFlagsOffset",
        ("RrUiItem", "flags"): "kUiItemFlagsOffset",
        ("RrUiItem", "children_begin"): "kUiItemChildrenOffset",
        ("RrUiItem", "font_object"): "kUiItemFontObjectOffset",
        ("RrUiScreen", "root_item"): "kUiScreenRootItemOffset",
        ("RrUiScreen", "focused_item"): "kUiScreenFocusedItemOffset",
    }
    for c_pair, kname in ui_map.items():
        check_offset(c_pair, ui_consts.get(kname), f"ui.hpp {kname}")

    check_offset(
        ("RrUiSpriteManager", "definitions"),
        sprite_mgr_fields.get("definitions"),
        "ui.hpp UiSpriteManager.definitions",
    )
    check_offset(
        ("RrUiSpriteManager", "definition_count"),
        sprite_mgr_fields.get("definition_count"),
        "ui.hpp UiSpriteManager.definition_count",
    )
    check_offset(
        ("RrFont", "begin"),
        font_offsets.get(("Font", "begin")),
        "input_font.hpp Font.begin",
    )

    decode_map = {
        ("RrDecodeWorkerThread", "priority"): "priority",
        ("RrDecodeWorkerThread", "thread_handle"): "thread_handle",
        ("RrDecodeWorkerThread", "thread_id"): "thread_id",
        ("RrDecodeWorkerThread", "request_event"): "request_event",
        ("RrDecodeWorkerThread", "idle_event"): "idle_event",
        ("RrDecodeWorkerThread", "stop"): "stop",
        ("RrDecodeWorkerThread", "path"): "text",
        ("RrDecodeWorkerThread", "target_rate"): "unknown_38",
        ("RrDecodeWorkerThread", "title"): "unknown_4c",
    }
    for c_pair, cpp_field in decode_map.items():
        check_offset(c_pair, decode_offsets.get(("DecodeWorkerThread", cpp_field)), f"DecodeWorkerThread.{cpp_field}")

    render_map = {
        ("RrGraphicsBackend", "d3d_device"): "device_78",
        ("RrGraphicsBackend", "presentation_interval"): "presentation_interval",
        ("RrGraphicsBackend", "active_buffer_index"): "active_buffer_index_488",
        ("RrGraphicsBackend", "frame_interval_ms"): "frame_interval_ms_4b4",
        ("RrGraphicsBackend", "last_frame_qpc_lo"): "last_frame_qpc_lo_4c0",
        ("RrGraphicsBackend", "frame_ticks"): "frame_ticks_4c8",
        ("RrGraphicsBackend", "elapsed_time"): "elapsed_time_4cc",
        ("RrGraphicsBackend", "frame_steps"): "frame_steps_4d0",
        ("RrGraphicsBackend", "last_frame_steps"): "last_frame_steps_4d8",
        ("RrGraphicsBackend", "last_frame_ms"): "last_frame_ms_b90",
    }
    for c_pair, rfield in render_map.items():
        check_offset(c_pair, render_fields.get(rfield), f"render.hpp {rfield}")

    return errors


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--root", type=Path, default=ROOT)
    parser.add_argument("--decomp-dir", type=Path, default=None)
    parser.add_argument("--require", action="store_true", help="Fail if decomp directory is unavailable")
    args = parser.parse_args()

    decomp = args.decomp_dir
    if decomp is None:
        env = os.environ.get("RERIFF_DECOMP_DIR", "").strip()
        if env:
            decomp = Path(env)

    if decomp is None or not decomp.is_dir():
        msg = "RERIFF_DECOMP_DIR unset or missing; skipping decomp layout sync check."
        if args.require:
            print(f"ERROR: {msg}", file=sys.stderr)
            return 1
        print(msg)
        return 0

    errors = verify_against_decomp(args.root.resolve(), decomp.resolve())
    if errors:
        for err in errors:
            print(f"ERROR: {err}", file=sys.stderr)
        return 1
    print("PASS: ExperimentalMenu/game_layouts.h matches RiffRacerDecomp headers.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
