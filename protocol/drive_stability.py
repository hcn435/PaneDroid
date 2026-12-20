"""Sample the device and server for a long-running stability run over USB."""

import os
from pathlib import Path
import re
import subprocess
import sys
import time


ADB = str(Path.home() / 'AppData/Local/Android/Sdk/platform-tools/adb.exe')
SERIAL = os.environ.get('EXTDISPLAY_SERIAL', '')
PROGRESS = re.compile(r'Progress: (\d+) displayed, (\d+) presented in ([\d.]+) s')
SUMMARY = re.compile(r'Stream summary: submitted=(\d+) decoded=(\d+) displayed=(\d+) presented=(\d+) errors=(\d+)')


def adb(*args, timeout=25):
    return subprocess.run([ADB, '-s', SERIAL, *args], capture_output=True, text=True, timeout=timeout)


def client_log():
    log = adb('logcat', '-d', '-s', 'ExtDisplayClient:*', '*:S')
    return [line for line in log.stdout.splitlines() if 'ExtDisplayClient' in line]


def device_thermal():
    # Only report CPU/GPU thermal zones; other zone types carry unrelated raw values.
    out = adb('shell',
              'for z in /sys/class/thermal/thermal_zone*; do '
              't=$(cat $z/type 2>/dev/null); case "$t" in cpu*|gpu*|soc*|*_tsens|*tsens*) '
              'cat $z/temp 2>/dev/null;; esac; done')
    values = []
    for line in out.stdout.split():
        try:
            value = int(line)
        except ValueError:
            continue
        if 0 < value < 150000:
            values.append(value / 1000.0 if value > 1000 else float(value))
    return max(values) if values else None


def device_battery():
    out = adb('shell', 'dumpsys battery')
    level = re.search(r'level: (\d+)', out.stdout)
    temperature = re.search(r'temperature: (\d+)', out.stdout)
    return (int(level.group(1)) if level else None,
            int(temperature.group(1)) / 10.0 if temperature else None)


def main(minutes):
    samples = []
    started = time.monotonic()
    for index in range(int(minutes)):
        target = started + (index + 1) * 60
        while time.monotonic() < target:
            time.sleep(1)
        log = client_log()
        progress = [PROGRESS.search(line) for line in log]
        progress = [match for match in progress if match]
        summary = [SUMMARY.search(line) for line in log]
        summary = [match for match in summary if match]
        battery_level, battery_temperature = device_battery()
        thermal = device_thermal()
        if progress:
            displayed, presented, seconds = progress[-1].groups()
            entry = f'minute {index + 1}: displayed={displayed} presented={presented} elapsed={seconds}s'
        else:
            entry = f'minute {index + 1}: no progress line'
        if summary:
            entry += f' | last summary submitted={summary[-1].group(1)} errors={summary[-1].group(5)}'
        entry += f' | battery={battery_level}% battery_temp={battery_temperature}C thermal_max={thermal}C'
        samples.append(entry)
        print(entry, flush=True)
    log = client_log()
    disconnects = [line for line in log if 'Stream ended' in line]
    print(f'Stream interruptions during run: {len(disconnects)}', flush=True)
    for line in disconnects:
        print('  ' + line.split('ExtDisplayClient:')[-1].strip(), flush=True)
    return 0


if __name__ == '__main__':
    sys.exit(main(*sys.argv[1:]))
