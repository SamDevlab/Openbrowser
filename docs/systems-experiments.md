# Local systems experiments

## Process boundary

The production browser currently uses the CEF process model. A future independent
browser should keep navigation, permissions and storage authority in the browser
process. Renderers should receive only origin-scoped document data and narrowly
typed capabilities. Image decoding and other untrusted parsers are candidates
for separately restricted utility processes.

The local `scripts/local_renderer_ipc.py` experiment starts one owned Python
worker for a bounded measurement request. It uses a four-byte big-endian length
and UTF-8 JSON, rejects duplicate keys, invalid versions and unexpected fields,
and caps frames at 64 KiB. The parent validates the reply and terminates and
waits for the worker on timeout. The worker never receives filesystem paths,
network requests or executable commands. Run the negative tests with
`python3 -B tests/local_renderer_ipc_tests.py`.

This experiment has no OS sandbox, origin authentication, shared-memory
transport or process tree supervisor. Before handling untrusted content,
design authenticated per-document channels, origin and lifecycle checks,
platform sandbox policies, process and memory quotas, crash recovery, bounded
response streaming and cleanup of descendants. Treat a worker as potentially
compromised and reject malformed messages at both ends.

## File containment

The file broker rejects parent traversal and resolves existing path components
before checking containment. Symlinks that lead outside the allowed directory
are rejected. This check alone cannot prevent a filesystem race between
validation and opening. A future file operation should use platform-specific
handle-relative, no-follow operations and validate the opened handle. Windows
case differences are treated conservatively.

## History memory

History listing keeps pointers while selecting the most recent entries and
copies only the requested results. The optional
`openbrowser_history_memory_benchmark` target compares tracked ordinary
allocations for the former full-copy approach and the bounded query. Enable
`OPENBROWSER_BUILD_SYSTEMS_BENCHMARKS` to build it. Counts exclude allocator
bookkeeping and over-aligned allocations. Results are workload-specific.

## Renderer measurement

On Linux or macOS, build `openbrowser_render_demo` and run
`python3 -B scripts/benchmark_renderer.py --executable <path> --fixture <html> --runs 10 --output <json>`.
Each sample includes process startup, local rendering and PPM output. The report
records executable and fixture hashes, platform, individual samples and
distributions. CPU times and maximum child RSS come from Unix resource
accounting. Maximum child RSS is not summed process-tree memory.

The Windows CEF process-tree harness is described in
[Performance measurement](performance-harness.md) when that stack is integrated.
Use separate workload definitions for startup, session restoration and tab
creation. The experimental renderer does not provide equivalent browser
features, so its results cannot establish a CEF speed or memory advantage.

On Windows, `scripts/benchmark_cef_windows.py` uses the performance harness
and an isolated profile with loopback fixtures. Use Python 3.11 or later.

~~~powershell
py -3.11 -B scripts/benchmark_cef_windows.py --executable <openbrowser.exe> --work-dir <local-directory> --output <report.json> --runs 5
~~~

The benchmark observes a visible top-level window and persisted history. Builds
with performance instrumentation also report startup, tab creation and session
restore events. Background tabs may remain dormant until activated. Profiles
are retained in the specified work directory. The optional
`--allow-forced-cleanup` mode permits noninteractive hosts and records an
unclean shutdown when a window cannot be closed. Such runs cannot qualify
visible startup or clean shutdown.

The [CEF 152 Windows sample](benchmarks/cef152-windows.json) contains three
startup and three seeded three-tab restore runs. The binary came from
[Windows Package run 49430594493](https://github.com/SamDevlab/Openbrowser/actions/runs/49430594493)
at PR head `425b11b5bc20afee8940955df990e0420d28f7c4`, whose source tree
matches the #134 merge. All six shutdowns were clean. Median first-window
time was 1,666 ms for startup and 1,168 ms for restore. Median active-history
commit time during restore was 1,382 ms. The build lacked application event
instrumentation. These small samples used uncontrolled host load and cannot
establish a release budget or a comparison with the independent renderer.

The [instrumented sample](benchmarks/cef152-instrumented-windows.json) uses
the Windows package from [run 49420865344](https://github.com/SamDevlab/Openbrowser/actions/runs/49420865344)
at historical #142 head `0556985abae365ca081f2771a9a8b0d4fc770630`.
Three startup and three restore runs shut down cleanly. Median startup
first-window time was 1,424 ms and median active-history commit on restore
was 1,306 ms. The first startup took 13,367 ms, illustrating the variance.
Application startup, tab creation and session-restored events were recorded.
Render-complete events were unavailable. Background tabs may remain dormant.
The sample includes uncontrolled host load and is not a release budget.

## Restore scheduling

`RestoreScheduler` dispatches a bounded number of session records through
`BrowserSession`. The owner reports completion and dispatches again when
capacity is available. Cancellation returns IDs for the owner to cancel.
Metrics expose pending, in-flight, completed, failed and cancelled counts.
A fake-engine integration test checks ordering and the in-flight bound.
The production restore entry point has not been switched to this coordinator.

## Measured local baseline

The [renderer sample report](benchmarks/renderer-wsl-gcc13.json) records ten
Release runs on WSL x86-64 with GCC 13.3. The local fixture is
`tests/experimental_renderer/fixtures/basic.html`. Wall time includes process
startup, rendering and PPM output. Shared host load was uncontrolled. The
median was 67.506 ms and p95 was 183.806 ms. These samples do not measure
first paint or full browser startup.

On the same host, the history allocation probe used 5,000 entries and a limit
of 20. The full-copy query peaked at 1,612,780 tracked bytes and the bounded
query at 46,460 tracked bytes. Both figures exclude allocator bookkeeping.

## Diagnostic export

`ExportSanitizedDiagnostics` emits aggregate request methods, status codes,
byte counts and filter decisions. It omits URLs, headers, IDs, bodies and
free-form errors. Unknown methods are replaced with `OTHER`. The output
still reveals aggregate activity, so review it before sharing. Existing HAR
and live trace exports have different data and redaction contracts.
