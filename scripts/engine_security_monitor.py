#!/usr/bin/env python3
"""Report whether Openbrowser's pinned CEF/Chromium engine needs review.

The monitor deliberately separates two signals:
- a newer stable CEF build is available: actionable CEF upgrade review;
- Chrome Stable is ahead of the Chromium embedded by the current stable CEF:
  upstream security/currency signal, but not permission to substitute Chrome for CEF.
"""

from __future__ import annotations

import argparse
import json
import os
import re
import sys
import urllib.request
from pathlib import Path
from typing import Any

CEF_INDEX_URL = "https://cef-builds.spotifycdn.com/index.json"
CHROME_STABLE_URL = (
    "https://googlechromelabs.github.io/chrome-for-testing/"
    "last-known-good-versions.json"
)
DEFAULT_PLATFORMS = ("windows64", "linux64")
PIN_RE = re.compile(
    r'"(?P<cef>\d+\.\d+\.\d+\+g[0-9a-f]+\+chromium-'
    r'(?P<chromium>\d+\.\d+\.\d+\.\d+))"'
)
CEF_BUILD_RE = re.compile(
    r"^(?P<version>\d+\.\d+\.\d+)\+g[0-9a-f]+\+chromium-"
    r"(?P<chromium>\d+\.\d+\.\d+\.\d+)$"
)
SUPPORTED_STANDARD_ARCHIVES = (".tar.bz2", ".tar.xz", ".zip")
SHA1_RE = re.compile(r"^[0-9a-fA-F]{40}$")


def version_tuple(value: str) -> tuple[int, ...]:
    if not isinstance(value, str):
        raise ValueError(f"invalid numeric version: {value!r}")
    numeric = value.split("+", 1)[0]
    if not re.fullmatch(r"\d+(?:\.\d+){2,3}", numeric):
        raise ValueError(f"invalid numeric version: {value!r}")
    return tuple(int(part) for part in numeric.split("."))


def read_json(source: str) -> Any:
    if source.startswith(("https://", "http://")):
        request = urllib.request.Request(
            source,
            headers={"User-Agent": "Openbrowser-engine-security-monitor/1"},
        )
        with urllib.request.urlopen(request, timeout=30) as response:
            return json.load(response)
    with Path(source).open("r", encoding="utf-8") as handle:
        return json.load(handle)


def read_pinned_engine(cmake_path: Path) -> tuple[str, str]:
    text = cmake_path.read_text(encoding="utf-8")
    match = PIN_RE.search(text)
    if match is None:
        raise ValueError(f"could not resolve pinned CEF version from {cmake_path}")
    return match.group("cef"), match.group("chromium")


def _stable_distribution(
    entry: dict[str, Any], platform: str
) -> tuple[str, str, dict[str, Any]]:
    cef_version = entry.get("cef_version")
    if not isinstance(cef_version, str):
        raise ValueError("CEF stable entry has no string cef_version")
    cef_match = CEF_BUILD_RE.fullmatch(cef_version)
    if cef_match is None:
        raise ValueError(f"invalid CEF stable version in manifest: {cef_version!r}")

    chromium_version = entry.get("chromium_version")
    embedded_chromium = cef_match.group("chromium")
    if chromium_version is None:
        chromium_version = embedded_chromium
    if not isinstance(chromium_version, str) or chromium_version != embedded_chromium:
        raise ValueError(
            f"CEF manifest Chromium version disagrees with {cef_version!r}"
        )

    files = entry.get("files")
    if not isinstance(files, list):
        raise ValueError(f"CEF stable entry {cef_version!r} has no files list")
    if not all(isinstance(file, dict) for file in files):
        raise ValueError(f"CEF stable entry {cef_version!r} has malformed file metadata")
    standard = [file for file in files if file.get("type") == "standard"]
    if len(standard) != 1:
        raise ValueError(
            f"CEF stable entry {cef_version!r} must contain exactly one standard archive"
        )
    artifact = standard[0]
    name = artifact.get("name")
    digest = artifact.get("sha1")
    size = artifact.get("size")
    expected_prefix = f"cef_binary_{cef_version}_{platform}"
    if not isinstance(name, str) or name not in {
        expected_prefix + suffix for suffix in SUPPORTED_STANDARD_ARCHIVES
    }:
        raise ValueError(f"CEF standard archive has an unsupported name: {name!r}")
    if not isinstance(digest, str) or SHA1_RE.fullmatch(digest) is None:
        raise ValueError(f"CEF standard archive {name!r} has an invalid SHA-1 checksum")
    if not isinstance(size, int) or isinstance(size, bool) or size <= 0:
        raise ValueError(f"CEF standard archive {name!r} has an invalid size")
    archive = {
        "name": name,
        "sha1": digest.lower(),
        "size": size,
        "format": next(
            suffix[1:]
            for suffix in SUPPORTED_STANDARD_ARCHIVES
            if name.endswith(suffix)
        ),
    }
    return cef_version, chromium_version, archive


