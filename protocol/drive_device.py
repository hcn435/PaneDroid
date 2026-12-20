"""Drive the real Redmi device against the Windows server using its reported fingerprint and code."""

import os
from pathlib import Path
import subprocess
import sys
import time


ROOT = Path(__file__).resolve().parents[1]
ADB = str(Path.home() / 'AppData/Local/Android/Sdk/platform-tools/adb.exe')
SERIAL = os.environ.get('EXTDISPLAY_SERIAL', '')
HOST = os.environ.get('EXTDISPLAY_HOST', '127.0.0.1')


def adb(*args, timeout=25):
    return subprocess.run([ADB, '-s', SERIAL, *args], capture_output=True, text=True, timeout=timeout)


def main(pin, code, seconds, host=HOST):
    # A previous run may still hold the socket or a stale certificate pin.
    adb('shell', 'am', 'force-stop', 'local.extdisplay')
    adb('shell', 'pm', 'clear', 'local.extdisplay')
    adb('logcat', '-c')
    started = adb('shell', 'am', 'start', '-W', '-n', 'local.extdisplay/.app.SetupActivity',
                  '--ez', 'resetPairing', 'true',
                  '--es', 'host', host, '--ei', 'port', '27183', '--es', 'fingerprint', pin,
                  '--es', 'pairing', code)
    if 'Status: ok' not in started.stdout:
        raise RuntimeError(f'Could not start the client: {started.stdout} {started.stderr}')
    deadline = time.monotonic() + int(seconds)
    while time.monotonic() < deadline:
        log = adb('logcat', '-d', '-s', 'ExtDisplayClient:*', '*:S')
        if 'Stream summary' in log.stdout:
            break
        time.sleep(1)
    log = adb('logcat', '-d', '-s', 'ExtDisplayClient:*', '*:S')
    print('\n'.join(line for line in log.stdout.splitlines() if 'ExtDisplayClient' in line)[-1500:])
    crash = adb('logcat', '-b', 'crash', '-d', '-t', '60')
    if 'local.extdisplay' in crash.stdout:
        print('CRASH:', '\n'.join(line for line in crash.stdout.splitlines()
                                  if 'local.extdisplay' in line or 'FATAL' in line)[:1500])
    focus = adb('shell', 'dumpsys', 'window', 'windows')
    print('\n'.join(line for line in focus.stdout.splitlines() if 'mCurrentFocus' in line))
    return 0


if __name__ == '__main__':
    sys.exit(main(*sys.argv[1:]))
