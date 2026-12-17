#!/usr/bin/env python3
"""Opt-in durable QoS 2 end-to-end load check with real PostgreSQL.

Uses a fresh isolated database and the test-only transactional sink. Reports
completed deliveries and measured latency, not an assumed production capacity.
"""
import argparse
import concurrent.futures
import json
import math
import os
import struct
import threading
import time

from crash_check import connect, counts, disconnect, expect, field, packet, ping, receive, require, running, subscribe


def payload_for(worker, sequence, size):
    prefix = struct.pack('!II', worker, sequence)
    if size < len(prefix):
        raise ValueError('payload too small')
    return prefix + bytes((sequence % 251,)) * (size - len(prefix))


def percentile(samples, quantile):
    if not samples or not 0 < quantile <= 1:
        raise ValueError('non-empty samples and 0 < quantile <= 1 required')
    ordered = sorted(samples)
    return ordered[math.ceil(quantile * len(ordered)) - 1]


def summarize(samples, seconds):
    if not samples or seconds <= 0:
        raise ValueError('completed samples and positive elapsed time required')
    return {'deliveries': len(samples), 'seconds': round(seconds, 3),
            'deliveries_per_second': round(len(samples) / seconds, 3),
            'p50_ms': round(percentile(samples, .50), 3),
            'p95_ms': round(percentile(samples, .95), 3),
            'p99_ms': round(percentile(samples, .99), 3),
            'max_ms': round(max(samples), 3)}


def exercise(port, worker, messages, payload_size, barrier):
    topic = f'load/{worker}'.encode('ascii')
    publisher = f'load-p-{worker}'.encode('ascii')
    subscriber = f'load-s-{worker}'.encode('ascii')
    latencies = []
    with connect(port, subscriber) as sub, connect(port, publisher) as pub:
        subscribe(sub, topic, 2)
        barrier.wait(timeout=60)
        for sequence in range(1, messages + 1):
            ident = struct.pack('!H', sequence)
            payload = payload_for(worker, sequence, payload_size)
            start = time.monotonic_ns()
            pub.sendall(packet(0x34, field(topic) + ident + payload))
            expect(pub, 0x50, ident)
            pub.sendall(packet(0x62, ident))
            expect(pub, 0x70, ident)
            header, body = receive(sub)
            offset = len(field(topic))
            outgoing_id = body[offset:offset + 2]
            require(header == 0x34 and body.startswith(field(topic)) and
                    len(outgoing_id) == 2 and outgoing_id != b'\x00\x00' and
                    body[offset + 2:] == payload,
                    f'worker {worker}: out-of-order, duplicate or invalid delivery {sequence}')
            sub.sendall(packet(0x50, outgoing_id))
            expect(sub, 0x62, outgoing_id)
            sub.sendall(packet(0x70, outgoing_id))
            # Round trip ensures subscriber PUBCOMP was handled before timing.
            ping(sub)
            latencies.append((time.monotonic_ns() - start) / 1e6)
        disconnect(sub)
        disconnect(pub)
    return latencies


def scenario(executable, workers, messages, payload_size, max_p99_ms=None, min_rate=None):
    require(os.environ.get('MQTT_CRASHCHECK_ISOLATED') == 'YES',
            'set MQTT_CRASHCHECK_ISOLATED=YES only for a disposable database')
    require(1 <= workers <= 32 and 1 <= messages <= 65535 and 8 <= payload_size <= 8192,
            'workers 1..32, messages 1..65535, payload 8..8192 bytes')
    require(counts(executable) == (0, 0, 0, 0, 0, 0), 'database must be empty; no data will be deleted')
    started = []
    barrier = threading.Barrier(workers, action=lambda: started.append(time.monotonic()))
    with running(executable) as broker:
        with concurrent.futures.ThreadPoolExecutor(max_workers=workers) as pool:
            futures = [pool.submit(exercise, broker.port, i, messages, payload_size, barrier) for i in range(workers)]
            samples = []
            try:
                for f in concurrent.futures.as_completed(futures):
                    samples.extend(f.result())
            except BaseException:
                barrier.abort()
                broker.kill()
                raise
        elapsed = time.monotonic() - started[0]
    expected = workers * messages
    require(len(samples) == expected, 'not all deliveries completed')
    require(counts(executable) == (workers * 2, 0, 0, 0, expected, expected),
            'lost/duplicate effects, unresolved reservations or unexpected database state')
    report = summarize(samples, elapsed)
    report.update(workers=workers, messages_per_worker=messages, payload_bytes=payload_size)
    print(json.dumps(report, indent=2), flush=True)
    if max_p99_ms is not None:
        require(percentile(samples, .99) <= max_p99_ms, 'p99 latency gate failed')
    if min_rate is not None:
        require(len(samples) / elapsed >= min_rate, 'throughput gate failed')
    return report


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('broker', help='path to imtmqttCrashBroker executable')
    parser.add_argument('--workers', type=int, default=4)
    parser.add_argument('--messages', type=int, default=100, help='messages per worker')
    parser.add_argument('--payload-size', type=int, default=256)
    parser.add_argument('--max-p99-ms', type=float, help='optional measured latency gate')
    parser.add_argument('--min-rate', type=float, help='optional measured throughput gate, deliveries/s')
    args = parser.parse_args()
    scenario(os.path.abspath(args.broker), args.workers, args.messages, args.payload_size,
             args.max_p99_ms, args.min_rate)
