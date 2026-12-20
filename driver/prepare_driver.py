"""Adapt the pinned Microsoft IddCx sample into the Phase 0 driver package."""

from pathlib import Path
import re
import shutil
import sys


ROOT = Path(__file__).resolve().parents[1]
UPSTREAM = ROOT / 'build' / 'upstream'
SAMPLE = UPSTREAM / 'video' / 'IndirectDisplay'


def replace_once(text, old, new):
    if text.count(old) != 1:
        raise ValueError(f'Expected one upstream match for {old!r}')
    return text.replace(old, new)


def replace_pattern(text, pattern, replacement):
    result, count = re.subn(pattern, lambda _: replacement, text, flags=re.MULTILINE | re.DOTALL)
    if count != 1:
        raise ValueError(f'Expected one upstream match for {pattern!r}, got {count}')
    return result


def main(output):
    output.mkdir(parents=True, exist_ok=True)
    driver_dir = SAMPLE / 'IddSampleDriver'
    driver = (driver_dir / 'Driver.cpp').read_text(encoding='utf-8-sig')
    driver = replace_once(driver, 'static constexpr DWORD IDD_SAMPLE_MONITOR_COUNT = 3; // If monitor count > ARRAYSIZE(s_SampleMonitors), we create edid-less monitors',
                          'static constexpr DWORD IDD_SAMPLE_MONITOR_COUNT = 1;')
    driver = replace_pattern(driver, r'    \{ 1600,  900, 60 \},\n    \{ 1024,  768, 75 \},', '    { 1280,  720, 60 },')
    driver = replace_pattern(driver, r'    if \(ConnectorIndex >= ARRAYSIZE\(s_SampleMonitors\)\).*?\n    // ==============================\n    // TODO: The monitor',
                             '    MonitorInfo.MonitorDescription.DataSize = 0;\n    MonitorInfo.MonitorDescription.pData = nullptr;\n\n    // ==============================\n    // TODO: The monitor')
    driver = replace_once(driver, '    CoCreateGuid(&MonitorInfo.MonitorContainerId);',
                          '    MonitorInfo.MonitorContainerId = { 0xd59d2956, 0x5306, 0x4738, { 0xa4, 0xcd, 0xce, 0xff, 0xdc, 0x7a, 0xb9, 0x80 } };')
    driver = replace_pattern(driver, r'^    TargetModes\.push_back\(CreateIddCxTargetMode\(3840,.*?TargetModes\.push_back\(CreateIddCxTargetMode\(1024,  768, 60\)\);',
                             '    TargetModes.push_back(CreateIddCxTargetMode(1920, 1080, 60));\n    TargetModes.push_back(CreateIddCxTargetMode(1280,  720, 60));')
    for old, new in (('IddSample Device', 'Extended Display'), ('IddSample Model', 'Extended Display Phase 0'), ('L"Microsoft"', 'L"Extended Display Project"')):
        driver = replace_once(driver, old, new)
    (output / 'Driver.cpp').write_text(driver, encoding='utf-8')
    header = (driver_dir / 'Driver.h').read_text(encoding='utf-8-sig')
    header = replace_once(header, '#include <windows.h>', '#include <windows.h>\n#undef WIN32_NO_STATUS\n#include <ntstatus.h>')
    (output / 'Driver.h').write_text(header, encoding='utf-8')
    trace = (driver_dir / 'Trace.h').read_text(encoding='utf-8-sig')
    trace = replace_once(trace, '(b254994f,46e6,4718,80a0,0a3aa50d6ce4)', '(62237436,27bc,4981,b0b1,caaf86a34c52)')
    (output / 'Trace.h').write_text(trace, encoding='utf-8')
    shutil.copyfile(UPSTREAM / 'LICENSE', output / 'LICENSE-Microsoft.txt')

    inf = (driver_dir / 'IddSampleDriver.inf').read_text(encoding='utf-8-sig')
    inf = inf.replace('IddSampleDriver', 'ExtDisplayPhase0').replace('NT$ARCH$', 'NTamd64')
    inf = replace_pattern(inf, r'^DriverVer=.*?\n', 'DriverVer=12/01/2026,0.1.0.2\n')
    inf = replace_once(inf, '$UMDFVERSION$', '2.25.0')
    if 'UmdfExtensions = IddCx0102' not in inf:
        raise ValueError('Expected the upstream IddCx UMDF extension service name')
    inf = replace_once(inf, '<Your manufacturer name>', 'Extended Display Project')
    (output / 'ExtDisplayPhase0.inf').write_text(inf, encoding='ascii')

    shutil.copyfile(ROOT / 'driver' / 'device.cpp', output / 'device.cpp')


if __name__ == '__main__':
    main(Path(sys.argv[1]).resolve() if len(sys.argv) == 2 else ROOT / 'build' / 'phase0-driver')
