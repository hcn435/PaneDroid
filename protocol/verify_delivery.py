"""End-to-end delivery check: tray starts the stream, the phone renders it, then it clears."""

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


def shot(path):
    remote = '/sdcard/e2e.png'
    adb('shell', 'screencap', '-p', remote)
    adb('pull', remote, path)
    adb('shell', 'rm', remote)
    return Path(path).stat().st_size


def main(tray_log, release_path, host, connected_png, cleared_png):
    deadline = time.monotonic() + 60
    pin = fprint = None
    while time.monotonic() < deadline:
        text = read(tray_log)
        m = re.search(r'Certificate: ([0-9a-f]{64})', text)
        if m:
            fprint = m.group(1)
        m = re.search(r'pairing=([0-9a-f]{32})', text)
        if m:
            pin = m.group(1)
        if pin and fprint:
            break
        time.sleep(1)
    if not (pin and fprint):
        print('FAIL tray did not publish the pairing code')
        return 1
    print(f'1. tray published a pairing code ({pin[:8]}...)')

    adb('shell', 'am', 'force-stop', 'local.extdisplay')
    adb('shell', 'pm', 'clear', 'local.extdisplay')
    adb('logcat', '-c')
    started = adb('shell', 'am', 'start', '-W', '-n', 'local.extdisplay/.app.SetupActivity',
                  '--ez', 'resetPairing', 'true', '--es', 'host', host, '--ei', 'port', '27183',
                  '--es', 'fingerprint', fprint, '--es', 'pairing', pin)
    if 'Status: ok' not in started.stdout:
        print('FAIL could not start the client:', started.stdout, started.stderr)
        return 1

    deadline = time.monotonic() + 30
    shown = 0
    while time.monotonic() < deadline:
        log = adb('logcat', '-d', '-s', 'ExtDisplayClient:*', '*:S').stdout
        for line in log.splitlines():
            m = re.search(r'displayed=(\d+)', line)
            if m:
                shown = max(shown, int(m.group(1)))
        if shown > 150:
            break
        time.sleep(1)
    if shown <= 60:
        print(f'FAIL the phone displayed only {shown} frames')
        return 1
    print(f'2. the phone displayed {shown} frames')

    connected_size = shot(connected_png)
    print(f'3. connected screenshot {connected_size} bytes')

    Path(release_path).write_text('release', encoding='ascii')
    time.sleep(10)
    cleared_size = shot(cleared_png)
    print(f'4. after stop the screenshot is {cleared_size} bytes')

    log = adb('logcat', '-d', '-s', 'ExtDisplayClient:*', '*:S').stdout
    summary = [line for line in log.splitlines() if 'Stream summary' in line]
    if summary:
        print('   ' + summary[-1].split('ExtDisplayClient:')[-1].strip())
    crash = adb('logcat', '-b', 'crash', '-d', '-t', '40').stdout
    if 'local.extdisplay' in crash:
        print('FAIL the client crashed')
        return 1
    if cleared_size > connected_size // 4:
        print('FAIL the surface was not cleared')
        return 1
    print('PASS end to end: tray, virtual display, pairing, streaming and clearing')
    return 0


if __name__ == '__main__':
    sys.exit(main(*sys.argv[1:]))
