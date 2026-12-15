import importlib.util
import itertools
import tempfile
import unittest
from pathlib import Path


SCRIPT = Path(__file__).resolve().parents[1] / "scripts" / "engine_security_monitor.py"
SPEC = importlib.util.spec_from_file_location("engine_security_monitor", SCRIPT)
assert SPEC is not None and SPEC.loader is not None
monitor = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(monitor)


class EngineSecurityMonitorTests(unittest.TestCase):
    @staticmethod
    def stable_entry(
        version,
        chromium,
        *,
        platform="windows64",
        file_type="standard",
        checksum="a" * 40,
        size=1234,
        archive_suffix=".tar.bz2",
    ):
        return {
            "cef_version": version,
            "channel": "stable",
            "chromium_version": chromium,
            "files": [
                {
                    "name": f"cef_binary_{version}_{platform}{archive_suffix}",
                    "sha1": checksum,
                    "size": size,
                    "type": file_type,
                }
            ],
        }

    @staticmethod
    def stable_index(entries, platform="windows64"):
        return {platform: {"versions": list(entries)}}

    def test_reads_pinned_cef_and_chromium(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "OpenbrowserCEF.cmake"
            path.write_text(
                'set(OPENBROWSER_CEF_VERSION "151.3.17+gf059e67+chromium-151.0.7922.138")\n',
                encoding="utf-8",
            )
            self.assertEqual(
                monitor.read_pinned_engine(path),
                (
                    "151.3.17+gf059e67+chromium-151.0.7922.138",
                    "151.0.7922.138",
                ),
            )

    def test_latest_stable_cef_ignores_newer_beta(self):
        stable = self.stable_entry(
            "151.3.17+gf059e67+chromium-151.0.7922.138", "151.0.7922.138"
        )
        beta = {
            "cef_version": "152.0.4+g6d60deb+chromium-152.0.7977.42",
            "channel": "beta",
            "chromium_version": "152.0.7977.42",
        }
        cef, chromium, artifact = monitor.latest_stable_cef(
            self.stable_index([stable, beta]), "windows64"
        )
        self.assertEqual(
            (cef, chromium),
            ("151.3.17+gf059e67+chromium-151.0.7922.138", "151.0.7922.138"),
        )
        self.assertEqual(artifact["format"], "tar.bz2")

    def test_latest_stable_selection_uses_version_for_multiple_permutations(self):
        oldest = self.stable_entry(
            "158.0.5+g1111111+chromium-158.0.8127.106", "158.0.8127.106"
        )
        older = self.stable_entry(
            "158.0.6+g1111111+chromium-158.0.8127.107", "158.0.8127.107"
        )
        newest = self.stable_entry(
            "158.0.7+g2222222+chromium-158.0.8127.108", "158.0.8127.108"
        )
        for entries in itertools.permutations([oldest, older, newest]):
            with self.subTest(order=[entry["cef_version"] for entry in entries]):
                cef, chromium, artifact = monitor.latest_stable_cef(
                    self.stable_index(entries), "windows64"
                )
                self.assertEqual(cef, newest["cef_version"])
                self.assertEqual(chromium, "158.0.8127.108")
                self.assertIn("158.0.7", artifact["name"])

    def test_latest_stable_requires_one_standard_archive(self):
        entry = self.stable_entry(
            "158.0.7+g2222222+chromium-158.0.8127.108",
            "158.0.8127.108",
            file_type="client",
        )
        with self.assertRaisesRegex(ValueError, "exactly one standard archive"):
            monitor.latest_stable_cef(self.stable_index([entry]), "windows64")

        entry = self.stable_entry(
            "158.0.7+g2222222+chromium-158.0.8127.108", "158.0.8127.108"
        )
        entry["files"].append(dict(entry["files"][0]))
        with self.assertRaisesRegex(ValueError, "exactly one standard archive"):
            monitor.latest_stable_cef(self.stable_index([entry]), "windows64")

    def test_latest_stable_rejects_invalid_archive_metadata(self):
        version = "158.0.7+g2222222+chromium-158.0.8127.108"
        invalid_cases = (
            ({"sha1": "invalid"}, "invalid SHA-1"),
            ({"size": 0}, "invalid size"),
            ({"size": True}, "invalid size"),
            ({"name": "cef_binary_unexpected_windows64.zip"}, "unsupported name"),
        )
        for updates, message in invalid_cases:
            with self.subTest(updates=updates):
                entry = self.stable_entry(version, "158.0.8127.108")
                entry["files"][0].update(updates)
                with self.assertRaisesRegex(ValueError, message):
                    monitor.latest_stable_cef(self.stable_index([entry]), "windows64")

    def test_latest_stable_reports_supported_standard_archive_formats(self):
        version = "158.0.7+g2222222+chromium-158.0.8127.108"
        for suffix in (".tar.bz2", ".tar.xz", ".zip"):
            with self.subTest(suffix=suffix):
                entry = self.stable_entry(
                    version, "158.0.8127.108", archive_suffix=suffix
                )
                _, _, artifact = monitor.latest_stable_cef(
                    self.stable_index([entry]), "windows64"
                )
                self.assertEqual(artifact["format"], suffix[1:])

    def test_latest_stable_rejects_malformed_versions(self):
        with self.assertRaisesRegex(ValueError, "invalid numeric version"):
            monitor.version_tuple("158.invalid.7")
        entry = self.stable_entry("158.bad.7+g2222222+chromium-158.0.8127.108", "158.0.8127.108")
        with self.assertRaisesRegex(ValueError, "invalid CEF stable version"):
            monitor.latest_stable_cef(self.stable_index([entry]), "windows64")

    def test_latest_stable_rejects_manifest_chromium_mismatch(self):
        entry = self.stable_entry(
            "158.0.7+g2222222+chromium-158.0.8127.108", "158.0.8127.107"
        )
        with self.assertRaisesRegex(ValueError, "disagrees"):
            monitor.latest_stable_cef(self.stable_index([entry]), "windows64")

    def test_latest_stable_rejects_ambiguous_equal_version_entries(self):
        version = "158.0.7+g2222222+chromium-158.0.8127.108"
        first = self.stable_entry(version, "158.0.8127.108")
        conflicting = self.stable_entry(version, "158.0.8127.108", checksum="b" * 40)
        with self.assertRaisesRegex(ValueError, "ambiguous stable entries"):
            monitor.latest_stable_cef(
                self.stable_index([first, conflicting]), "windows64"
            )

        self.assertEqual(
            monitor.latest_stable_cef(
                self.stable_index([first, self.stable_entry(version, "158.0.8127.108")]),
                "windows64",
            )[0],
            version,
        )

    def test_monitor_checks_both_release_platforms(self):
        for platform in monitor.DEFAULT_PLATFORMS:
            with self.subTest(platform=platform):
                entry = self.stable_entry(
                    "158.0.7+g2222222+chromium-158.0.8127.108",
                    "158.0.8127.108",
                    platform=platform,
                )
                self.assertEqual(
                    monitor.latest_stable_cef(
                        {platform: {"versions": [entry]}}, platform
                    )[2]["name"],
                    entry["files"][0]["name"],
                )

    def test_chrome_ahead_without_new_cef_is_watch_signal(self):
        pinned_cef = "151.3.17+gf059e67+chromium-151.0.7922.138"
        stable = (pinned_cef, "151.0.7922.138", ARCHIVE)
        report = monitor.build_report(
            pinned_cef,
            "151.0.7922.138",
            {"windows64": stable, "linux64": stable},
            "153.0.8010.36",
        )
        self.assertFalse(report["signals"]["cef_update_available"])
        self.assertTrue(report["signals"]["chrome_stable_ahead_of_embedded_chromium"])
        self.assertEqual(report["recommendation"], "watch-upstream-cef")
        self.assertEqual(report["platforms"], ["windows64", "linux64"])

    def test_new_stable_cef_on_one_platform_requires_upgrade_review(self):
        pinned_cef = "151.3.17+gf059e67+chromium-151.0.7922.138"
        current = (pinned_cef, "151.0.7922.138", ARCHIVE)
        newer = (
            "152.0.8+g1234567+chromium-152.0.7977.82",
            "152.0.7977.82",
            ARCHIVE,
        )
        report = monitor.build_report(
            pinned_cef,
            "151.0.7922.138",
            {"windows64": newer, "linux64": current},
            "153.0.8010.36",
        )
        self.assertTrue(report["signals"]["cef_update_available"])
        self.assertEqual(report["signals"]["platforms_with_cef_update"], ["windows64"])
        self.assertEqual(report["recommendation"], "review-and-upgrade-cef")


ARCHIVE = {
    "name": "cef.tar.bz2",
    "sha1": "a" * 40,
    "size": 1234,
    "format": "tar.bz2",
}


if __name__ == "__main__":
    unittest.main()
