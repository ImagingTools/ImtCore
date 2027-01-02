import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch, call, Mock

from pg_restart_check import LocalPostgres, MARKER, MARKER_TEXT, validate_target


class PostgresRestartDriverTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.data = Path(self.temp.name).resolve()
        (self.data / 'PG_VERSION').write_text('16\n')
        (self.data / MARKER).write_text(MARKER_TEXT + '\n')
        (self.data / 'postmaster.pid').write_text(f'123\n{self.data}\n0\n55432\n')
        self.env = {'MQTT_CRASHCHECK_ISOLATED': 'YES', 'MQTT_PG_RESTART_TEST': 'YES',
                    'MQTT_PG_PORT': '55432', 'MQTT_PG_DATABASE': 'test', 'MQTT_PG_HOST': '127.0.0.1'}
        self.identity = {'data_directory': str(self.data), 'address': '127.0.0.1',
                         'port': 55432, 'database': 'test', 'system_identifier': '123456789'}

    def test_validate_dedicated_cluster(self):
        self.assertEqual(validate_target(self.data, self.identity, self.env, '123456789'), self.data)

    def test_reject_unsafe_targets(self):
        for change in ({'address': '192.0.2.1'}, {'port': 5432}, {'database': 'production'}, {'system_identifier': '987654321'},
                       {'data_directory': str(self.data.parent)}):
            with self.subTest(change=change), self.assertRaises((AssertionError, ValueError)):
                validate_target(self.data, dict(self.identity, **change), self.env, '123456789')
        for change in ({'MQTT_PG_RESTART_TEST': 'NO'}, {'MQTT_CRASHCHECK_ISOLATED': 'NO'},
                       {'MQTT_PG_HOST': '192.0.2.1'}):
            with self.subTest(change=change), self.assertRaises((AssertionError, ValueError)):
                validate_target(self.data, self.identity, dict(self.env, **change), '123456789')
        (self.data / MARKER).unlink()
        with self.assertRaises(AssertionError):
            validate_target(self.data, self.identity, self.env, '123456789')

    def test_restart_after_failed_stop_attempt(self):
        server = LocalPostgres('pg_ctl', self.data)
        with patch.object(server, 'command', side_effect=[RuntimeError('stop timed out'),
                Mock(returncode=3), Mock(returncode=0), Mock(returncode=0)]) as command:
            with self.assertRaises(RuntimeError):
                server.stop_immediate()
            self.assertTrue(server.stopped)
            server.restore()
            self.assertFalse(server.stopped)
            self.assertEqual(command.call_args_list, [
                call('stop', '-m', 'immediate', '-w', '-t', '45'),
                call('status', check=False),
                call('start', '-w', '-t', '45', '-l', str(self.data / 'mqtt-crashcheck-restart.log')),
                call('status', check=False)])

    def test_restore_does_not_start_unknown_cluster(self):
        server = LocalPostgres('pg_ctl', self.data)
        server.stopped = True
        with patch.object(server, 'command', return_value=Mock(returncode=4)) as command:
            with self.assertRaises(AssertionError):
                server.restore()
            command.assert_called_once_with('status', check=False)


if __name__ == '__main__':
    unittest.main()