def latest_stable_cef(
    index: dict[str, Any], platform: str
) -> tuple[str, str, dict[str, Any]]:
    if not isinstance(index, dict):
        raise ValueError("CEF index must be a JSON object")
    platform_data = index.get(platform)
    if not isinstance(platform_data, dict):
        raise ValueError(f"CEF index does not contain platform {platform!r}")
    versions = platform_data.get("versions")
    if not isinstance(versions, list):
        raise ValueError(f"CEF index platform {platform!r} has no versions list")

    stable = []
    for entry in versions:
        if not isinstance(entry, dict):
            raise ValueError("CEF index versions must be JSON objects")
        if entry.get("channel") != "stable":
            continue
        cef_version = entry.get("cef_version")
        if not isinstance(cef_version, str):
            raise ValueError("CEF stable entry has no string cef_version")
        # The manifest retains legacy CEF 3.x entries whose version scheme predates
        # the supported distribution format. Ignore those historical records.
        if CEF_BUILD_RE.fullmatch(cef_version) is None:
            if cef_version.startswith("3."):
                continue
            raise ValueError(f"invalid CEF stable version in manifest: {cef_version!r}")
        stable.append(entry)
    if not stable:
        raise ValueError(f"CEF index has no stable builds for {platform!r}")

    newest_version = max(version_tuple(entry["cef_version"]) for entry in stable)
    newest_entries = [
        entry
        for entry in stable
        if version_tuple(entry["cef_version"]) == newest_version
    ]
    distributions = [_stable_distribution(entry, platform) for entry in newest_entries]
    fingerprints = {
        json.dumps(distribution, sort_keys=True, separators=(",", ":"))
        for distribution in distributions
    }
    if len(fingerprints) != 1:
        raise ValueError(
            f"CEF manifest has ambiguous stable entries at version {newest_version!r} "
            f"for {platform!r}"
        )
    return distributions[0]


def latest_chrome_stable(payload: dict[str, Any]) -> str:
    if not isinstance(payload, dict):
        raise ValueError("Chrome for Testing payload must be a JSON object")
    channels = payload.get("channels")
    if not isinstance(channels, dict):
        raise ValueError("Chrome for Testing payload has no channels object")
    stable = channels.get("Stable")
    if not isinstance(stable, dict) or not isinstance(stable.get("version"), str):
        raise ValueError("Chrome for Testing payload has no Stable version")
    version = stable["version"]
    version_tuple(version)
    return version


def build_report(
    pinned_cef: str,
    pinned_chromium: str,
    stable_by_platform: dict[str, tuple[str, str, dict[str, Any]]],
    chrome_stable: str,
) -> dict[str, Any]:
    if not stable_by_platform:
        raise ValueError("at least one CEF release platform is required")

    cef_by_platform = {}
    for platform, (stable_cef, stable_chromium, archive) in stable_by_platform.items():
        cef_update = version_tuple(stable_cef) > version_tuple(pinned_cef)
        chromium_update = version_tuple(stable_chromium) > version_tuple(pinned_chromium)
        cef_by_platform[platform] = {
            "cef": stable_cef,
            "chromium": stable_chromium,
            "archive": archive,
            "cef_update_available": cef_update,
            "chromium_update_available": chromium_update,
        }

    cef_update_available = any(
        result["cef_update_available"] for result in cef_by_platform.values()
    )
    cef_chromium_update_available = any(
        result["chromium_update_available"] for result in cef_by_platform.values()
    )
    chrome_ahead = version_tuple(chrome_stable) > version_tuple(pinned_chromium)

    if cef_update_available or cef_chromium_update_available:
        recommendation = "review-and-upgrade-cef"
    elif chrome_ahead:
        recommendation = "watch-upstream-cef"
    else:
        recommendation = "current"

    return {
        "schema_version": 2,
        "platforms": list(cef_by_platform),
        "pinned": {
            "cef": pinned_cef,
            "chromium": pinned_chromium,
        },
        "upstream": {
            "stable_cef_by_platform": cef_by_platform,
            "chrome_stable": chrome_stable,
        },
        "signals": {
            "cef_update_available": cef_update_available,
            "stable_cef_chromium_update_available": cef_chromium_update_available,
            "platforms_with_cef_update": [
                platform
                for platform, result in cef_by_platform.items()
                if result["cef_update_available"]
            ],
            "platforms_with_chromium_update": [
                platform
                for platform, result in cef_by_platform.items()
                if result["chromium_update_available"]
            ],
            "chrome_stable_ahead_of_embedded_chromium": chrome_ahead,
        },
        "recommendation": recommendation,
    }


