# Building Openbrowser

**English** | [Português (Brasil)](building.pt-BR.md)

Run these commands from the repository root. The default build covers the engine-independent core. A desktop build additionally needs the exact pinned CEF Standard Distribution.

## Prerequisites

- CMake 3.24 or newer and a C++20 compiler with its platform build tools.
- For the desktop shell, the matching CEF Standard Distribution for your platform. See [CEF bootstrap](cef-bootstrap.md) for the pin, acquisition and integrity checks.

## Core and tests

```sh
cmake -S . -B build -DOPENBROWSER_BUILD_TESTS=ON -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --parallel
ctest --test-dir build --build-config Release --output-on-failure
```

The configuration flag selects Release for single-configuration generators. The build and test flags select it for multi-configuration generators.

## Desktop shell

Read the exact version in [OpenbrowserCEF.cmake](../cmake/OpenbrowserCEF.cmake). Obtain the matching Standard Distribution from the [official CEF builds](https://cef-builds.spotifycdn.com/index.html), verify the archive against the published checksum and the versioned [checksum pins](../third_party/cef/checksums.sha1), then extract it outside the repository. Replace `/absolute/path/to/cef` with the extracted directory containing `include/cef_version.h`.

For the pinned Linux x64 and Windows x64 archives, calculate SHA-1 before extraction and compare it with the entry for the exact archive in the checksum pins. Replace the example path with the downloaded file.

```sh
sha1sum /path/to/cef_archive.tar.bz2
```

```powershell
Get-FileHash C:/path/to/cef_archive.tar.bz2 -Algorithm SHA1
```

```sh
cmake -S . -B build-desktop -DOPENBROWSER_BUILD_DESKTOP=ON -DCEF_ROOT=/absolute/path/to/cef -DCMAKE_BUILD_TYPE=Release
cmake --build build-desktop --config Release --parallel
ctest --test-dir build-desktop --build-config Release --output-on-failure
```

On Windows, a quoted path such as `-DCEF_ROOT=C:/dev/cef_binary` also works. CMake checks the version and required notices. Ordinary builds never download CEF automatically.

## Which build is this?

A local build reflects the checked-out commit and its dependencies. Published Windows x64 packages and their SHA-256 checksums are described in the [release process](release-process.md). See the [roadmap](roadmap.md) for the distinction between published releases, main and experimental branches. Read the [engine currency notice](engine-security-monitor.md) before using any build.
