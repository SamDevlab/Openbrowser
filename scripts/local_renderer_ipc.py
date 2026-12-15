"""Bounded local process experiment. This is not an OS sandbox."""

import json
import struct
import subprocess
import sys

MAX_FRAME = 65536


def _unique(pairs):
    result = {}
    for key, value in pairs:
        if key in result:
            raise ValueError("duplicate key")
        result[key] = value
    return result


def encode_frame(value):
    payload = json.dumps(value, ensure_ascii=False, separators=(",", ":")).encode("utf-8")
    if len(payload) > MAX_FRAME:
        raise ValueError("frame too large")
    return struct.pack(">I", len(payload)) + payload


def decode_frame(frame):
    if len(frame) < 4:
        raise ValueError("truncated header")
    size = struct.unpack(">I", frame[:4])[0]
    if size > MAX_FRAME or len(frame) != size + 4:
        raise ValueError("invalid frame length")
    return json.loads(frame[4:].decode("utf-8", errors="strict"), object_pairs_hook=_unique)


def handle(request):
    if not isinstance(request, dict) or set(request) != {"version", "operation", "text"}:
        raise ValueError("invalid request")
    if type(request["version"]) is not int or request["version"] != 1:
        raise ValueError("unsupported version")
    if request["operation"] != "measure" or not isinstance(request["text"], str):
        raise ValueError("unsupported operation")
    if len(request["text"]) > 16384:
        raise ValueError("text too long")
    return {"version": 1, "characters": len(request["text"])}


def measure_local(text, timeout=2):
    request = encode_frame({"version": 1, "operation": "measure", "text": text})
    # subprocess.run kills and waits for the owned worker on timeout.
    child = subprocess.run(
        [sys.executable, __file__, "--worker"], input=request, capture_output=True,
        timeout=timeout, check=True,
    )
    response = decode_frame(child.stdout)
    if (not isinstance(response, dict) or set(response) != {"version", "characters"}
            or type(response["version"]) is not int or response["version"] != 1
            or type(response["characters"]) is not int or not 0 <= response["characters"] <= 16384):
        raise ValueError("invalid response")
    return response["characters"]


def worker():
    header = sys.stdin.buffer.read(4)
    if len(header) != 4:
        return 2
    size = struct.unpack(">I", header)[0]
    if size > MAX_FRAME:
        return 2
    payload = sys.stdin.buffer.read(size)
    if len(payload) != size or sys.stdin.buffer.read(1):
        return 2
    try:
        response = handle(decode_frame(header + payload))
        sys.stdout.buffer.write(encode_frame(response))
        return 0
    except (ValueError, UnicodeError, RecursionError):
        return 2


if __name__ == "__main__":
    sys.exit(worker() if sys.argv[1:] == ["--worker"] else 2)
