#!/usr/bin/env python3
"""Collect reproducible, non-invasive process-tree performance samples."""

from __future__ import annotations

import argparse
import ctypes
import datetime as dt
import json
import os
import platform
import subprocess
import sys
import time
import uuid
from pathlib import Path
from typing import Any

EVENTS = {"startup_complete", "tab_created", "session_restored", "render_complete"}


def native_clock_name(platform_name: str, implementation: str) -> str:
    """Select the native clock matching Python's monotonic timestamps."""
    if platform_name == "win32":
        return {
            "GetTickCount64()": "windows_tick",
            "QueryPerformanceCounter()": "windows_qpc",
        }.get(implementation, "")
    if platform_name.startswith("linux") and implementation == "clock_gettime(CLOCK_MONOTONIC)":
        return "posix_monotonic"
    return ""


def _linux_processes(proc_root: Path = Path("/proc")) -> dict[int, dict[str, int]]:
    processes: dict[int, dict[str, int]] = {}
    for entry in proc_root.iterdir():
        if not entry.name.isdigit():
            continue
        pid = int(entry.name)
        try:
            stat = (entry / "stat").read_text(encoding="utf-8")
            fields = stat[stat.rfind(")") + 2 :].split()
            # fields start at proc stat field 3 (state).
            parent_pid = int(fields[1])
            cpu_ticks = int(fields[11]) + int(fields[12])
            status = (entry / "status").read_text(encoding="utf-8")
            rss_kib = 0
            for line in status.splitlines():
                if line.startswith("VmRSS:"):
                    rss_kib = int(line.split()[1])
                    break
            pss_kib = private_kib = None
            rollup = entry / "smaps_rollup"
            if rollup.exists():
                values = {}
                for line in rollup.read_text(encoding="utf-8").splitlines():
                    key, _, value = line.partition(":")
                    if key in {"Pss", "Private_Clean", "Private_Dirty"}:
                        values[key] = int(value.strip().split()[0])
                pss_kib = values.get("Pss")
                if "Private_Clean" in values or "Private_Dirty" in values:
                    private_kib = values.get("Private_Clean", 0) + values.get(
                        "Private_Dirty", 0
                    )
            processes[pid] = {
                "parent_pid": parent_pid,
                "cpu_ticks": cpu_ticks,
                "rss_bytes": rss_kib * 1024,
                "pss_bytes": pss_kib * 1024 if pss_kib is not None else None,
                "private_bytes": private_kib * 1024 if private_kib is not None else None,
            }
        except (FileNotFoundError, PermissionError, ProcessLookupError, ValueError, IndexError):
            # Processes can exit between directory enumeration and reading /proc.
            continue
    return processes


