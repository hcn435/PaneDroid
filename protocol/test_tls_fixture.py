"""Run the Android Kotlin transport against a bounded loopback TLS fixture."""

from concurrent.futures import ThreadPoolExecutor
import hashlib
from pathlib import Path
import socket
import ssl
import subprocess
import sys
from uuid import uuid4


ROOT = Path(__file__).resolve().parents[1]
FIXTURES = ROOT / 'protocol' / 'wire-fixtures.tsv'


def read_frames():
    rows = (line.split('\t') for line in FIXTURES.read_text(encoding='ascii').splitlines()
            if line and not line.startswith('#'))
    return {name: bytes.fromhex(encoded) for name, kind, encoded in rows if kind == 'valid'}


def exact(stream, count):
    data = stream.read(count)
    if data is None or len(data) != count:
        raise EOFError('Unexpected end of client stream')
    return data


def serve(listener, context, frames):
    with listener.accept()[0] as raw:
        raw.settimeout(5)
        try:
            with context.wrap_socket(raw, server_side=True):
                raise AssertionError('Client did not reject wrong pin')
        except ssl.SSLError:
            pass
    with listener.accept()[0] as raw:
        raw.settimeout(5)
        with context.wrap_socket(raw, server_side=True) as tls, tls.makefile('rb') as input_stream:
            assert exact(input_stream, len(frames['hello'])) == frames['hello']
            ack = frames['hello_ack']
            tls.sendall(ack[:9])
            tls.sendall(ack[9:])
            ready = bytearray(frames['format_ready'])
            ready[16] = 1
            assert exact(input_stream, len(ready)) == ready
            tls.sendall(frames['video_idr'])


def main(java, classpath, openssl):
    frames = read_frames()
    scratch = ROOT / 'build' / 'wire-kotlin'
    run_id = uuid4().hex
    cert = scratch / f'{run_id}-fixture-cert.pem'
    key = scratch / f'{run_id}-fixture-key.pem'
    try:
        generated = subprocess.run([openssl, 'req', '-x509', '-newkey', 'rsa:2048', '-nodes', '-sha256', '-days', '1',
                                    '-subj', '/CN=ExtDisplay Loopback Fixture', '-keyout', str(key), '-out', str(cert)],
                                   capture_output=True, text=True, errors='replace', timeout=15)
        if generated.returncode != 0:
            raise RuntimeError(generated.stderr)
        pin = hashlib.sha256(ssl.PEM_cert_to_DER_cert(cert.read_text(encoding='ascii'))).hexdigest()
        context = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
        context.minimum_version = ssl.TLSVersion.TLSv1_2
        context.maximum_version = ssl.TLSVersion.TLSv1_2
        context.load_cert_chain(cert, key)
        with socket.socket(socket.AF_INET, socket.SOCK_STREAM) as listener, ThreadPoolExecutor(1) as pool:
            listener.settimeout(8)
            listener.bind(('127.0.0.1', 0))
            listener.listen(2)
            result = pool.submit(serve, listener, context, frames)
            subprocess.run([java, '-cp', classpath, 'local.extdisplay.protocol.TlsFixtureTestKt',
                            str(listener.getsockname()[1]), pin, str(FIXTURES)], check=True, timeout=16)
            result.result(timeout=10)
    finally:
        key.unlink(missing_ok=True)
        cert.unlink(missing_ok=True)


if __name__ == '__main__':
    main(*sys.argv[1:])
