"""Measure isolated CEF startup and three-tab session restoration on Windows."""

import argparse
import ctypes
from ctypes import wintypes
import hashlib
import http.server
import json
import os
from pathlib import Path
import platform
import statistics
import subprocess
import sys
import threading
import time
import uuid

from performance_harness import _sample_process_tree, native_clock_name, read_events, summarize_events


def window_for_pid(pid):
    user = ctypes.WinDLL("user32", use_last_error=True)
    callback_type = ctypes.WINFUNCTYPE(wintypes.BOOL, wintypes.HWND, wintypes.LPARAM)
    user.EnumWindows.argtypes = [callback_type, wintypes.LPARAM]
    user.GetWindowThreadProcessId.argtypes = [wintypes.HWND, ctypes.POINTER(wintypes.DWORD)]
    user.IsWindowVisible.argtypes = [wintypes.HWND]
    found = []

    @callback_type
    def visit(hwnd, _):
        owner = wintypes.DWORD()
        user.GetWindowThreadProcessId(hwnd, ctypes.byref(owner))
        if owner.value == pid and user.IsWindowVisible(hwnd):
            found.append(hwnd)
        return True

    user.EnumWindows(visit, 0)
    return found[0] if found else None


def close_owned(process, hwnd):
    if process.poll() is not None:
        return process.returncode == 0
    if hwnd:
        user = ctypes.WinDLL("user32", use_last_error=True)
        user.PostMessageW.argtypes = [wintypes.HWND, wintypes.UINT, wintypes.WPARAM, wintypes.LPARAM]
        user.PostMessageW(hwnd, 0x0010, 0, 0)  # WM_CLOSE
        try:
            return process.wait(timeout=20) == 0
        except subprocess.TimeoutExpired:
            pass
    # Only the process tree started by this benchmark is targeted.
    if process.poll() is None:
        try:
            subprocess.run(["taskkill", "/PID", str(process.pid), "/T", "/F"],
                           capture_output=True, timeout=15, check=False)
        except subprocess.TimeoutExpired:
            pass
    if process.poll() is None:
        process.kill()
    process.wait(timeout=10)
    return False


def history_contains(path, urls):
    try:
        entries = json.loads(path.read_text(encoding="utf-8"))["entries"]
        return set(urls).issubset({entry["url"] for entry in entries})
    except (OSError, ValueError, KeyError, TypeError):
        return False


