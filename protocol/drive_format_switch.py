"""Verify a mid-stream format switch from 1080p to 720p over USB."""

import os
from pathlib import Path
import re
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


def main(host, pin, code, seconds):
    adb('shell', 'am', 'force-stop', 'local.extdisplay')
    adb('shell', 'pm', 'clear', 'local.extdisplay')
    adb('logcat', '-c')
    started = adb('shell', 'am', 'start', '-W', '-n', 'local.extdisplay/.app.SetupActivity',
                  '--ez', 'resetPairing', 'true', '--es', 'host', host, '--ei', 'port', '27183',
                  '--es', 'fingerprint', pin, '--es', 'pairing', code)
    if 'Status: ok' not in started.stdout:
        raise RuntimeError(f'Could not start the client: {started.stdout}')
    deadline = time.monotonic() + int(seconds)
    while time.monotonic() < deadline:
        time.sleep(2)
    log = client_log()
    summaries = [line for line in log if 'Stream summary' in line]
    progress = [line for line in log if 'Progress:' in line]
    interruptions = [line for line in log if 'Stream ended' in line]
    print(f'Progress lines: {len(progress)}')
    if progress:
        print('Last progress: ' + progress[-1].split('ExtDisplayClient:')[-1].strip())
    for line in summaries:
        print('Summary: ' + line.split('ExtDisplayClient:')[-1].strip())
    print(f'Interruptions: {len(interruptions)}')
    for line in interruptions:
        print('  ' + line.split('ExtDisplayClient:')[-1].strip())
    return 0


if __name__ == '__main__':
    sys.exit(main(*sys.argv[1:]))
