# Project status

Openbrowser is pre-alpha and is not a security-hardened daily-driver browser. The published Windows x64 package and the current main branch can differ. Check the [release page](https://github.com/SamDevlab/Openbrowser/releases) for packaged versions and the [README](../README.md) for main-branch capabilities.

## Engineering status

| Area | Current boundary |
| --- | --- |
| Desktop | CEF/Chromium adapter with Openbrowser-owned tab and policy state |
| Core | C++20 domain and engine ports with CTest coverage |
| Independent renderer | Local fixture prototype, separate from the distributed browser |
| Compatibility | Local differential scenarios and pinned WPT smoke environment |
| Localization | en-US and pt-BR catalog foundation with incremental UI adoption |
| Platforms | Windows x64 package; Linux and macOS core CI |

The [roadmap](../ROADMAP.md) tracks direction. See individual workflow runs and release artifacts for current qualification evidence.
