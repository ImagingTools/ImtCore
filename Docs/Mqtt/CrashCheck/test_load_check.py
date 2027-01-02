import unittest
from load_check import payload_for, percentile, summarize


class LoadDriverTests(unittest.TestCase):
    def test_payload_identity(self):
        self.assertEqual(len(payload_for(1, 2, 256)), 256)
        self.assertNotEqual(payload_for(1, 2, 256), payload_for(2, 2, 256))
        self.assertNotEqual(payload_for(1, 2, 256), payload_for(1, 3, 256))
        with self.assertRaises(ValueError):
            payload_for(1, 2, 7)

    def test_percentile_and_report(self):
        samples = list(reversed(range(1, 101)))
        self.assertEqual(percentile(samples, .99), 99)
        self.assertEqual(percentile(samples, .50), 50)
        report = summarize(samples, 2)
        self.assertEqual(report['deliveries_per_second'], 50)
        self.assertEqual(report['p95_ms'], 95)
        self.assertEqual(report['p99_ms'], 99)
        with self.assertRaises(ValueError):
            summarize([], 1)


if __name__ == '__main__':
    unittest.main()
