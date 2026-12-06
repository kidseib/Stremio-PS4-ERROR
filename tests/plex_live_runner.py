#!/usr/bin/env python3
"""Starts tools/mock_plex.py on a free port, runs the Plex live test, stops it."""
import socket
import subprocess
import sys
import time
from pathlib import Path

binary, root = sys.argv[1], Path(sys.argv[2])
with socket.socket() as s:
    s.bind(("127.0.0.1", 0))
    port = s.getsockname()[1]

server = subprocess.Popen(
    [sys.executable, str(root / "tools" / "mock_plex.py"), str(port)],
    stdout=subprocess.DEVNULL,
    stderr=subprocess.DEVNULL,
)
try:
    for _ in range(100):
        try:
            with socket.create_connection(("127.0.0.1", port), timeout=0.1):
                break
        except OSError:
            time.sleep(0.02)
    result = subprocess.run([binary, f"http://127.0.0.1:{port}"], timeout=30)
    sys.exit(result.returncode)
finally:
    server.terminate()
    server.wait(timeout=5)
