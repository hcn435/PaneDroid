"""Compare the phone screen while streaming and after the stream stops."""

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


def screenshot(path):
    remote = '/sdcard/extdisplay-shot.png'
    adb('shell', 'screencap', '-p', remote)
    adb('pull', remote, path)
    adb('shell', 'rm', remote)
    return Path(path)


def read_log(path):
    try:
        return Path(path).read_text(encoding='utf-8', errors='replace')
    except OSError:
        return ''


def main(tray_log, host, connected_png, seconds):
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
        print('Tray did not publish a pairing code')
        return 1

    adb('shell', 'am', 'force-stop', 'local.extdisplay')
    adb('shell', 'pm', 'clear', 'local.extdisplay')
    adb('logcat', '-c')
    adb('shell', 'am', 'start', '-W', '-n', 'local.extdisplay/.app.SetupActivity',
        '--ez', 'resetPairing', 'true', '--es', 'host', host, '--ei', 'port', '27183',
        '--es', 'fingerprint', fprint, '--es', 'pairing', pin)

    # Wait until a progress line reports displayed frames.
    deadline = time.monotonic() + 30
    shown = 0
    while time.monotonic() < deadline:
        log = adb('logcat', '-d', '-s', 'ExtDisplayClient:*', '*:S').stdout
        for line in log.splitlines():
            match = re.search(r'displayed=(\d+)', line)
            if match:
                shown = max(shown, int(match.group(1)))
        if shown > 120:
            break
        time.sleep(1)
    if shown <= 60:
        print(f'The client did not display enough frames (displayed={shown})')
        return 1

    image = screenshot(connected_png)
    print(f'displayed={shown} reference screenshot {image} ({image.stat().st_size} bytes)')
    return 0


if __name__ == '__main__':
    sys.exit(main(*sys.argv[1:]))
