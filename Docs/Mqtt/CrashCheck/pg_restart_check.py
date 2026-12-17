#!/usr/bin/env python3
"""Opt-in PostgreSQL immediate-stop/restart recovery check.

Only for a locally running, dedicated disposable PostgreSQL cluster. Stops the
actual postmaster, not just a TCP proxy. No data are deleted by this script.
"""
import argparse
import ipaddress
import json
import os
import re
from pathlib import Path
import socket
import subprocess
import tempfile

from crash_check import (closed_without_data, connect, counts, disconnect,
                         expect, field, packet, publish, require, running,
                         silence, subscribe)

MARKER = '.mqtt-crashcheck-disposable'
MARKER_TEXT = 'MQTT_CRASHCHECK_DISPOSABLE=YES'


def identity(executable):
    result = subprocess.run([executable, '--identity'], check=True, text=True,
                            stdout=subprocess.PIPE, timeout=30)
    data = json.loads(result.stdout)
    require(isinstance(data, dict), 'invalid database identity response')
    return data


def local_system_identifier(pg_controldata, pgdata):
    env = dict(os.environ, LC_ALL='C')
    result = subprocess.run([pg_controldata, '-D', str(pgdata)], env=env,
                            text=True, stdout=subprocess.PIPE, check=True, timeout=30)
    match = re.search(r'^Database system identifier:\s*(\d+)\s*$', result.stdout, re.M)
    require(match is not None, 'could not read local PostgreSQL system identifier')
    return match.group(1)


def validate_target(pgdata, server, env, local_identifier):
    """Fail before any pg_ctl mutation unless SQL proves this exact local cluster."""
    require(env.get('MQTT_CRASHCHECK_ISOLATED') == 'YES' and
            env.get('MQTT_PG_RESTART_TEST') == 'YES',
            'requires both isolated-database and local-cluster opt-ins')
    data = Path(pgdata).resolve(strict=True)
    require(data.is_dir() and (data / 'PG_VERSION').is_file(),
            'pgdata must be an existing PostgreSQL data directory')
    marker = data / MARKER
    require(marker.is_file() and not marker.is_symlink() and
            marker.read_text(encoding='ascii').strip() == MARKER_TEXT,
            'missing or incorrect disposable-cluster marker')
    require(ipaddress.ip_address(server['address']).is_loopback,
            'refusing non-loopback PostgreSQL endpoint')
    require(Path(server['data_directory']).resolve(strict=True) == data,
            'SQL server data_directory does not match local pgdata')
    require(str(server['system_identifier']) == str(local_identifier) and str(local_identifier).isdigit(),
            'SQL server system identifier differs from local pg_controldata')
    port = int(env['MQTT_PG_PORT'])
    require(int(server['port']) == port and server['database'] == env['MQTT_PG_DATABASE'],
            'SQL database/port does not match test configuration')
    pid_lines = (data / 'postmaster.pid').read_text(encoding='utf-8').splitlines()
    require(len(pid_lines) >= 4 and int(pid_lines[0]) > 1 and
            Path(pid_lines[1]).resolve(strict=True) == data and int(pid_lines[3]) == port,
            'running local postmaster identity does not match SQL endpoint')
    # Multi-host and unix-socket configurations are deliberately not accepted.
    host = env.get('PGHOSTADDR') or env.get('MQTT_PG_HOST', '')
    require(bool(host) and ',' not in host and not host.startswith('/'),
            'requires one local TCP PostgreSQL endpoint')
    addresses = {entry[4][0] for entry in socket.getaddrinfo(host, port, type=socket.SOCK_STREAM)}
    require(bool(addresses) and all(ipaddress.ip_address(addr).is_loopback for addr in addresses),
            'configured PostgreSQL hostname must resolve exclusively to loopback')
    return data


