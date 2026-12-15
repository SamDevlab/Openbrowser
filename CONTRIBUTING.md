# Contributing to Openbrowser

**English** | [Português (Brasil)](CONTRIBUTING.pt-BR.md)

Openbrowser is pre-alpha. Small changes that preserve explicit boundaries are preferred over broad feature additions that make later engine/provider replacement harder.

Read the [Portuguese contributor guide](docs/pt-BR/contributing.md), [community governance](docs/community-governance.md), [Code of Conduct](CODE_OF_CONDUCT.md) and [security policy](SECURITY.md) before contributing. The [roadmap](ROADMAP.md) and [issue tracker](https://github.com/SamDevlab/Openbrowser/issues) describe current priorities.

For focused development guidance, see [engine development](docs/engine-development.md), [rendering architecture](docs/rendering-architecture.md), [localization](docs/localization.md) and [benchmarking](docs/benchmarking.md).

## Build and test

See the [build guide](docs/building.md) for prerequisites, desktop setup and integrity checks.

```bash
cmake -S . -B build -DOPENBROWSER_BUILD_TESTS=ON
cmake --build build
ctest --test-dir build --output-on-failure
```

## Architectural rules

Before merging a change, verify:

1. Core code does not import Chromium/CEF/platform UI headers.
2. A new browser-owned network request has a declared capability and an inspectable reason.
3. Hosted services are behind interfaces and are not required for local state correctness.
4. Exported configuration uses allowlists rather than attempting to blacklist every possible secret.
5. Focus Queue semantics remain independent from visual vertical-tab layout.
6. Renderer/worker identifiers do not become stable domain identifiers.
7. Security or privacy behavior changes include negative tests, not only happy-path tests.

## Code style

- C++20 for the current core.
- Keep headers narrow and dependencies explicit.
- Prefer value/domain types over raw renderer/provider handles.
- Treat compiler warnings as defects in changed code.
- Add tests for new invariants.

## Architecture decisions

Material changes to engine choice, persistence authority, capability precedence, sync trust or process isolation should add or supersede an ADR under `docs/adr/`.

## Language

English is the canonical engineering language: code, comments, commit messages, issues, pull requests and technical documentation are written in English. English (en-US) and Brazilian Portuguese (pt-BR) are first-class product languages. User-facing text and translations follow [`docs/localization.md`](docs/localization.md).

## Review and publication

Use the issue and pull request templates to record scope, evidence and pending
checks. Follow the [publication policy](docs/publication-policy.md) and
[release process](docs/release-process.md) for release changes.
