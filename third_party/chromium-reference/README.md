# Chromium compatibility reference

M8.1 uses an upstream Chrome for Testing headless-shell build as the real-browser reference for deterministic differential scenarios.

Current pin:

- Chromium / Chrome for Testing: `158.0.8127.107`
- revision: `1727472`
- platform: `win64`
- archive: `chrome-headless-shell-win64.zip`
- source family: Google Chrome for Testing public artifacts
- SHA-256: `8d16d67cab7cd6a45a90af8cb56446c02afad7e5d6f2e3741f026054607b7de8`

The pinned Openbrowser CEF build is `158.0.7+g8900448+chromium-158.0.8127.108`. Chrome for Testing does not publish a build for Chromium `158.0.8127.108`, the exact version carried by the pinned CEF build. The reference therefore uses `158.0.8127.107`, the nearest published Chrome for Testing build on the same `158.0.8127` branch, one patch release earlier. When Chrome for Testing publishes the exact version, prefer it.

The compatibility workflow must verify the downloaded archive against `checksums.sha256` before extraction and must also confirm that the executable reports the expected version. A checksum or version mismatch is a runner failure, not a compatibility result.

The reference executable is test infrastructure only. It is not shipped in the Openbrowser package.
