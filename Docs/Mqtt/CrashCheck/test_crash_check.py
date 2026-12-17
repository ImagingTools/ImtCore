import socket
import sys
import unittest
from crash_check import BrokerProcess, packet, field, receive, expect, exact


class WireTests(unittest.TestCase):
    def test_known_wire(self):
        self.assertEqual(packet(0xc0), bytes.fromhex('c000'))
        self.assertEqual(packet(0x10, field(b'MQTT') + bytes.fromhex('04020000') + field(b'a')),
                         bytes.fromhex('100d00044d51545404020000000161'))
        self.assertEqual(packet(0x35, field(b'a') + b'\x00\x2a' + b'x'), bytes.fromhex('3506000161002a78'))

    def test_remaining_lengths(self):
        for size in (0, 1, 127, 128, 16383, 16384, 32000):
            with self.subTest(size=size):
                # socketpair buffer is finite; keep each payload small enough for a single send.
                a, b = socket.socketpair()
                with a, b:
                    a.settimeout(2)
                    b.settimeout(2)
                    data = bytes([0xab]) * size
                    a.sendall(packet(0x30, data))
                    self.assertEqual(receive(b), (0x30, data))

    def test_malformed_length(self):
        a, b = socket.socketpair()
        with a, b:
            a.sendall(bytes.fromhex('3080808080'))
            with self.assertRaises(ValueError):
                receive(b)

    def test_eof_and_unexpected_packet(self):
        a, b = socket.socketpair()
        with a, b:
            a.sendall(packet(0xd0))
            with self.assertRaises(AssertionError):
                expect(b, 0x20, b'\x00\x00')
            a.shutdown(socket.SHUT_WR)
            with self.assertRaises(EOFError):
                exact(b, 1)

    def test_subprocess_kill(self):
        child = BrokerProcess([sys.executable, '-u', '-c',
                               'import time; print("READY 12345"); print("SINK_COMMITTED"); time.sleep(60)'])
        try:
            self.assertEqual(child.port, 12345)
            self.assertEqual(child.wait_line('SINK_COMMITTED'), 'SINK_COMMITTED')
            child.kill()
            self.assertIsNotNone(child.proc.poll())
            self.assertNotEqual(child.proc.returncode, 0)
        finally:
            child.kill()


if __name__ == '__main__':
    unittest.main()
