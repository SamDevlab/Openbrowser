import pathlib
import struct
import subprocess
import sys
import unittest

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1] / "scripts"))
import local_renderer_ipc as ipc


class LocalProcessTests(unittest.TestCase):
    def test_round_trip_and_worker(self):
        self.assertEqual(ipc.measure_local("Olá"), 3)
        self.assertEqual(ipc.decode_frame(ipc.encode_frame({"x": "a"})), {"x": "a"})

    def test_reject_frames(self):
        for frame in (b"", b"\x00\x00\x00\x04x", struct.pack(">I", ipc.MAX_FRAME + 1),
                      b"\x00\x00\x00\x01\xff", b'\x00\x00\x00\x0d{"a":1,"a":2}'):
            with self.subTest(frame=frame), self.assertRaises((ValueError, UnicodeError)):
                ipc.decode_frame(frame)

    def test_reject_requests(self):
        for request in ({}, {"version": True, "operation": "measure", "text": ""},
                        {"version": 1, "operation": "open", "text": ""},
                        {"version": 1, "operation": "measure", "text": "x" * 16385}):
            with self.assertRaises(ValueError):
                ipc.handle(request)
        result = subprocess.run([sys.executable, ipc.__file__, "--worker"],
                                input=struct.pack(">I", ipc.MAX_FRAME + 1), capture_output=True)
        self.assertEqual(result.returncode, 2)
        self.assertEqual(result.stdout, b"")

    def test_timeout(self):
        with self.assertRaises(subprocess.TimeoutExpired):
            ipc.measure_local("test", timeout=0.000001)


if __name__ == "__main__":
    unittest.main()