def _windows_processes() -> dict[int, dict[str, int | None]]:
    if os.name != "nt":
        raise RuntimeError("Windows process metrics requested on a non-Windows host")

    from ctypes import wintypes

    kernel32 = ctypes.WinDLL("kernel32", use_last_error=True)
    psapi = ctypes.WinDLL("psapi", use_last_error=True)

    class PROCESSENTRY32W(ctypes.Structure):
        _fields_ = [
            ("dwSize", wintypes.DWORD),
            ("cntUsage", wintypes.DWORD),
            ("th32ProcessID", wintypes.DWORD),
            ("th32DefaultHeapID", ctypes.c_size_t),
            ("th32ModuleID", wintypes.DWORD),
            ("cntThreads", wintypes.DWORD),
            ("th32ParentProcessID", wintypes.DWORD),
            ("pcPriClassBase", wintypes.LONG),
            ("dwFlags", wintypes.DWORD),
            ("szExeFile", wintypes.WCHAR * 260),
        ]

    class FILETIME(ctypes.Structure):
        _fields_ = [("low", wintypes.DWORD), ("high", wintypes.DWORD)]

    class PROCESS_MEMORY_COUNTERS_EX(ctypes.Structure):
        _fields_ = [
            ("cb", wintypes.DWORD),
            ("PageFaultCount", wintypes.DWORD),
            ("PeakWorkingSetSize", ctypes.c_size_t),
            ("WorkingSetSize", ctypes.c_size_t),
            ("QuotaPeakPagedPoolUsage", ctypes.c_size_t),
            ("QuotaPagedPoolUsage", ctypes.c_size_t),
            ("QuotaPeakNonPagedPoolUsage", ctypes.c_size_t),
            ("QuotaNonPagedPoolUsage", ctypes.c_size_t),
            ("PagefileUsage", ctypes.c_size_t),
            ("PeakPagefileUsage", ctypes.c_size_t),
            ("PrivateUsage", ctypes.c_size_t),
        ]

    kernel32.CreateToolhelp32Snapshot.argtypes = [wintypes.DWORD, wintypes.DWORD]
    kernel32.CreateToolhelp32Snapshot.restype = wintypes.HANDLE
    kernel32.Process32FirstW.argtypes = [wintypes.HANDLE, ctypes.POINTER(PROCESSENTRY32W)]
    kernel32.Process32FirstW.restype = wintypes.BOOL
    kernel32.Process32NextW.argtypes = [wintypes.HANDLE, ctypes.POINTER(PROCESSENTRY32W)]
    kernel32.Process32NextW.restype = wintypes.BOOL
    kernel32.OpenProcess.argtypes = [wintypes.DWORD, wintypes.BOOL, wintypes.DWORD]
    kernel32.OpenProcess.restype = wintypes.HANDLE
    kernel32.GetProcessTimes.argtypes = [
        wintypes.HANDLE,
        ctypes.POINTER(FILETIME),
        ctypes.POINTER(FILETIME),
        ctypes.POINTER(FILETIME),
        ctypes.POINTER(FILETIME),
    ]
    kernel32.GetProcessTimes.restype = wintypes.BOOL
    kernel32.CloseHandle.argtypes = [wintypes.HANDLE]
    kernel32.CloseHandle.restype = wintypes.BOOL
    psapi.GetProcessMemoryInfo.argtypes = [
        wintypes.HANDLE,
        ctypes.POINTER(PROCESS_MEMORY_COUNTERS_EX),
        wintypes.DWORD,
    ]
    psapi.GetProcessMemoryInfo.restype = wintypes.BOOL

    snapshot = kernel32.CreateToolhelp32Snapshot(0x00000002, 0)
    invalid_handle = ctypes.c_void_p(-1).value
    if snapshot == invalid_handle:
        raise ctypes.WinError(ctypes.get_last_error())
    processes: dict[int, dict[str, int | None]] = {}
    try:
        entry = PROCESSENTRY32W()
        entry.dwSize = ctypes.sizeof(entry)
        has_entry = kernel32.Process32FirstW(snapshot, ctypes.byref(entry))
        while has_entry:
            pid = int(entry.th32ProcessID)
            parent_pid = int(entry.th32ParentProcessID)
            # PROCESS_QUERY_INFORMATION | PROCESS_VM_READ, required by both
            # GetProcessTimes and GetProcessMemoryInfo on the Windows path.
            handle = kernel32.OpenProcess(0x0400 | 0x0010, False, pid)
            if handle:
                try:
                    memory = PROCESS_MEMORY_COUNTERS_EX()
                    memory.cb = ctypes.sizeof(memory)
                    user_time, kernel_time = FILETIME(), FILETIME()
                    got_memory = psapi.GetProcessMemoryInfo(
                        handle, ctypes.byref(memory), memory.cb
                    )
                    got_times = kernel32.GetProcessTimes(
                        handle,
                        ctypes.byref(FILETIME()),
                        ctypes.byref(FILETIME()),
                        ctypes.byref(kernel_time),
                        ctypes.byref(user_time),
                    )
                    cpu_ticks = None
                    if got_times:
                        user_ticks = (int(user_time.high) << 32) | int(user_time.low)
                        kernel_ticks = (int(kernel_time.high) << 32) | int(kernel_time.low)
                        cpu_ticks = user_ticks + kernel_ticks
                    processes[pid] = {
                        "parent_pid": parent_pid,
                        "cpu_ticks": cpu_ticks,
                        "rss_bytes": int(memory.WorkingSetSize) if got_memory else None,
                        "pss_bytes": None,
                        "private_bytes": int(memory.PrivateUsage) if got_memory else None,
                    }
                finally:
                    kernel32.CloseHandle(handle)
            has_entry = kernel32.Process32NextW(snapshot, ctypes.byref(entry))
    finally:
        kernel32.CloseHandle(snapshot)
    return processes


