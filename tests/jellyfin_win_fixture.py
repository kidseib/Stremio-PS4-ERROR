"""Runs the live Jellyfin client test against the local mock server.

Windows has no libcurl backend, so the desktop `jellyfin_live` target cannot
run there. This keeps the same proof without a live server: tools/mock_jellyfin.py
on a free port, and the test binary pointed at it through WinHTTP. The test
signs in, lists libraries and items, fetches details and artwork, negotiates
playback and reads the film bytes.

    python tests/jellyfin_win_fixture.py build-win/jellyfin_win_local.exe
"""

import os
import socket
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
MOCK = os.path.join(os.path.dirname(HERE), 'tools', 'mock_jellyfin.py')


def unused_port():
    probe = socket.socket()
    probe.bind(('127.0.0.1', 0))
    port = probe.getsockname()[1]
    probe.close()
    return port


def wait_for_port(port, seconds=10):
    deadline = time.time() + seconds
    while time.time() < deadline:
        try:
            with socket.create_connection(('127.0.0.1', port), timeout=0.5):
                return True
        except OSError:
            time.sleep(0.1)
    return False


def main():
    if len(sys.argv) < 2:
        print('usage: jellyfin_win_fixture.py <test-executable>', file=sys.stderr)
        return 2
    port = unused_port()
    mock = subprocess.Popen([sys.executable, MOCK, str(port)],
                            stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    try:
        if not wait_for_port(port):
            print('the mock Jellyfin server did not start', file=sys.stderr)
            return 1
        try:
            done = subprocess.run([sys.argv[1], 'http://127.0.0.1:%d' % port], timeout=120)
        finally:
            mock.terminate()
            try:
                mock.wait(timeout=5)
            except subprocess.TimeoutExpired:
                mock.kill()
    finally:
        if mock.poll() is None:
            mock.kill()
    if done.returncode != 0:
        return done.returncode
    print('Local Jellyfin self-test passed: sign-in, libraries, items, details, artwork, playback, progress')
    return 0


if __name__ == '__main__':
    sys.exit(main())
