"""Unit tests for the read-only ReRiff game-state log inspector."""
import importlib.util
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SPEC = importlib.util.spec_from_file_location("inspect_game_state", ROOT / "scripts/inspect_game_state.py")
INSPECT = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(INSPECT)

FIXTURE = """\
[2026-11-28T18:59:00.000Z] [engine_menu] Road chunks skipped: live road visual is not readable.
[2026-11-28T19:00:54.059Z] [engine_menu] Track visual retention tier=10; trace=1; block retention=1; wall retention=1; release window=1; buildings=retained; occluders=on; large pool=1024; window=512 behind + 512 ahead.
[2026-11-28T19:01:29.979Z] [engine_menu] Retention release window: 2067.1 world units.
[2026-11-28T19:01:30.072Z] [engine_menu] Road chunks built: range=0..48627 total_blocks=5403 added=97 all=97.
[2026-11-28T19:01:30.072Z] [engine_menu] Track prewarm: manager=578D3150 road=45D53890 track_len=21814.1 strips=11 progress=0.0008 main_cursor=220 total=5403 chunks=97.
[2026-11-28T19:01:31.000Z] [engine_menu] Custom string alias: alfpack10_pat=Bun.
[2026-11-28T19:01:32.000Z] [engine_menu] Culling strip type=13 pool=127 mesh_v=0 mesh_t=0 mesh_visible=0 cursor=808.
[2026-11-28T19:01:33.353Z] [engine_menu] Culling trace frame 15480 manager=32D5F1C8 volumes=0 valid=0 forced=0 props=12 prop_forced=12 ramps=12 ramp_forced=2 strips=11 blocks=678 block_forced=676 block_span=18.000..783.000 block_unique=366 block_dup=312 cuboids=0 segments=136 paused=0 occluders=0/0/3
"""


class InspectGameStateTest(unittest.TestCase):
    def parse(self, text):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "ReRiff-game.log"
            path.write_text(text, encoding="utf-8")
            return INSPECT.parse_log(path)

    def test_latest_track_state(self):
        state = self.parse(FIXTURE)
        track = state["track"]
        self.assertEqual(track["track_len"], 21814.1)
        self.assertEqual(track["total_blocks"], 5403)
        self.assertEqual(track["chunks"], 97)
        self.assertEqual(state["retention"]["tier"], 10)
        self.assertEqual(state["retention"]["window_behind"], 512)
        self.assertEqual(state["retention"]["window_ahead"], 512)
        self.assertEqual(state["release_window_world"], 2067.1)
        self.assertEqual(state["road_chunks"]["all"], 97)
        self.assertEqual(state["culling"]["occluders"], {"buildings": 0, "foreign_blocks": 0, "chunks": 3})
        self.assertEqual(state["strips"]["13"]["cursor"], 808)
        self.assertEqual(state["aliases"]["alfpack10_pat"], "Bun")
        self.assertEqual(state["updated"], "2026-11-28T19:01:33.353Z")

    def test_warning_before_the_latest_prewarm_is_not_a_current_failure(self):
        state = self.parse(FIXTURE)
        self.assertEqual(INSPECT.check_state(state), [])

    def test_skipped_chunk_after_the_latest_prewarm_fails(self):
        state = self.parse(FIXTURE + "[2026-11-28T19:02:00.000Z] [engine_menu] Road chunks skipped: capture mesh is not readable.\n")
        problems = INSPECT.check_state(state)
        self.assertEqual(len(problems), 1)
        self.assertIn("road chunks skipped", problems[0])

    def test_refusal_after_the_latest_prewarm_fails(self):
        state = self.parse(FIXTURE + "[2026-11-28T19:02:00.000Z] [engine_menu] Track ctor relocation refused: in-image range is not zero at +860.\n")
        problems = INSPECT.check_state(state)
        self.assertEqual(len(problems), 1)
        self.assertIn("patch refusal", problems[0])

    def test_chunk_count_mismatch_fails(self):
        state = self.parse(FIXTURE.replace("total_blocks=5403 added=97 all=97", "total_blocks=5403 added=96 all=96"))
        problems = INSPECT.check_state(state)
        self.assertEqual(len(problems), 1)
        self.assertIn("does not match prewarm chunks", problems[0])


if __name__ == "__main__":
    unittest.main()
