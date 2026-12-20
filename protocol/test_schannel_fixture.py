"""Run the native Schannel server with the production Kotlin TLS client on loopback."""

import hashlib
from pathlib import Path
import ssl
import subprocess
import sys
from uuid import uuid4


ROOT = Path(__file__).resolve().parents[1]
FIXTURES = ROOT / 'protocol' / 'wire-fixtures.tsv'


def run(argv):
    subprocess.run(argv, check=True, timeout=15)


def main(java, classpath, openssl):
    scratch = ROOT / 'build' / 'wire-cpp'
    run_id = uuid4().hex
    cert = scratch / f'{run_id}-server.pem'
    key = scratch / f'{run_id}-secret.pem'
    pfx = scratch / f'{run_id}-server.pfx'
    stdout_path = scratch / f'{run_id}-output.log'
    try:
        run([openssl, 'req', '-x509', '-newkey', 'rsa:2048', '-noenc', '-sha256', '-days', '1',
             '-subj', '/CN=ExtDisplay Schannel Fixture', '-addext', 'extendedKeyUsage=serverAuth',
             '-keyout', str(key), '-out', str(cert)])
        run([openssl, 'pkcs12', '-export', '-inkey', str(key), '-in', str(cert), '-out', str(pfx),
             '-passout', 'pass:extdisplay-fixture', '-keypbe', 'PBE-SHA1-3DES', '-certpbe', 'PBE-SHA1-3DES', '-macalg', 'sha1'])
        pin = hashlib.sha256(ssl.PEM_cert_to_DER_cert(cert.read_text(encoding='ascii'))).hexdigest()
        with stdout_path.open('wb') as output, subprocess.Popen(
                [str(scratch / 'schannel_fixture.exe'), str(pfx), str(FIXTURES)],
                stdout=output, stderr=subprocess.STDOUT) as server:
            try:
                from time import monotonic, sleep
                deadline = monotonic() + 8
                while monotonic() < deadline and server.poll() is None:
                    text = stdout_path.read_text(encoding='ascii', errors='replace')
                    line = next((row for row in text.splitlines() if row.startswith('PORT ')), None)
                    if line is not None:
                        break
                    sleep(0.05)
                else:
                    raise RuntimeError('Native TLS listener did not start')
                run([java, '-cp', classpath, 'local.extdisplay.protocol.TlsFixtureTestKt',
                     line.split()[1], pin, str(FIXTURES)])
                if server.wait(timeout=8) != 0:
                    raise RuntimeError('Native TLS listener returned a failure')
            finally:
                if server.poll() is None:
                    server.kill()
                    server.wait()
                print(stdout_path.read_text(encoding='ascii', errors='replace'), end='')
    finally:
        for owned_file in (pfx, key, cert, stdout_path):
            owned_file.unlink(missing_ok=True)


if __name__ == '__main__':
    main(*sys.argv[1:])
