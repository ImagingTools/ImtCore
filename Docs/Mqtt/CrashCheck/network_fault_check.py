#!/usr/bin/env python3
"""Opt-in real TCP interruption of PostgreSQL, through a TLS-transparent proxy.

Use a new empty isolated test database. Does not stop the database or delete data.
"""
import argparse
import os
import select
import socket
import socketserver
import threading

from crash_check import (closed_without_data, connect, counts, disconnect,
                         expect, packet, publish, require, running, silence,
                         subscribe, field)


def close_socket(sock):
    try:
        sock.shutdown(socket.SHUT_RDWR)
    except OSError:
        pass
    sock.close()


class RelayHandler(socketserver.BaseRequestHandler):
    def handle(self):
        proxy = self.server
        # Serialize admission with cut(). If cut happens while connect() is
        # running, the pair is not registered until its generation is checked.
        with proxy.lock:
            if not proxy.enabled:
                return
            generation = proxy.generation
        try:
            upstream = socket.create_connection(proxy.target, timeout=3)
        except OSError:
            return
        pair = (self.request, upstream)
        with proxy.lock:
            if not proxy.enabled or generation != proxy.generation:
                close_socket(upstream)
                return
            proxy.pairs.add(pair)
        try:
            for sock in pair:
                sock.settimeout(3)
            while True:
                readable, _, _ = select.select(pair, [], [], 0.5)
                for src in readable:
                    data = src.recv(65536)
                    if not data:
                        return
                    dst = pair[1] if src is pair[0] else pair[0]
                    dst.sendall(data)
        except (OSError, ValueError):
            # Connection cut/peer disconnect. Forward no partial replays.
            pass
        finally:
            with proxy.lock:
                proxy.pairs.discard(pair)
            close_socket(upstream)


class TcpFaultProxy(socketserver.ThreadingTCPServer):
    daemon_threads = True
    allow_reuse_address = True

    def __init__(self, target):
        self.target = target
        self.lock = threading.Lock()
        self.pairs = set()
        self.enabled = True
        self.generation = 0
        super().__init__(('127.0.0.1', 0), RelayHandler)
        self.thread = threading.Thread(target=self.serve_forever, daemon=True)
        self.thread.start()

    @property
    def port(self):
        return self.server_address[1]

    def cut(self):
        # Drop existing streams and refuse newly accepted streams until heal().
        with self.lock:
            self.enabled = False
            self.generation += 1
            for pair in tuple(self.pairs):
                for sock in pair:
                    close_socket(sock)

    def heal(self):
        with self.lock:
            self.enabled = True

    def __enter__(self):
        return self

    def __exit__(self, *exc):
        self.cut()
        self.shutdown()
        self.server_close()
        self.thread.join(timeout=5)


def scenario(executable):
    require(os.environ.get('MQTT_CRASHCHECK_ISOLATED') == 'YES',
            'set MQTT_CRASHCHECK_ISOLATED=YES only for a disposable database')
    require(counts(executable) == (0, 0, 0, 0, 0, 0), 'database must be empty; no data will be deleted')
    host = os.environ.get('PGHOSTADDR') or os.environ['MQTT_PG_HOST']
    port = int(os.environ.get('MQTT_PG_PORT', '5432'))
    require(',' not in host, 'one PostgreSQL endpoint is required')
    topic, payload = b'network/input', b'one-effect'
    with TcpFaultProxy((host, port)) as proxy:
        # libpq uses hostaddr for the TCP destination and host for TLS identity.
        # Keep MQTT_PG_HOST unchanged: verify-full must still validate the real
        # database hostname. This is a byte relay, not a TLS terminator.
        env = {'PGHOSTADDR': '127.0.0.1', 'MQTT_PG_PORT': str(proxy.port),
               'MQTT_CRASHCHECK_RESUME_SINK': '1'}
        with running(executable, topic, extra_env=env) as broker:
            with connect(broker.port, b'pub') as pub:
                publish(pub, topic, payload)
                broker.wait_line('SINK_COMMITTED')
                silence(pub)
                with proxy.lock:
                    require(bool(proxy.pairs), 'libpq did not connect through the proxy')
                proxy.cut()
                broker.resume_sink()
                # The actual database transport is gone, not merely a false
                # result from an adapter. No PUBREC is permitted.
                pub.settimeout(45)
                closed_without_data(pub)
            with socket.create_connection(('127.0.0.1', broker.port), timeout=15) as rejected:
                rejected.sendall(packet(0x10, field(b'MQTT') + b'\x04\x02\x00\x00' + field(b'rejected')))
                expect(rejected, 0x20, b'\x00\x03')
        # Inspect the DB over its original direct TLS connection, never via
        # the proxy. The business effect and pending reservation remain.
        require(counts(executable) == (1, 0, 0, 1, 1, 1),
                'transport interruption must preserve the reservation and one application effect')
        proxy.heal()
        with running(executable, extra_env=env) as broker:
            with connect(broker.port, b'pub', present=True) as pub:
                publish(pub, topic, payload, dup=True)
                expect(pub, 0x50, b'\x00\x2a')
                pub.sendall(packet(0x62, b'\x00\x2a'))
                expect(pub, 0x70, b'\x00\x2a')
                disconnect(pub)
            with connect(broker.port, b'reader', clean=True) as reader:
                subscribe(reader, topic, 0)
                expect(reader, 0x31, field(topic) + payload)
                disconnect(reader)
    require(counts(executable) == (1, 1, 0, 0, 1, 1),
            'recovery must complete the original delivery without duplicating effects')
    print('PASS: real PostgreSQL TCP interruption, fail-closed, and idempotent retry', flush=True)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('broker', help='path to imtmqttCrashBroker executable')
    scenario(os.path.abspath(parser.parse_args().broker))
