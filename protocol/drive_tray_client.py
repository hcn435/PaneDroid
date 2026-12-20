"""Connect the phone to the tray-started service and report what the tray reported."""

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


def read_log(path):
    try:
        return Path(path).read_text(encoding='utf-8', errors='replace')
    except OSError:
        return ''


def main(tray_log, release_path, seconds, host='127.0.0.1'):
    deadline = time.monotonic() + 60
    pin = None
    fprint = None
    text = ''
    while time.monotonic() < deadline:
        text = read_log(tray_log)
        if not fprint:
            match = re.search(r'Certificate: ([0-9a-f]{64})', text)
            if match:
                fprint = match.group(1)
        if not pin:
            match = re.search(r'pairing=([0-9a-f]{32})', text)
            if match:
                pin = match.group(1)
        if pin and fprint:
            break
        time.sleep(1)
    if not pin or not fprint:
        print(f'Tray did not report a pairing code and certificate after {int(deadline - time.monotonic())} s')
        print('tray log tail:')
        print(text[-800:])
        return 1

    print(f'Tray certificate: {fprint}')
    print(f'Tray pairing code: {pin}')
    print(f'Connecting the phone to {host}:27183')

    adb('shell', 'am', 'force-stop', 'local.extdisplay')
    adb('shell', 'pm', 'clear', 'local.extdisplay')
    adb('logcat', '-c')
    started = adb('shell', 'am', 'start', '-W', '-n', 'local.extdisplay/.app.SetupActivity',
                  '--ez', 'resetPairing', 'true', '--es', 'host', host, '--ei', 'port', '27183',
                  '--es', 'fingerprint', fprint, '--es', 'pairing', pin)
    if 'Status: ok' not in started.stdout:
        print('Could not start the client:', started.stdout, started.stderr)
        return 1

    deadline = time.monotonic() + int(seconds)
    while time.monotonic() < deadline:
        log = adb('logcat', '-d', '-s', 'ExtDisplayClient:*', '*:S')
        if 'Stream summary' in log.stdout or 'Jitter ms' in log.stdout:
            break
        time.sleep(1)

    log = adb('logcat', '-d', '-s', 'ExtDisplayClient:*', '*:S')
    for line in log.stdout.splitlines():
        if 'ExtDisplayClient' in line and ('Progress' in line or 'Stream summary' in line or 'Jitter' in line):
            print(line.split('ExtDisplayClient:')[-1].strip())
    Path(release_path).write_text('release', encoding='ascii')
    time.sleep(6)
    print('--- tray log after the client ran ---')
    print(read_log(tray_log)[-1200:])
    return 0


if __name__ == '__main__':
    sys.exit(main(*sys.argv[1:]))
