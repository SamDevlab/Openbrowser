# Performance measurement harness

`scripts/performance_harness.py` records a bounded process-tree sample and writes a versioned JSON report. It is infrastructure only: this repository has not yet established a reproducible baseline or claimed a performance improvement.

## Run a measurement

The harness starts the supplied command, samples its process tree, and leaves a still-running application open when the sampling window ends. Close the application through its normal UI after recording. Start with an isolated local build and close unrelated high-load workloads.

```powershell
py -3.11 scripts/performance_harness.py `
  --output artifacts/cef-idle-run-01.json `
  --duration-seconds 30 `
  --sample-interval-ms 500 `
  -- .\build\Release\openbrowser.exe
```

The default sampling interval is 500 ms. Samples include the root process and discoverable descendants. Processes that start and exit between samples may be missed.

## Metrics and limits

- **Windows:** process-tree working set and private bytes, collected with Toolhelp and process memory counters. Windows PSS is not available in this harness.
- **Linux:** process-tree RSS from `/proc/<pid>/status`, PSS and private clean/dirty memory from `smaps_rollup` when readable, and CPU time from `/proc/<pid>/stat`.
- **CPU:** process-tree CPU time over the sampling window, reported as percent of one core and percent of the host's logical CPU count. It is not a whole-system idle measurement.
- **Startup and tab timings:** these appear only when an application or automation adapter emits events. The harness does not infer first paint or tab readiness from process launch.

An instrumentation point or automation process can record an event by setting `OPENBROWSER_PERF_RUN_DIR` to the run directory (the report path plus `.run`) and invoking:

```powershell
$env:OPENBROWSER_PERF_RUN_DIR = (Resolve-Path 'artifacts/cef-idle-run-01.json.run').Path
py -3.11 scripts/performance_harness.py --mark startup_complete
py -3.11 scripts/performance_harness.py --mark tab_created
py -3.11 scripts/performance_harness.py --mark session_restored
py -3.11 scripts/performance_harness.py --mark render_complete
```

Event names are `startup_complete`, `tab_created`, `session_restored`, and `render_complete`. Multiple `tab_created` events are counted; their first event supplies the initial tab timing. Markers use a monotonic clock shared by processes on the same host. The event directory is local measurement data and should not be committed.

The desktop emits three markers when launched by this harness on Windows or Linux. `startup_complete` is recorded after the native window is shown. `tab_created` is recorded when CEF creates a browser surface, including restored or revived surfaces. `session_restored` is recorded after a nonempty saved session has been restored to the browser model. It does not wait for every restored page to load.

The harness selects the matching native clock for the running Python interpreter. Windows Python versions may use either GetTickCount64 or QueryPerformanceCounter. Linux uses CLOCK_MONOTONIC. Unsupported clock implementations disable native markers. The desktop writes at most 1,024 records per process, and writes nothing without the harness environment.

The desktop does not emit `render_complete` because a CEF load callback does not establish that pixels have been presented. An automation adapter may emit it after observing the fixture's actual rendering condition.

## Comparable runs

For a future CEF versus experimental-renderer study, use the same host, power mode, fixture, automation steps, sampling interval, and idle window. Record build commit, compiler configuration, OS, CPU, memory, warm/cold cache state, and background workload alongside each report. Run multiple repetitions and report distributions. Keep startup, first-tab creation, session restore, rendering workload, and idle measurements separate. Do not compare the current process-tree report with standalone S3 compiler timings.

The harness reports host and command metadata but does not control cache state, thermal conditions, driver scheduling, or system load. It also samples rather than tracing short-lived processes. Treat reports as observations for a defined setup, not portable browser-performance claims.
