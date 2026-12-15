# Benchmarking and measurement

Performance measurements need a reproducible workload and enough context to interpret the result. Openbrowser has local test and smoke infrastructure; a passing functional test is not a performance benchmark.

## Prepare a run

Build a Release configuration with the same compiler, flags and CEF pin for each comparison. Record the commit, platform, hardware, power mode, build configuration and workload. Use a clean test profile and local fixtures. Avoid personal browsing data.

The [Windows product smoke](release-process.md) and [real-browser differential](m8.1-real-browser-differential.md) describe qualified functional workloads and lifecycle checks. Use the same fixture and browser configuration when collecting timing data. Verify a clean shutdown before accepting a browser run.

## Interpret results

Run the same workload repeatedly after a warm-up and report the sample count, median and spread. Separate startup from navigation and record failures or timeouts separately. Compare like-for-like builds and retain the run metadata with the results. The existing smoke and differential workflows do not establish a release performance budget.

Use [Network Lab](developer-network-inspector.md) for browser-owned request observations. Exports may contain sensitive information. Review and sanitize artifacts before sharing them.
