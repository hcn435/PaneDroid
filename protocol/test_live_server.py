"""End-to-end check: virtual display + native Windows server + Kotlin receiver on loopback."""

from pathlib import Path
import ssl
import subprocess
import sys
import time
from uuid import uuid4
import hashlib


ROOT = Path(__file__).resolve().parents[1]
BUILD = ROOT / 'build'


def main(java, classpath, openssl, frames):
    run_id = uuid4().hex
    scratch = BUILD / 'wire-cpp'
    cert = scratch / f'{run_id}-server.pem'
    key = scratch / f'{run_id}-secret.pem'
    pfx = scratch / f'{run_id}-server.pfx'
    log = scratch / f'{run_id}-server.log'
    device_log = scratch / f'{run_id}-device.log'
    try:
        subprocess.run([openssl, 'req', '-x509', '-newkey', 'rsa:2048', '-noenc', '-sha256', '-days', '1',
                        '-subj', '/CN=ExtDisplay Live Fixture', '-addext', 'extendedKeyUsage=serverAuth',
                        '-keyout', str(key), '-out', str(cert)], check=True, capture_output=True, timeout=15)
        subprocess.run([openssl, 'pkcs12', '-export', '-inkey', str(key), '-in', str(cert), '-out', str(pfx),
                        '-passout', 'pass:extdisplay-live', '-keypbe', 'PBE-SHA1-3DES',
                        '-certpbe', 'PBE-SHA1-3DES', '-macalg', 'sha1'], check=True, capture_output=True, timeout=15)
        pin = hashlib.sha256(ssl.PEM_cert_to_DER_cert(cert.read_text(encoding='ascii'))).hexdigest()
        helper = str(BUILD / 'phase0-driver' / 'ExtDisplayPhase0Device.exe')
        topology = str(BUILD / 'wire-cpp' / 'display_paths.exe')
        device = subprocess.Popen([helper], stdin=subprocess.PIPE, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        server = None
        try:
            time.sleep(4)
            subprocess.run([topology, '--extend'], check=True, capture_output=True, timeout=10)
            monitors = subprocess.run([str(BUILD / 'wire-cpp' / 'capture_wgc.exe'), '--list'],
                                      check=True, capture_output=True, text=True, timeout=10).stdout
            secondary = next((row.split()[0] for row in monitors.splitlines()
                              if ' primary=0 ' in row and row.endswith(',1080')), None)
            if secondary is None:
                raise RuntimeError('No 1080p secondary monitor was found')
            with log.open('w', encoding='utf-8') as output:
                server = subprocess.Popen([str(BUILD / 'stream' / 'extdisplay-server.exe'),
                                           '--certificate', str(pfx), '--password', 'extdisplay-live',
                                           '--display', secondary, '--address', '127.0.0.1', '--port', '27183',
                                           '--frames', str(frames)],
                                          stdout=output, stderr=subprocess.STDOUT)
                deadline = time.monotonic() + 10
                code = None
                while time.monotonic() < deadline and server.poll() is None:
                    text = log.read_text(encoding='utf-8', errors='replace')
                    line = next((row for row in text.splitlines() if row.startswith('Pairing code: ')), None)
                    if line is not None:
                        code = line.split(':', 1)[1].strip()
                        break
                    time.sleep(0.05)
                if code is None:
                    print(log.read_text(encoding='utf-8', errors='replace').strip().encode('ascii', 'replace').decode('ascii'))
                    raise RuntimeError('Server did not report a pairing code')
                result = subprocess.run([java, '-cp', classpath, 'local.extdisplay.protocol.LiveServerTestKt',
                                         '27183', pin, code, str(frames)],
                                        capture_output=True, text=True, timeout=40)
                print(result.stdout.strip())
                if result.returncode != 0:
                    print(result.stderr.strip().encode('ascii', 'replace').decode('ascii'))
                    print(log.read_text(encoding='utf-8', errors='replace').strip().encode('ascii', 'replace').decode('ascii'))
                    raise RuntimeError('Kotlin receiver failed')
                print(log.read_text(encoding='utf-8', errors='replace').strip().encode('ascii', 'replace').decode('ascii'))
        finally:
            if server is not None and server.poll() is None:
                server.kill()
                server.wait()
            if device.poll() is None:
                device.stdin.write(b'\n')
                device.stdin.flush()
                device.wait(timeout=8)
            device.kill()
    finally:
        for owned in (pfx, key, cert, log, device_log):
            owned.unlink(missing_ok=True)


if __name__ == '__main__':
    main(*sys.argv[1:])