def markdown_summary(report: dict[str, Any]) -> str:
    pinned = report["pinned"]
    upstream = report["upstream"]
    signals = report["signals"]
    lines = [
        "## Openbrowser engine security/currency monitor",
        "",
        f"- Pinned CEF: `{pinned['cef']}`",
        f"- Embedded Chromium: `{pinned['chromium']}`",
    ]
    for platform, cef in upstream["stable_cef_by_platform"].items():
        archive = cef["archive"]
        lines.extend(
            [
                f"- Latest stable CEF ({platform}): `{cef['cef']}`",
                f"- Chromium in latest stable CEF ({platform}): `{cef['chromium']}`",
                f"- Standard archive ({platform}): `{archive['name']}`",
                f"- Official archive SHA-1 ({platform}): `{archive['sha1']}`",
                f"- Archive size/format ({platform}): `{archive['size']}` bytes / `"
                f"{archive['format']}`",
            ]
        )
    lines.extend(
        [
            f"- Chrome Stable: `{upstream['chrome_stable']}`",
            f"- New stable CEF available: `{signals['cef_update_available']}`",
            f"- Stable CEF Chromium update available: "
            f"`{signals['stable_cef_chromium_update_available']}`",
            f"- Chrome Stable ahead of embedded Chromium: "
            f"`{signals['chrome_stable_ahead_of_embedded_chromium']}`",
            f"- Recommendation: **{report['recommendation']}**",
            "",
            "Chrome moving ahead is an upstream risk signal, not permission to replace "
            "the supported CEF distribution with a Chrome binary.",
        ]
    )
    return "\n".join(lines)


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser()
    parser.add_argument("--cmake", default="cmake/OpenbrowserCEF.cmake")
    parser.add_argument(
        "--platform",
        dest="platforms",
        action="append",
        choices=DEFAULT_PLATFORMS,
        help="CEF platform to check; may be repeated (defaults to Windows and Linux)",
    )
    parser.add_argument("--cef-index", default=CEF_INDEX_URL)
    parser.add_argument("--chrome-json", default=CHROME_STABLE_URL)
    parser.add_argument("--output", default="engine-security-report.json")
    parser.add_argument("--fail-on-cef-update", action="store_true")
    return parser.parse_args()


def main() -> int:
    args = parse_args()
    try:
        pinned_cef, pinned_chromium = read_pinned_engine(Path(args.cmake))
        cef_index = read_json(args.cef_index)
        chrome_payload = read_json(args.chrome_json)
        platforms = list(dict.fromkeys(args.platforms or DEFAULT_PLATFORMS))
        stable_by_platform = {
            platform: latest_stable_cef(cef_index, platform)
            for platform in platforms
        }
        chrome_stable = latest_chrome_stable(chrome_payload)
        report = build_report(
            pinned_cef,
            pinned_chromium,
            stable_by_platform,
            chrome_stable,
        )
    except (OSError, ValueError, KeyError, TypeError, UnicodeError, json.JSONDecodeError) as exc:
        print(f"engine security monitor failed: {exc}", file=sys.stderr)
        return 1

    Path(args.output).write_text(
        json.dumps(report, indent=2, sort_keys=True) + "\n", encoding="utf-8"
    )
    summary = markdown_summary(report)
    print(summary)

    step_summary = os.environ.get("GITHUB_STEP_SUMMARY")
    if step_summary:
        with Path(step_summary).open("a", encoding="utf-8") as handle:
            handle.write(summary + "\n")

    signals = report["signals"]
    if (
        signals["cef_update_available"]
        or signals["stable_cef_chromium_update_available"]
    ):
        print(
            "::warning title=CEF upgrade review required::A newer stable CEF build "
            "is available. Review compatibility, security notes, checksums and the "
            "full browser test matrix before changing the pin."
        )
    elif signals["chrome_stable_ahead_of_embedded_chromium"]:
        print(
            "::warning title=Embedded Chromium trails Chrome Stable::Chrome Stable "
            "is newer than Openbrowser's embedded Chromium. Track upstream CEF; do "
            "not substitute Chrome for the supported CEF build."
        )

    if args.fail_on_cef_update and signals["cef_update_available"]:
        return 2
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
