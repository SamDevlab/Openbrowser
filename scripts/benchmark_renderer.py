"""Repeat a local renderer command and report per-run Unix child resource usage."""

import argparse
import hashlib
import json
import platform
import statistics
import subprocess
import sys
import tempfile
import time
from pathlib import Path


def worker(executable, fixture, output, timeout):
    import resource

    started = time.perf_counter_ns()
    subprocess.run([executable, fixture, output], check=True, timeout=timeout,
                   stdout=subprocess.DEVNULL, stderr=subprocess.PIPE)
    elapsed = (time.perf_counter_ns() - started) / 1_000_000
    usage = resource.getrusage(resource.RUSAGE_CHILDREN)
    # macOS reports bytes, Linux reports KiB. This is maximum child RSS,
    # which is not the sum of a process tree.
    rss = usage.ru_maxrss if sys.platform == "darwin" else usage.ru_maxrss * 1024
    return {"wall_ms": elapsed, "user_ms": usage.ru_utime * 1000,
            "system_ms": usage.ru_stime * 1000, "max_child_rss_bytes": rss}


def digest(path):
    return hashlib.sha256(Path(path).read_bytes()).hexdigest()


def distribution(values):
    ordered = sorted(values)
    return {"min": ordered[0], "median": statistics.median(ordered),
            "p95": ordered[min(len(ordered) - 1, (95 * len(ordered) + 99) // 100 - 1)],
            "max": ordered[-1]}


def main():
    if len(sys.argv) > 1 and sys.argv[1] == "--worker":
        print(json.dumps(worker(*sys.argv[2:5], float(sys.argv[5]))))
        return
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--executable", required=True, type=Path)
    parser.add_argument("--fixture", required=True, type=Path)
    parser.add_argument("--runs", type=int, default=10)
    parser.add_argument("--output", required=True, type=Path)
    args = parser.parse_args()
    if sys.platform not in ("linux", "darwin"):
        parser.error("This benchmark requires Linux or macOS resource accounting")
    if not 2 <= args.runs <= 100:
        parser.error("--runs must be between 2 and 100")
    executable = str(args.executable.resolve(strict=True))
    fixture = str(args.fixture.resolve(strict=True))
    samples = []
    with tempfile.TemporaryDirectory(prefix="openbrowser-benchmark-") as directory:
        output = str(Path(directory) / "render.ppm")
        for _ in range(args.runs):
            result = subprocess.run(
                [sys.executable, str(Path(__file__).resolve()), "--worker",
                 executable, fixture, output, "30"], capture_output=True,
                check=True, timeout=35, text=True)
            samples.append(json.loads(result.stdout))
    report = {
        "schema": "openbrowser.renderer-benchmark.v1",
        "platform": platform.platform(), "machine": platform.machine(),
        "python": platform.python_version(), "runs": args.runs,
        "executable_sha256": digest(executable), "fixture_sha256": digest(fixture),
        "workload": "Process startup, local HTML render and PPM file write",
        "samples": samples,
        "distribution": {key: distribution([sample[key] for sample in samples])
                         for key in samples[0]},
    }
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")


if __name__ == "__main__":
    main()