def process_tree_pids(processes: dict[int, dict[str, Any]], root_pid: int) -> list[int]:
    children: dict[int, list[int]] = {}
    for pid, info in processes.items():
        children.setdefault(int(info["parent_pid"]), []).append(pid)
    result: list[int] = []
    pending = [root_pid]
    seen: set[int] = set()
    while pending:
        pid = pending.pop()
        if pid in seen or pid not in processes:
            continue
        seen.add(pid)
        result.append(pid)
        pending.extend(children.get(pid, []))
    return sorted(result)


def aggregate_tree(processes: dict[int, dict[str, Any]], root_pid: int) -> dict[str, Any]:
    pids = process_tree_pids(processes, root_pid)
    result: dict[str, Any] = {"pids": pids, "process_count": len(pids)}
    for field in ("rss_bytes", "pss_bytes", "private_bytes", "cpu_ticks"):
        values = [processes[pid].get(field) for pid in pids]
        available = [value for value in values if isinstance(value, int)]
        result[field] = sum(available) if available else None
    return result


def _sample_process_tree(root_pid: int) -> dict[str, Any]:
    if sys.platform.startswith("linux"):
        processes = _linux_processes()
        return aggregate_tree(processes, root_pid)
    if os.name == "nt":
        processes = _windows_processes()
        return aggregate_tree(processes, root_pid)
    raise RuntimeError("supported process metrics are currently Linux /proc and Windows")


def write_event(event_name: str) -> Path:
    if event_name not in EVENTS:
        raise ValueError(f"unsupported event: {event_name}")
    run_dir = os.environ.get("OPENBROWSER_PERF_RUN_DIR")
    if not run_dir:
        raise RuntimeError("OPENBROWSER_PERF_RUN_DIR is not set by the performance harness")
    target_dir = Path(run_dir) / "events"
    target_dir.mkdir(parents=True, exist_ok=True)
    stamp = time.monotonic_ns()
    record = {
        "event": event_name,
        "monotonic_ns": stamp,
        "pid": os.getpid(),
        "recorded_at_utc": dt.datetime.now(dt.timezone.utc).isoformat(),
    }
    target = target_dir / f"{stamp}-{os.getpid()}-{uuid.uuid4().hex}.json"
    temporary = target.with_suffix(".tmp")
    temporary.write_text(json.dumps(record, sort_keys=True) + "\n", encoding="utf-8")
    temporary.replace(target)
    return target


def read_events(event_dir: Path) -> list[dict[str, Any]]:
    events = []
    for event_file in event_dir.glob("*.json"):
        try:
            event = json.loads(event_file.read_text(encoding="utf-8"))
            if event.get("event") in EVENTS and isinstance(event.get("monotonic_ns"), int):
                events.append(event)
        except (OSError, json.JSONDecodeError):
            continue
    return sorted(events, key=lambda event: event["monotonic_ns"])


def summarize_events(events: list[dict[str, Any]], launch_ns: int) -> dict[str, Any]:
    summary: dict[str, Any] = {"tab_created_count": 0}
    for event_name in sorted(EVENTS):
        times = [
            event["monotonic_ns"]
            for event in events
            if event["event"] == event_name and event["monotonic_ns"] >= launch_ns
        ]
        if event_name == "tab_created":
            summary["tab_created_count"] = len(times)
        summary[f"{event_name}_ms"] = (
            round((times[0] - launch_ns) / 1_000_000, 3) if times else None
        )
    return summary


