import importlib.util
import tempfile
import unittest
from pathlib import Path


SCRIPT = Path(__file__).resolve().parents[1] / "scripts" / "engine_security_monitor.py"
ARCHIVE = {
    "name": "cef.tar.bz2",
    "sha1": "a" * 40,
    "size": 1234,
    "format": "tar.bz2",
}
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
        file_type="standard",
        checksum="a" * 40,
        archive_suffix=".tar.bz2",
    ):
        return {
            "cef_version": version,
            "channel": "stable",
            "chromium_version": chromium,
            "files": [
                {
                    "name": f"cef_binary_{version}_windows64{archive_suffix}",
                    "sha1": checksum,
                    "size": 1234,
                    "type": file_type,
                }
            ],
        }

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
        index = {
            "windows64": {
                "versions": [
                    {
                        "cef_version": "151.3.17+gf059e67+chromium-151.0.7922.138",
                        "channel": "stable",
                        "chromium_version": "151.0.7922.138",
                        "files": [
                            {
                                "name": "cef_binary_151.3.17+gf059e67+chromium-151.0.7922.138_windows64.tar.bz2",
                                "sha1": "a" * 40,
                                "size": 1234,
                                "type": "standard",
                            }
                        ],
                    },
                    {
                        "cef_version": "152.0.4+g6d60deb+chromium-152.0.7977.42",
                        "channel": "beta",
                        "chromium_version": "152.0.7977.42",
                    },
                ]
            }
        }
        cef, chromium, artifact = monitor.latest_stable_cef(index, "windows64")
        self.assertEqual(
            (cef, chromium),
            ("151.3.17+gf059e67+chromium-151.0.7922.138", "151.0.7922.138"),
        )
        self.assertEqual(artifact["format"], "tar.bz2")

    def test_latest_stable_selection_uses_version_not_manifest_order(self):
        older = self.stable_entry(
            "158.0.6+g1111111+chromium-158.0.8127.107", "158.0.8127.107"
        )
        newest = self.stable_entry(
            "158.0.7+g2222222+chromium-158.0.8127.108", "158.0.8127.108"
        )
        cef, chromium, artifact = monitor.latest_stable_cef(
            {"windows64": {"versions": [newest, older]}}, "windows64"
        )
        self.assertEqual(cef, newest["cef_version"])
        self.assertEqual(chromium, "158.0.8127.108")
        self.assertIn("158.0.7", artifact["name"])

    def test_latest_stable_requires_standard_archive_with_valid_checksum(self):
        entry = self.stable_entry(
            "158.0.7+g2222222+chromium-158.0.8127.108",
            "158.0.8127.108",
            file_type="client",
        )
        with self.assertRaisesRegex(ValueError, "exactly one standard archive"):
            monitor.latest_stable_cef({"windows64": {"versions": [entry]}}, "windows64")

        entry = self.stable_entry(
            "158.0.7+g2222222+chromium-158.0.8127.108",
            "158.0.8127.108",
            checksum="invalid",
        )
        with self.assertRaisesRegex(ValueError, "invalid SHA-1"):
            monitor.latest_stable_cef({"windows64": {"versions": [entry]}}, "windows64")

    def test_latest_stable_reports_supported_standard_archive_formats(self):
        version = "158.0.7+g2222222+chromium-158.0.8127.108"
        for suffix in (".tar.bz2", ".tar.xz", ".zip"):
            with self.subTest(suffix=suffix):
                entry = self.stable_entry(
                    version,
                    "158.0.8127.108",
                    archive_suffix=suffix,
                )
                _, _, artifact = monitor.latest_stable_cef(
                    {"windows64": {"versions": [entry]}}, "windows64"
                )
                self.assertEqual(artifact["format"], suffix[1:])

    def test_latest_stable_rejects_manifest_chromium_mismatch(self):
        entry = self.stable_entry(
            "158.0.7+g2222222+chromium-158.0.8127.108", "158.0.8127.107"
        )
        with self.assertRaisesRegex(ValueError, "disagrees"):
            monitor.latest_stable_cef({"windows64": {"versions": [entry]}}, "windows64")

    def test_chrome_ahead_without_new_cef_is_watch_signal(self):
        report = monitor.build_report(
            "151.3.17+gf059e67+chromium-151.0.7922.138",
            "151.0.7922.138",
            "151.3.17+gf059e67+chromium-151.0.7922.138",
            "151.0.7922.138",
            ARCHIVE,
            "153.0.8010.36",
            "windows64",
        )
        self.assertFalse(report["signals"]["cef_update_available"])
        self.assertTrue(
            report["signals"]["chrome_stable_ahead_of_embedded_chromium"]
        )
        self.assertEqual(report["recommendation"], "watch-upstream-cef")

    def test_new_stable_cef_requires_upgrade_review(self):
        report = monitor.build_report(
            "151.3.17+gf059e67+chromium-151.0.7922.138",
            "151.0.7922.138",
            "152.0.8+g1234567+chromium-152.0.7977.82",
            "152.0.7977.82",
            ARCHIVE,
            "153.0.8010.36",
            "windows64",
        )
        self.assertTrue(report["signals"]["cef_update_available"])
        self.assertEqual(report["recommendation"], "review-and-upgrade-cef")


if __name__ == "__main__":
    unittest.main()
