#!/usr/bin/env python3
"""Independent MQTT 3.1.1 interoperability check with Eclipse Paho 2.x.

Uses the real disposable PostgreSQL CrashCheck broker, not the production codec
or the raw-wire test driver's MQTT implementation. No data are deleted.
"""
import argparse
import os
import queue

from crash_check import counts, require, running


class PahoSession:
    def __init__(self, mqtt, port, client_id, *, clean=False, present=False):
        self.mqtt = mqtt
        self.connected = queue.Queue()
        self.subscribed = queue.Queue()
        self.messages = queue.Queue()
        self.disconnected = queue.Queue()
        self.client = mqtt.Client(callback_api_version=mqtt.CallbackAPIVersion.VERSION2,
                                  client_id=client_id, clean_session=clean,
                                  protocol=mqtt.MQTTv311, manual_ack=True)
        self.client.on_connect = self.on_connect
        self.client.on_subscribe = self.on_subscribe
        self.client.on_message = self.on_message
        self.client.on_disconnect = self.on_disconnect
        self.client.connect('127.0.0.1', port, keepalive=30)
        self.client.loop_start()
        try:
            actual_present, code = self.connected.get(timeout=15)
            require(code == 0 and actual_present == present,
                    f'Paho CONNECT refusal/session mismatch: {code}, {actual_present}')
        except BaseException:
            self.client.disconnect()
            self.client.loop_stop()
            raise

    def on_connect(self, client, userdata, flags, reason_code, properties):
        self.connected.put((flags.session_present, reason_code.value))

    def on_subscribe(self, client, userdata, mid, reason_codes, properties):
        self.subscribed.put((mid, tuple(code.value for code in reason_codes)))

    def on_message(self, client, userdata, message):
        self.messages.put((message.mid, message.topic, message.payload, message.qos, message.retain))

    def on_disconnect(self, client, userdata, flags, reason_code, properties):
        self.disconnected.put(reason_code.value)

    def subscribe(self, topic, qos):
        rc, mid = self.client.subscribe(topic, qos=qos)
        require(rc == self.mqtt.MQTT_ERR_SUCCESS, 'Paho SUBSCRIBE failed')
        require(self.subscribed.get(timeout=15) == (mid, (qos,)), 'unexpected Paho SUBACK')

    def publish(self, topic, payload):
        info = self.client.publish(topic, payload, qos=2, retain=True)
        require(info.rc == self.mqtt.MQTT_ERR_SUCCESS, 'Paho PUBLISH failed')
        info.wait_for_publish(timeout=15)
        require(info.is_published(), 'Paho QoS2 completion timed out')

    def expect(self, topic, payload, qos, retain):
        mid, *actual = self.messages.get(timeout=15)
        require(tuple(actual) == (topic, payload, qos, retain), f'unexpected Paho message {actual!r}')
        if qos:
            require(self.client.ack(mid, qos) == self.mqtt.MQTT_ERR_SUCCESS, 'Paho manual ACK failed')

    def expect_silence(self):
        try:
            extra = self.messages.get(timeout=0.5)
        except queue.Empty:
            return
        raise AssertionError(f'unexpected extra Paho delivery: {extra!r}')

    def __enter__(self):
        return self

    def __exit__(self, exc_type, exc, tb):
        try:
            rc = self.client.disconnect()
            if exc_type is None:
                require(rc == self.mqtt.MQTT_ERR_SUCCESS, 'Paho DISCONNECT failed')
                require(self.disconnected.get(timeout=15) == 0, 'unexpected Paho disconnect reason')
        finally:
            self.client.loop_stop()


def scenario(executable):
    require(os.environ.get('MQTT_CRASHCHECK_ISOLATED') == 'YES',
            'requires a dedicated empty test database')
    try:
        import paho.mqtt.client as mqtt
    except ImportError as exc:
        raise RuntimeError('install optional test dependency paho-mqtt>=2.1,<3') from exc
    require(counts(executable) == (0, 0, 0, 0, 0, 0), 'database must be empty; no data will be deleted')
    topic, payload = 'interop/paho', b'\x00\xffindependent-client'
    with running(executable, extra_env={'MQTT_CRASHCHECK_DURABLE': '1'}) as broker:
        with PahoSession(mqtt, broker.port, 'paho-sub') as subscriber:
            subscriber.subscribe(topic, 2)
        with PahoSession(mqtt, broker.port, 'paho-pub') as publisher:
            publisher.publish(topic, payload)
        with PahoSession(mqtt, broker.port, 'paho-sub', present=True) as subscriber:
            subscriber.expect(topic, payload, 2, False)
            subscriber.expect_silence()
        with PahoSession(mqtt, broker.port, 'paho-retained', clean=True) as reader:
            reader.subscribe(topic, 0)
            reader.expect(topic, payload, 0, True)
            reader.expect_silence()
    require(counts(executable) == (2, 1, 0, 0, 1, 1), 'unexpected durable session/retained/effect counts')
    print('PASS: independent Paho MQTT 3.1.1 QoS2, Session Present, offline and retained delivery', flush=True)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('broker', help='path to imtmqttCrashBroker executable')
    scenario(os.path.abspath(parser.parse_args().broker))