def distribution(values):
    ordered = sorted(values)
    if not ordered:
        return None
    return {"min": ordered[0], "median": statistics.median(ordered),
            "p95": ordered[(95 * len(ordered) + 99) // 100 - 1], "max": ordered[-1]}


def launch(executable, profile, session, urls, restore, allow_forced):
    env = os.environ.copy()
    env["OPENBROWSER_NONINTERACTIVE"] = "1"
    run_dir = profile / ("restore-events" if restore else "startup-events")
    event_dir = run_dir / "events"
    event_dir.mkdir(parents=True)
    env["OPENBROWSER_PERF_RUN_DIR"] = str(run_dir)
    env["OPENBROWSER_PERF_CLOCK"] = native_clock_name(
        sys.platform, time.get_clock_info("monotonic").implementation)
    command = [str(executable), "--disable-gpu", "--disable-background-networking",
               "--disable-component-update", "--storage-dir=" + str(profile),
               "--session-file=" + str(session)]
    if not restore:
        command.append("--url=" + urls[0])
    launch_ns = time.monotonic_ns()
    started = time.perf_counter()
    process = subprocess.Popen(command, env=env, cwd=executable.parent)
    hwnd = None
    window_ms = committed_ms = None
    samples = []
    deadline = started + 35
    try:
        while time.perf_counter() < deadline:
            if process.poll() is not None:
                raise RuntimeError("Browser exited before workload completed")
            now = time.perf_counter()
            if not hwnd:
                hwnd = window_for_pid(process.pid)
                if hwnd:
                    window_ms = (now - started) * 1000
            if committed_ms is None and history_contains(profile / "history.json", urls):
                committed_ms = (now - started) * 1000
            try:
                samples.append(_sample_process_tree(process.pid))
            except (OSError, RuntimeError, ProcessLookupError):
                pass
            if committed_ms is not None and (hwnd or allow_forced):
                break
            time.sleep(0.15)
        if (not hwnd and not allow_forced) or committed_ms is None:
            raise RuntimeError("Window or committed history was not observed within 35 seconds")
    finally:
        clean = close_owned(process, hwnd)
    if not clean and not allow_forced:
        raise RuntimeError("Browser did not shut down cleanly")
    valid = [s for s in samples if isinstance(s.get("cpu_ticks"), int)]
    cpu_ms = ((max(s["cpu_ticks"] for s in valid) - min(s["cpu_ticks"] for s in valid)) / 10000
              if valid else None)
    return {"application_events": summarize_events(read_events(event_dir), launch_ns),
            "first_window_ms": round(window_ms, 3) if window_ms is not None else None,
            "clean_shutdown": clean,
            "active_history_committed_ms": round(committed_ms, 3),
            "peak_tree_working_set_bytes": max((s.get("rss_bytes") or 0 for s in samples), default=0),
            "peak_tree_private_bytes": max((s.get("private_bytes") or 0 for s in samples), default=0),
            "sampled_tree_cpu_ms": cpu_ms, "samples": len(samples)}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--executable", type=Path, required=True)
    parser.add_argument("--work-dir", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--runs", type=int, default=5)
    parser.add_argument("--allow-forced-cleanup", action="store_true",
                        help="Allow noninteractive hosts without a visible window; records unclean shutdown")
    args = parser.parse_args()
    if os.name != "nt" or not 2 <= args.runs <= 20:
        parser.error("Windows and 2 to 20 runs are required")
    executable = args.executable.resolve(strict=True)
    work = args.work_dir.resolve() / ("cef-benchmark-" + uuid.uuid4().hex)
    work.mkdir(parents=True)

    class Handler(http.server.BaseHTTPRequestHandler):
        def do_GET(self):
            content = b"<!doctype html><title>Local benchmark</title><p>Local fixture</p>"
            self.send_response(200)
            self.send_header("Content-Type", "text/html; charset=utf-8")
            self.send_header("Content-Length", str(len(content)))
            self.end_headers()
            self.wfile.write(content)

        def log_message(self, *_):
            pass

    server = http.server.ThreadingHTTPServer(("127.0.0.1", 0), Handler)
    thread = threading.Thread(target=server.serve_forever, daemon=True)
    thread.start()
    results = []
    try:
        base = "http://127.0.0.1:" + str(server.server_port)
        for index in range(args.runs):
            profile = work / ("run-" + str(index))
            profile.mkdir()
            session = profile / "session.json"
            first = launch(executable, profile, session, [base + "/startup"], False, args.allow_forced_cleanup)
            urls = [base + "/restore-" + str(n) for n in range(3)]
            session.write_text(json.dumps({
                "schema_version": 1, "clean_shutdown": True, "active_tab_id": "bench-0",
                "tabs": [{"id": "bench-" + str(n), "url": url, "title": "Local",
                          "workspace_id": None, "lifecycle": "Active" if n == 0 else "Background"}
                         for n, url in enumerate(urls)], "focus_items": []
            }), encoding="utf-8")
            # Background tabs may remain dormant until activated. A committed
            # active URL establishes the restore start without forcing navigation.
            restored = launch(executable, profile, session, urls[:1], True, args.allow_forced_cleanup)
            results.append({"startup": first, "three_tab_restore": restored})
    finally:
        server.shutdown()
        server.server_close()
        thread.join()
    with executable.open("rb") as binary:
        executable_hash = hashlib.file_digest(binary, "sha256").hexdigest()
    report = {"schema": "openbrowser.cef-benchmark.v1", "platform": platform.platform(),
              "executable_sha256": executable_hash,
              "runs": results, "limitations": [
                  "First window is a visible top-level window, not first paint.",
                  "Restore timing ends when the active fixture URL appears in history.",
                  "Background tabs may remain dormant until activated.",
                  "Process metrics are sampled and may miss short-lived processes.",
                  "Application event timings require a build with performance instrumentation.",
                  "Forced cleanup invalidates clean-shutdown qualification.",
                  "Profiles are retained in the requested work directory."]}
    metrics = ("first_window_ms", "active_history_committed_ms", "peak_tree_working_set_bytes",
               "peak_tree_private_bytes", "sampled_tree_cpu_ms")
    report["distributions"] = {
        phase: {metric: distribution([run[phase][metric] for run in results
                                      if run[phase][metric] is not None])
                for metric in metrics}
        for phase in ("startup", "three_tab_restore")
    }
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")


if __name__ == "__main__":
    main()
