#!/usr/bin/env python3
"""Independent MQTT wire client and real subprocess-kill recovery test.
Only runs against an explicitly authorized disposable empty database.
"""
import argparse
import os
import queue
import socket
import struct
import subprocess
import threading
import time
from contextlib import contextmanager


def require(condition, message):
    if not condition:
        raise AssertionError(message)


def field(data):
    return struct.pack('!H', len(data)) + data


def packet(header, body=b''):
    n = len(body)
    if n > 268435455:
        raise ValueError('remaining length exceeds MQTT limit')
    encoded = bytearray([header])
    while True:
        digit, n = n % 128, n // 128
        encoded.append(digit | (0x80 if n else 0))
        if not n:
            return bytes(encoded) + body


def exact(sock, length):
    data = bytearray()
    while len(data) < length:
        chunk = sock.recv(length - len(data))
        if not chunk:
            raise EOFError('broker closed the connection')
        data.extend(chunk)
    return bytes(data)


def receive(sock):
    header = exact(sock, 1)[0]
    remaining, factor = 0, 1
    for _ in range(4):
        digit = exact(sock, 1)[0]
        remaining += (digit & 0x7f) * factor
        if not digit & 0x80:
            if remaining > 1024 * 1024:
                raise ValueError('unexpectedly large test packet')
            return header, exact(sock, remaining)
        factor *= 128
    raise ValueError('invalid remaining length')


def expect(sock, header, body=b''):
    actual = receive(sock)
    require(actual == (header, body), f'expected {(header, body)!r}, got {actual!r}')


def connect(port, client_id, *, clean=False, present=False, will=None, wait_connack=True):
    sock = socket.create_connection(('127.0.0.1', port), timeout=15)
    try:
        flags = 2 if clean else 0
        payload = field(client_id)
        if will is not None:
            topic, data = will
            flags |= 4 | 8 | 32  # Will QoS 1, retained
            payload += field(topic) + field(data)
        sock.sendall(packet(0x10, field(b'MQTT') + bytes((4, flags)) + b'\x00\x00' + payload))
        if wait_connack:
            expect(sock, 0x20, bytes((int(present), 0)))
        return sock
    except BaseException:
        sock.close()
        raise


def subscribe(sock, topic, qos):
    sock.sendall(packet(0x82, b'\x00\x01' + field(topic) + bytes((qos,))))
    expect(sock, 0x90, b'\x00\x01' + bytes((qos,)))


def publish(sock, topic, data, *, dup=False, packet_id=b'\x00\x2a'):
    sock.sendall(packet(0x3d if dup else 0x35, field(topic) + packet_id + data))


def silence(sock):
    previous = sock.gettimeout()
    sock.settimeout(0.2)
    try:
        data = sock.recv(1)
    except socket.timeout:
        return
    finally:
        sock.settimeout(previous)
    raise AssertionError(f'expected no response before commit barrier release, got {data!r}')


def ping(sock):
    sock.sendall(packet(0xc0))
    expect(sock, 0xd0)


def closed_without_data(sock):
    try:
        data = sock.recv(1)
    except ConnectionError:  # Windows may report an abort instead of a reset
        return
    require(data == b'', f'expected close without acknowledgement, got {data!r}')


def disconnect(sock):
    sock.sendall(packet(0xe0))
    require(sock.recv(1) == b'', 'DISCONNECT did not close the socket')


