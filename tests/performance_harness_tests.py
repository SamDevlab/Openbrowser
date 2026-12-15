import importlib.util
import json
import tempfile
import unittest
from pathlib import Path


SCRIPT = Path(__file__).resolve().parents[1] / "scripts" / "performance_harness.py"
SPEC = importlib.util.spec_from_file_location("performance_harness", SCRIPT)
assert SPEC is not None and SPEC.loader is not None
harness = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(harness)


class PerformanceHarnessTests(unittest.TestCase):
    def test_native_clock_selection_matches_python_clock(self):
        self.assertEqual(harness.native_clock_name("win32", "GetTickCount64()"), "windows_tick")
        self.assertEqual(harness.native_clock_name("win32", "QueryPerformanceCounter()"), "windows_qpc")
        self.assertEqual(harness.native_clock_name("linux", "clock_gettime(CLOCK_MONOTONIC)"), "posix_monotonic")
        self.assertEqual(harness.native_clock_name("win32", "unknown"), "")
        self.assertEqual(harness.native_clock_name("darwin", "mach_absolute_time()"), "")

    def test_process_tree_follows_all_descendants_without_duplicates(self):
        processes = {
            10: {"parent_pid": 1},
            11: {"parent_pid": 10},
            12: {"parent_pid": 10},
            13: {"parent_pid": 11},
            20: {"parent_pid": 1},
        }
        self.assertEqual(harness.process_tree_pids(processes, 10), [10, 11, 12, 13])

    def test_aggregate_tree_sums_available_metrics(self):
        processes = {
            10: {"parent_pid": 1, "rss_bytes": 100, "pss_bytes": 70, "private_bytes": 50, "cpu_ticks": 3},
            11: {"parent_pid": 10, "rss_bytes": 200, "pss_bytes": None, "private_bytes": 120, "cpu_ticks": 7},
        }
        self.assertEqual(
            harness.aggregate_tree(processes, 10),
            {
                "pids": [10, 11],
                "process_count": 2,
                "rss_bytes": 300,
                "pss_bytes": 70,
                "private_bytes": 170,
                "cpu_ticks": 10,
            },
        )

    def test_linux_proc_reader_extracts_tree_memory_and_cpu(self):
        with tempfile.TemporaryDirectory() as tmp:
            proc_root = Path(tmp)
            process = proc_root / "123"
            process.mkdir()
            # stat fields after ')' start at field 3 (state); utime/stime are
            # fields 14 and 15, indexed 11 and 12 in this suffix.
            (process / "stat").write_text("123 (fixture process) S 1 " + " ".join(
                ["0"] * 9 + ["42", "8"] + ["0"] * 10
            ), encoding="utf-8")
            (process / "status").write_text("Name:\tfixture\nVmRSS:\t64 kB\n", encoding="utf-8")
            (process / "smaps_rollup").write_text(
                "Pss: 40 kB\nPrivate_Clean: 10 kB\nPrivate_Dirty: 20 kB\n",
                encoding="utf-8",
            )
            result = harness._linux_processes(proc_root)[123]
            self.assertEqual(result["parent_pid"], 1)
            self.assertEqual(result["cpu_ticks"], 50)
            self.assertEqual(result["rss_bytes"], 64 * 1024)
            self.assertEqual(result["pss_bytes"], 40 * 1024)
            self.assertEqual(result["private_bytes"], 30 * 1024)

    def test_event_summary_reports_first_startup_and_tab_count(self):
        events = [
            {"event": "startup_complete", "monotonic_ns": 1_500_000_000},
            {"event": "tab_created", "monotonic_ns": 2_000_000_000},
            {"event": "tab_created", "monotonic_ns": 2_500_000_000},
        ]
        summary = harness.summarize_events(events, 1_000_000_000)
        self.assertEqual(summary["startup_complete_ms"], 500)
        self.assertEqual(summary["tab_created_ms"], 1000)
        self.assertEqual(summary["tab_created_count"], 2)
        self.assertIsNone(summary["session_restored_ms"])

    def test_read_events_ignores_invalid_files(self):
        with tempfile.TemporaryDirectory() as tmp:
            event_dir = Path(tmp)
            (event_dir / "valid.json").write_text(
                json.dumps({"event": "render_complete", "monotonic_ns": 42}),
                encoding="utf-8",
            )
            (event_dir / "broken.json").write_text("{", encoding="utf-8")
            (event_dir / "ignored.json").write_text(
                json.dumps({"event": "unknown", "monotonic_ns": 12}), encoding="utf-8"
            )
            self.assertEqual(
                harness.read_events(event_dir),
                [{"event": "render_complete", "monotonic_ns": 42}],
            )


if __name__ == "__main__":
    unittest.main()