def run_harness(command: list[str], output: Path, duration: float, interval: float) -> dict[str, Any]:
    if not command:
        raise ValueError("provide a command after --")
    output = output.resolve()
    run_dir = output.with_suffix(output.suffix + ".run")
    event_dir = run_dir / "events"
    event_dir.mkdir(parents=True, exist_ok=True)
    launch_ns = time.monotonic_ns()
    child_env = os.environ.copy()
    child_env["OPENBROWSER_PERF_RUN_DIR"] = str(run_dir)
    child_env["OPENBROWSER_PERF_CLOCK"] = native_clock_name(
        sys.platform, time.get_clock_info("monotonic").implementation
    )
    started_utc = dt.datetime.now(dt.timezone.utc).isoformat()
    child = subprocess.Popen(command, env=child_env)
    samples = []
    deadline = time.monotonic() + duration
    while True:
        sample_ns = time.monotonic_ns()
        try:
            tree = _sample_process_tree(child.pid)
        except (ProcessLookupError, RuntimeError):
            tree = {"pids": [], "process_count": 0, "rss_bytes": None,
                    "pss_bytes": None, "private_bytes": None, "cpu_ticks": None}
        samples.append({"monotonic_ns": sample_ns, **tree})
        if child.poll() is not None or time.monotonic() >= deadline:
            break
        time.sleep(min(interval, max(0.0, deadline - time.monotonic())))

    cpu_percent = None
    if len(samples) >= 2:
        first, last = samples[0], samples[-1]
        tick_delta = None
        if isinstance(first.get("cpu_ticks"), int) and isinstance(last.get("cpu_ticks"), int):
            tick_delta = max(0, last["cpu_ticks"] - first["cpu_ticks"])
        elapsed = (last["monotonic_ns"] - first["monotonic_ns"]) / 1_000_000_000
        if tick_delta is not None and elapsed > 0:
            if os.name == "nt":
                cpu_seconds = tick_delta / 10_000_000
            else:
                cpu_seconds = tick_delta / os.sysconf("SC_CLK_TCK")
            cpu_percent = round(100 * cpu_seconds / elapsed, 3)

    events = read_events(event_dir)
    report = {
        "schema_version": 1,
        "host": {"os": platform.platform(), "cpu_count": os.cpu_count()},
        "started_at_utc": started_utc,
        "command": command,
        "root_pid": child.pid,
        "process_exit_code_at_sample_end": child.poll(),
        "sample_duration_seconds": duration,
        "sample_interval_seconds": interval,
        "process_tree_metrics": {
            "memory_semantics": (
                "Windows WorkingSetSize and PrivateUsage; PSS unavailable"
                if os.name == "nt"
                else "Linux /proc status VmRSS, smaps_rollup PSS and private clean+dirty when readable"
            ),
            "cpu_percent_of_one_core": cpu_percent,
            "cpu_percent_of_machine": (
                round(cpu_percent / os.cpu_count(), 3)
                if cpu_percent is not None and os.cpu_count()
                else None
            ),
            "samples": samples,
        },
        "application_events": summarize_events(events, launch_ns),
        "event_records": events,
        "limitations": [
            "Startup and tab timings require application or automation event markers.",
            "Tree metrics are sampled and may miss processes shorter than the sampling interval.",
            "PSS is available only when Linux smaps_rollup is readable; Windows reports private bytes and working set.",
            "Processes that deny inspection due to permissions are omitted from Windows process-tree totals.",
            "The harness does not compare unlike engine builds or control background system load.",
        ],
    }
    output.parent.mkdir(parents=True, exist_ok=True)
    output.write_text(json.dumps(report, indent=2, sort_keys=True) + "\n", encoding="utf-8")
    return report


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--output", type=Path, default=Path("performance-report.json"))
    parser.add_argument("--duration-seconds", type=float, default=15.0)
    parser.add_argument("--sample-interval-ms", type=int, default=500)
    parser.add_argument("--mark", choices=sorted(EVENTS), help="record an app lifecycle marker")
    parser.add_argument("command", nargs=argparse.REMAINDER)
    args = parser.parse_args()
    if args.mark:
        write_event(args.mark)
        raise SystemExit(0)
    if args.duration_seconds <= 0 or args.sample_interval_ms <= 0:
        parser.error("duration and sample interval must be positive")
    if args.command and args.command[0] == "--":
        args.command = args.command[1:]
    return args


def main() -> int:
    args = parse_args()
    try:
        report = run_harness(
            args.command,
            args.output,
            args.duration_seconds,
            args.sample_interval_ms / 1000,
        )
    except (OSError, RuntimeError, ValueError) as exc:
        print(f"performance harness failed: {exc}", file=sys.stderr)
        return 1
    print(json.dumps({
        "root_pid": report["root_pid"],
        "exit_code": report["process_exit_code_at_sample_end"],
        "samples": len(report["process_tree_metrics"]["samples"]),
        "report": str(args.output.resolve()),
    }, sort_keys=True))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