class BrokerProcess:
    def __init__(self, executable, pause_topic=None, pause_publication=None, pause_connect=None, fail_publication=None, expiry=None, extra_env=None):
        env = os.environ.copy()
        for name, value in (('MQTT_CRASHCHECK_PAUSE_TOPIC', pause_topic),
                            ('MQTT_CRASHCHECK_PAUSE_PUBLICATION_TOPIC', pause_publication),
                            ('MQTT_CRASHCHECK_PAUSE_CONNECT_ID', pause_connect),
                            ('MQTT_CRASHCHECK_FAIL_AFTER_PUBLICATION', fail_publication)):
            env.pop(name, None)
            if value is not None:
                env[name] = value.decode('ascii')
        env.pop('MQTT_CRASHCHECK_EXPIRY', None)
        if expiry is not None:
            env['MQTT_CRASHCHECK_EXPIRY'] = str(expiry)
        env.pop('MQTT_CRASHCHECK_RESUME_SINK', None)
        env.pop('MQTT_CRASHCHECK_DURABLE', None)
        if extra_env:
            env.update(extra_env)
        command = [executable] if isinstance(executable, (str, os.PathLike)) else list(executable)
        self.proc = subprocess.Popen(command, env=env, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                                     stderr=None, text=True, bufsize=1)
        self.lines = queue.Queue()
        def drain():
            try:
                for line in self.proc.stdout:
                    self.lines.put(line.strip())
            finally:
                self.lines.put(None)
        self.reader = threading.Thread(target=drain, daemon=True)
        self.reader.start()
        try:
            self.port = int(self.wait_line('READY ').split()[1])
        except BaseException:
            self.kill()
            raise

    def wait_line(self, prefix):
        deadline = time.monotonic() + 40
        while time.monotonic() < deadline:
            try:
                line = self.lines.get(timeout=max(0.01, deadline - time.monotonic()))
            except queue.Empty:
                break
            if line is None:
                raise RuntimeError(f'broker exited before {prefix!r} (code {self.proc.poll()})')
            if line.startswith(prefix):
                return line
        raise TimeoutError(f'broker did not emit {prefix!r}')

    def resume_sink(self):
        self.proc.stdin.write('\n')
        self.proc.stdin.flush()

    def kill(self):
        if self.proc.poll() is None:
            self.proc.kill()  # SIGKILL / TerminateProcess, no broker Stop()
        self.proc.wait(timeout=15)
        self.reader.join(timeout=5)
        if not self.proc.stdout.closed:
            self.proc.stdout.close()
        if not self.proc.stdin.closed:
            self.proc.stdin.close()


@contextmanager
def running(executable, pause_topic=None, **options):
    broker = BrokerProcess(executable, pause_topic, **options)
    try:
        yield broker
    finally:
        broker.kill()


def counts(executable):
    result = subprocess.run([executable, '--counts'], check=True, text=True,
                            stdout=subprocess.PIPE, timeout=30)
    values = tuple(map(int, result.stdout.strip().split()))
    require(len(values) == 6, 'invalid database count output')
    return values


