import socket
import socketserver
import threading
import unittest
from network_fault_check import TcpFaultProxy
from crash_check import exact


class Echo(socketserver.BaseRequestHandler):
    def handle(self):
        try:
            while True:
                data = self.request.recv(65536)
                if not data:
                    return
                self.request.sendall(data)
        except OSError:
            pass


class EchoServer(socketserver.ThreadingTCPServer):
    daemon_threads = True


class ProxyTests(unittest.TestCase):
    def test_cut_existing_streams_reject_new_and_heal(self):
        with EchoServer(('127.0.0.1', 0), Echo) as target:
            thread = threading.Thread(target=target.serve_forever, daemon=True)
            thread.start()
            try:
                with TcpFaultProxy(target.server_address) as proxy:
                    with socket.create_connection(('127.0.0.1', proxy.port), timeout=3) as first:
                        first.sendall(b'\x00\x01\xffpayload')
                        self.assertEqual(exact(first, 10), b'\x00\x01\xffpayload')
                        proxy.cut()
                        try:
                            self.assertEqual(first.recv(1), b'')
                        except ConnectionError:  # Windows reports a cut stream as reset or aborted
                            pass
                    with socket.create_connection(('127.0.0.1', proxy.port), timeout=3) as blocked:
                        try:
                            blocked.sendall(b'blocked')
                            self.assertEqual(blocked.recv(1), b'')
                        except ConnectionError:
                            pass
                    proxy.heal()
                    with socket.create_connection(('127.0.0.1', proxy.port), timeout=3) as recovered:
                        recovered.sendall(b'new-stream')
                        self.assertEqual(exact(recovered, 10), b'new-stream')
            finally:
                target.shutdown()
                thread.join(timeout=5)


if __name__ == '__main__':
    unittest.main()
