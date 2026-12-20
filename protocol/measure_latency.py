"""Measure end-to-end frame latency by having the phone echo its own clock.

The server stamps each frame with a monotonic microsecond value that starts at zero when the
session begins. The phone records the local arrival time of the same frames. Comparing the two
series gives the change in one-way latency (jitter), and the keyframe request round trip gives an
independent transport figure. Both avoid needing a shared clock.
"""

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


def read(path):
    try:
        return Path(path).read_text(encoding='utf-8', errors='replace')
    except OSError:
        return ''


def main(hold_log, host, seconds):
    deadline = time.monotonic() + 40
    pin = fprint = None
    while time.monotonic() < deadline:
        text = read(hold_log)
        m = re.search(r'Certificate: ([0-9a-f]{64})', text)
        if m:
            fprint = m.group(1)
        for m in re.finditer(r'pairing=([0-9a-f]{32})', text):
            pin = m.group(1)
        if pin and fprint:
            break
        time.sleep(1)
    if not (pin and fprint):
        print('no pairing code in the hold log')
        return 1

    adb('shell', 'am', 'force-stop', 'local.extdisplay')
    adb('shell', 'pm', 'clear', 'local.extdisplay')
    adb('logcat', '-c')
    started = adb('shell', 'am', 'start', '-W', '-n', 'local.extdisplay/.app.SetupActivity',
                  '--ez', 'resetPairing', 'true', '--es', 'host', host, '--ei', 'port', '27183',
                  '--es', 'fingerprint', fprint, '--es', 'pairing', pin)
    if 'Status: ok' not in started.stdout:
        print('could not start the client:', started.stdout, started.stderr)
        return 1

    deadline = time.monotonic() + int(seconds)
    shown = 0
    while time.monotonic() < deadline:
        log = adb('logcat', '-d', '-s', 'ExtDisplayClient:*', '*:S').stdout
        for line in log.splitlines():
            m = re.search(r'displayed=(\d+)', line)
            if m:
                shown = max(shown, int(m.group(1)))
        if shown > 200:
            break
        time.sleep(1)

    log = adb('logcat', '-d', '-s', 'ExtDisplayClient:*', '*:S').stdout
    for line in log.splitlines():
        if 'ExtDisplayClient' in line and ('Progress' in line or 'Jitter' in line
                                           or 'Keyframe round' in line or 'Stream summary' in line):
            print(line.split('ExtDisplayClient:')[-1].strip())
    return 0 if shown > 60 else 1


if __name__ == '__main__':
    sys.exit(main(*sys.argv[1:]))