def scenario(executable):
    require(os.environ.get('MQTT_CRASHCHECK_ISOLATED') == 'YES',
            'set MQTT_CRASHCHECK_ISOLATED=YES only for a disposable database')
    require(counts(executable) == (0, 0, 0, 0, 0, 0), 'database must be empty; no data will be deleted')
    topic, payload = b'crash/input', b'one-effect'
    with running(executable, topic) as broker:
        with connect(broker.port, b'sub') as sub:
            subscribe(sub, topic, 2)
            disconnect(sub)
        with connect(broker.port, b'pub') as pub:
            publish(pub, topic, payload)
            broker.wait_line('SINK_COMMITTED')
            silence(pub)
            broker.kill()
    require(counts(executable) == (2, 0, 0, 1, 1, 1), 'before PUBREC: reservation and application commit must survive, no fan-out yet')
    print('PASS: killed after application commit, before broker checkpoint', flush=True)

    with running(executable, pause_publication=topic) as broker:
        with connect(broker.port, b'pub', present=True) as pub:
            publish(pub, topic, payload, dup=True)
            broker.wait_line('PUBLICATION_COMMITTED')
            silence(pub)
            broker.kill()
    require(counts(executable) == (2, 1, 0, 0, 1, 1), 'broker commit must include durable fan-out; application effect must be unique')
    print('PASS: replay after application commit and kill after broker commit before PUBREC', flush=True)

    with running(executable) as broker:
        with connect(broker.port, b'pub', present=True) as pub:
            publish(pub, topic, payload, dup=True)
            expect(pub, 0x50, b'\x00\x2a')
            broker.kill()
    require(counts(executable) == (2, 1, 0, 0, 1, 1), 'PUBREC must not introduce extra deliveries')
    print('PASS: replay after broker commit and kill after PUBREC', flush=True)

    with running(executable) as broker:
        with connect(broker.port, b'pub', present=True) as pub:
            publish(pub, topic, payload, dup=True)
            expect(pub, 0x50, b'\x00\x2a')
            pub.sendall(packet(0x62, b'\x00\x2a'))
            expect(pub, 0x70, b'\x00\x2a')
            disconnect(pub)
        with connect(broker.port, b'sub', present=True) as sub:
            header, body = receive(sub)
            require(header == 0x34 and body.startswith(field(topic)) and body.endswith(payload), 'missing/invalid offline QoS2 delivery')
            offset = len(field(topic))
            packet_id = body[offset:offset+2]
            require(len(packet_id) == 2 and packet_id != b'\x00\x00' and body[offset+2:] == payload, 'incorrect packet identifier/payload')
            sub.sendall(packet(0x50, packet_id))
            expect(sub, 0x62, packet_id)
            broker.kill()
    require(counts(executable)[4:] == (1, 1), 'duplicate inbound publication must not duplicate the application effect')
    print('PASS: killed during outgoing QoS2 release', flush=True)

    with running(executable) as broker:
        with connect(broker.port, b'sub', present=True) as sub:
            expect(sub, 0x62, packet_id)
            sub.sendall(packet(0x70, packet_id))
            ping(sub)  # fails if a duplicate queued delivery is ahead of PINGRESP
            disconnect(sub)
        with connect(broker.port, b'retained', clean=True) as retained:
            subscribe(retained, topic, 0)
            expect(retained, 0x31, field(topic) + payload)
            disconnect(retained)
        with connect(broker.port, b'will', clean=True, will=(b'crash/will', b'gone')):
            broker.kill()
    require(counts(executable)[2] == 1, 'clean-session Will journal must survive process death')
    print('PASS: retained state survives and clean-session Will is journaled', flush=True)

    with running(executable) as broker:
        with connect(broker.port, b'will-reader', clean=True) as reader:
            subscribe(reader, b'crash/will', 0)
            expect(reader, 0x31, field(b'crash/will') + b'gone')
            disconnect(reader)
    require(counts(executable) == (2, 2, 0, 0, 2, 2), 'recovered Will must have exactly one effect and its journal must be deleted')
    with running(executable):
        pass
    require(counts(executable) == (2, 2, 0, 0, 2, 2), 'second restart must not replay completed Will')
    with running(executable, pause_connect=b'lost-connack') as broker:
        with connect(broker.port, b'lost-connack', wait_connack=False) as client:
            broker.wait_line('CONNECT_COMMITTED')
            silence(client)
            broker.kill()
    require(counts(executable) == (3, 2, 0, 0, 2, 2), 'session must exist even when CONNACK was lost')
    with running(executable) as broker:
        with connect(broker.port, b'lost-connack', present=True) as client:
            ping(client)
            disconnect(client)
    print('PASS: session present after lost CONNACK', flush=True)
    # Real commit, deliberately false result at the store boundary. The
    # broker must fail closed instead of issuing PUBREC or replaying writes.
    ambiguous = b'crash/ambiguous'
    with running(executable, fail_publication=ambiguous) as broker:
        with connect(broker.port, b'pub', present=True) as pub:
            publish(pub, ambiguous, b'committed', packet_id=b'\x00\x2b')
            closed_without_data(pub)
        with socket.create_connection(('127.0.0.1', broker.port), timeout=15) as rejected:
            rejected.sendall(packet(0x10, field(b'MQTT') + b'\x04\x02\x00\x00' + field(b'rejected')))
            expect(rejected, 0x20, b'\x00\x03')
    require(counts(executable) == (3, 3, 0, 0, 3, 3), 'ambiguous committed effect must survive exactly once')
    with running(executable) as broker:
        with connect(broker.port, b'pub', present=True) as pub:
            publish(pub, ambiguous, b'committed', dup=True, packet_id=b'\x00\x2b')
            expect(pub, 0x50, b'\x00\x2b')
            pub.sendall(packet(0x62, b'\x00\x2b'))
            expect(pub, 0x70, b'\x00\x2b')
            disconnect(pub)
        with connect(broker.port, b'expired-online'):
            broker.kill()
    require(counts(executable) == (4, 3, 0, 0, 3, 3), 'unexpected duplicate after ambiguous commit')
    print('PASS: simulated ambiguous store result fails closed and recovers', flush=True)

    time.sleep(1.5)
    with running(executable, expiry=1) as broker:
        require(counts(executable) == (0, 3, 0, 0, 3, 3), 'old online and offline sessions must expire across process death')
        with connect(broker.port, b'expired-online', present=False) as client:
            disconnect(client)
    print('PASS: session expiry across process death', flush=True)
    print('PASS: crash recovery scenarios complete; disposable DB contains test evidence', flush=True)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('broker', help='path to imtmqttCrashBroker executable')
    scenario(os.path.abspath(parser.parse_args().broker))
