"""Interrupt the Windows server mid-stream and measure automatic recovery on the device."""

import os
from pathlib import Path
import subprocess
import sys
import time


ADB = str(Path.home() / 'AppData/Local/Android/Sdk/platform-tools/adb.exe')
SERIAL = os.environ.get('EXTDISPLAY_SERIAL', '')


def adb(*args, timeout=25):
    return subprocess.run([ADB, '-s', SERIAL, *args], capture_output=True, text=True, timeout=timeout)


def client_log():
    log = adb('logcat', '-d', '-s', 'ExtDisplayClient:*', '*:S')
    return [line for line in log.stdout.splitlines() if 'ExtDisplayClient' in line]


def main(host, pin, code):
    adb('shell', 'am', 'force-stop', 'local.extdisplay')
    adb('shell', 'pm', 'clear', 'local.extdisplay')
    adb('logcat', '-c')
    started = adb('shell', 'am', 'start', '-W', '-n', 'local.extdisplay/.app.SetupActivity',
                  '--ez', 'resetPairing', 'true', '--es', 'host', host, '--ei', 'port', '27183',
                  '--es', 'fingerprint', pin, '--es', 'pairing', code)
    if 'Status: ok' not in started.stdout:
        raise RuntimeError(f'Could not start the client: {started.stdout}')
    deadline = time.monotonic() + 12
    while time.monotonic() < deadline:
        if any('displayed' in line for line in client_log()):
            break
        time.sleep(0.5)
    else:
        raise RuntimeError('The client never started displaying frames')
    print('Stream established before interruption')
    return 0


if __name__ == '__main__':
    sys.exit(main(*sys.argv[1:]))