class LocalPostgres:
    def __init__(self, pg_ctl, data):
        self.pg_ctl = pg_ctl
        self.data = Path(data)
        self.stopped = False

    def command(self, *args, check=True):
        return subprocess.run([self.pg_ctl, '-D', str(self.data), *args],
                              check=check, timeout=150)

    def stop_immediate(self):
        # Mark intent first. Even a failed or timed-out pg_ctl can have stopped
        # the process, so the finally block must check the actual state.
        self.stopped = True
        self.command('stop', '-m', 'immediate', '-w', '-t', '45')
        require(self.command('status', check=False).returncode == 3,
                'pg_ctl did not confirm PostgreSQL stopped')

    def restore(self):
        if not self.stopped:
            return
        status = self.command('status', check=False).returncode
        if status == 3:
            # The log stays outside pgdata: crash recovery fsyncs every file in
            # pgdata, and on Windows the postmaster's own open log file there
            # is a sharing violation that stalls startup for 30 seconds.
            log = Path(tempfile.gettempdir()) / 'mqtt-crashcheck-restart.log'
            self.command('start', '-w', '-t', '120', '-l', str(log))
        else:
            require(status == 0, 'unknown pg_ctl status; investigate cluster manually')
        require(self.command('status', check=False).returncode == 0,
                'PostgreSQL restart was not confirmed')
        self.stopped = False


def scenario(executable, pg_ctl, pg_controldata, pgdata):
    require(os.environ.get('MQTT_CRASHCHECK_ISOLATED') == 'YES' and
            os.environ.get('MQTT_PG_RESTART_TEST') == 'YES',
            'refusing to contact or stop database without both opt-ins')
    data = validate_target(pgdata, identity(executable), os.environ, local_system_identifier(pg_controldata, pgdata))
    server = LocalPostgres(pg_ctl, data)
    require(server.command('status', check=False).returncode == 0,
            'local PostgreSQL must already be running')
    require(counts(executable) == (0, 0, 0, 0, 0, 0),
            'database must be empty; this test does not delete data')
    topic, payload = b'pg-restart/input', b'one-effect'
    env = {'MQTT_CRASHCHECK_RESUME_SINK': '1', 'MQTT_CRASHCHECK_DURABLE': '1'}
    try:
        with running(executable, topic, extra_env=env) as broker:
            with connect(broker.port, b'pub') as pub:
                publish(pub, topic, payload)
                broker.wait_line('SINK_COMMITTED')
                silence(pub)
                # Actual local postmaster immediate stop, after committed
                # business data but before the broker checkpoint/PUBREC.
                server.stop_immediate()
                broker.resume_sink()
                pub.settimeout(45)
                closed_without_data(pub)
            with socket.create_connection(('127.0.0.1', broker.port), timeout=15) as rejected:
                rejected.sendall(packet(0x10, field(b'MQTT') + b'\x04\x02\x00\x00' + field(b'rejected')))
                expect(rejected, 0x20, b'\x00\x03')
    finally:
        server.restore()
    # Validate that the re-started SQL endpoint is still the same local cluster.
    validate_target(data, identity(executable), os.environ, local_system_identifier(pg_controldata, data))
    require(counts(executable) == (1, 0, 0, 1, 1, 1),
            'application effect/reservation must survive immediate DB stop')
    with running(executable, extra_env={'MQTT_CRASHCHECK_DURABLE': '1'}) as broker:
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
            'recovery must complete the original event, not duplicate effects')
    print('PASS: actual local PostgreSQL immediate stop/restart, fail-closed and idempotent retry', flush=True)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('broker', help='path to imtmqttCrashBroker executable')
    parser.add_argument('--pg-ctl', required=True, help='pg_ctl for the dedicated local cluster')
    parser.add_argument('--pg-controldata', required=True, help='pg_controldata for the dedicated local cluster')
    parser.add_argument('--pgdata', required=True, help='dedicated local disposable cluster data directory')
    args = parser.parse_args()
    scenario(os.path.abspath(args.broker), args.pg_ctl, args.pg_controldata, args.pgdata)
