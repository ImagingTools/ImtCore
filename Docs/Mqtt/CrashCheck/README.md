# MQTT process-crash verification (test-only)

This directory supplies an opt-in standalone test application, an independent
Python MQTT wire client, and a process-kill driver. It does **not** add test
fault-injection hooks to the production broker. The adapter exposes both storage
interfaces on one object and delegates to the real PostgreSQL component. The
example sink implements the actual receipt + business-effect database transaction
from `../Postgres/README.md`; it is not the application-specific IotPlatform sink.

## Build and configure

Install Qt6 Core, Network, Sql, Test, the Qt QPSQL driver, ACF, and Python 3.
Build from the root of a full ImtCore checkout with the combined patch applied:

```sh
cmake -S Docs/Mqtt/CrashCheck -B build-mqtt-crash -G Ninja \
  -DACF_FOLDER=/path/to/ACF -DACF_LIB_CONFIG=<ACF_CONFIG>
cmake --build build-mqtt-crash
ctest --test-dir build-mqtt-crash --output-on-failure
```

On Windows use the appropriate Qt/ACF environment and executable suffix;
ensure Qt and QPSQL/libpq runtime libraries are on the search path. The Python
wire/driver unit tests can run without Qt or PostgreSQL:

```sh
cd Docs/Mqtt/CrashCheck
python -m unittest -v test_crash_check.py test_network_fault_check.py test_load_check.py
```

## Database safety and execution

**Use a new, empty, disposable PostgreSQL database only. Do not use production
or shared test data.** The helper does not delete database contents. The driver
refuses to start if either MQTT tables or the test receipt/effect tables contain
rows. No other broker may use the database during the run.

Apply both schemas as a database owner, using an appropriately configured
PostgreSQL connection with TLS:

```sh
psql -v ON_ERROR_STOP=1 -f Docs/Mqtt/Postgres/schema.sql
psql -v ON_ERROR_STOP=1 -f Docs/Mqtt/CrashCheck/schema.sql
```

Grant the service account USAGE on both schemas, SELECT/INSERT/UPDATE/DELETE
on the five production MQTT tables, and SELECT/INSERT on the two test tables.
Set the environment for the helper as in `../Postgres/README.md`:
`MQTT_PG_DATABASE`, `MQTT_PG_HOST`, `MQTT_PG_PORT`, `MQTT_PG_USER`,
`MQTT_PG_PASSWORD`. QPSQL uses `sslmode=verify-full`; configure the trusted CA
(e.g. via `PGSSLROOTCERT`) and matching hostname. Keep passwords out of command
arguments and logs. Confirm isolation by setting `MQTT_CRASHCHECK_ISOLATED=YES`.
Then, from the checkout root:

```sh
python Docs/Mqtt/CrashCheck/crash_check.py build-mqtt-crash/imtmqttCrashBroker
```

The executable listens on loopback with an ephemeral port. The driver manages
its child processes using SIGKILL on Unix or TerminateProcess on Windows, not
`Stop()` or a simulated restart. Commit barriers are explicit stdout markers;
the driver checks no network reply was sent before a barrier, then kills the
process. Each restart opens a new broker and database pool.

| Scenario | Expected invariant |
|---|---|
| External sink commit, before broker checkpoint | One receipt, one effect, durable pending event; no retained state yet |
| Broker publication commit, before PUBREC | Retained and subscriber state committed; reservation removed; effect remains unique |
| After PUBREC, before PUBREL | Duplicate PUBLISH returns original PUBREC without a second effect |
| Outgoing PUBREL, before PUBCOMP | Reconnect repeats PUBREL with original packet identifier, no duplicate PUBLISH |
| Kill a clean-session client with Will | Journal survives; restart routes Will; second restart does not repeat completed Will |
| CONNECT commit, before CONNACK | Reconnect with CleanSession=0 gets Session Present=1 |
| Commit succeeds but store adapter returns false | No ACK, new connections refused; restart suppresses duplicate application delivery |
| Crash of online persistent session then expiry | New broker removes expired session and accepts same ID with Session Present=0 |

A successful run leaves receipt/effect rows and MQTT state in the disposable
database for inspection. Use a fresh database for the next run. Do not confuse
an injected false return after successful commit with an actual libpq disconnect
or proof of database failover behavior. Real PostgreSQL shutdown/restart, TCP
faults, disk failure, concurrent load, and IotPlatform business transactions
are still separate tests. The full scenario is **not** automatically run by CTest.


## Actual network-fault test

Use a **different, newly migrated empty database** from the process-crash test.
This scenario transparently relays PostgreSQL TCP on loopback and cuts every
existing connection immediately after the sample application transaction commits,
then resumes the broker so its next checkpoint encounters a genuine socket loss.
The proxy also refuses new connections until explicitly healed. TLS remains
end-to-end (`sslmode=verify-full`), and the original DB hostname is unchanged.
The child uses libpq `PGHOSTADDR=127.0.0.1` and the proxy port; the direct
inspection subprocess uses the original environment. A single TCP endpoint is
required, not a multi-host libpq DSN. The proxy does not terminate TLS, stop
PostgreSQL, alter firewall rules or delete any records. It verifies an active
relay before injecting the fault.

```sh
python Docs/Mqtt/CrashCheck/network_fault_check.py build-mqtt-crash/imtmqttCrashBroker
```

Expected: no PUBREC, new CONNECT refused with code 3, one durable application
receipt and a pending incoming event; after restoring the route and restarting,
retransmission completes the original event, retained data is readable, and the
application effect count remains one. This is a real client-to-DB transport
interruption, not database process failover or a disk-failure test. The loopback
proxy unit test requires no database; the end-to-end scenario does.

## Durable load check

Use another fresh isolated migrated database. Each worker maintains its own
persistent publisher and subscriber, verifies payload identity/order, completes
both QoS 2 handshakes, and checks that every delivery produced exactly one test
receipt and one test effect. All workers begin together. The measured latency
covers PUBLISH through both QoS 2 exchanges and the subscriber's final PINGRESP;
throughput includes completion and disconnection of the workers. The optional
thresholds are opt-in and should be chosen for the actual deployment environment.

```sh
python Docs/Mqtt/CrashCheck/load_check.py build-mqtt-crash/imtmqttCrashBroker \
  --workers 4 --messages 100 --payload-size 256
```

The script prints JSON containing completed delivery count, elapsed time,
deliveries/second and p50/p95/p99/max latency. For controlled CI use
`--max-p99-ms` and/or `--min-rate`. This is a closed-loop isolated-topic workload,
not a saturation benchmark for one shared slow subscriber or a multi-day soak
run. Database contents are preserved for review. The load driver unit tests
validate metrics and payload construction only; run the full script with Qt/ACF
and PostgreSQL to obtain actual broker performance.


## Actual local PostgreSQL immediate-stop/restart check

**Do not run against production, a shared PostgreSQL instance, or a cluster
containing any useful data.** Use a separate locally running disposable
PostgreSQL cluster with a fresh migrated test DB, TLS verification, and the
same setup as CrashCheck. The OS user must own the test cluster. The role used
by the test must be allowed to read `data_directory` and execute
`pg_control_system()` (only grant these permissions in the dedicated test
cluster). Create a regular file `.mqtt-crashcheck-disposable` inside the test
cluster data directory with exactly `MQTT_CRASHCHECK_DISPOSABLE=YES`.

Set `MQTT_CRASHCHECK_ISOLATED=YES` and `MQTT_PG_RESTART_TEST=YES`, then run:

```sh
python Docs/Mqtt/CrashCheck/pg_restart_check.py build-mqtt-crash/imtmqttCrashBroker \
  --pg-ctl /path/to/pg_ctl --pg-controldata /path/to/pg_controldata \
  --pgdata /path/to/disposable-test-cluster
```

The driver checks the actual SQL server's loopback address, database, port,
canonical data directory, system identifier against `pg_controldata`, local
postmaster PID metadata, the marker, and empty test tables before issuing any
stop. It invokes `pg_ctl stop -m immediate` at the committed-application/
pre-broker-commit barrier, verifies that no PUBREC is issued and that subsequent
CONNECT is refused. It attempts to restore the cluster in a finally block,
verifies the SQL identity again, and checks durable retransmission. If restart
fails or the test runner itself is killed, manual recovery may be necessary.
This is a fault-injection test of one local cluster, not a production failover
procedure. Neither the marker nor the identity checks are authorization to
stop a shared database. The test deliberately preserves evidence rows.

## Independent Paho interoperability check

Use another fresh isolated migrated database. Install the optional test-only
Eclipse Paho client `paho-mqtt>=2.1,<3` in the test Python environment. Run:

```sh
python Docs/Mqtt/CrashCheck/paho_interop_check.py build-mqtt-crash/imtmqttCrashBroker
```

The Paho client uses MQTT 3.1.1, persistent publisher/subscriber sessions and
its own packet implementation. It checks offline QoS2 delivery, Session Present,
RETAIN=0 for an established subscription, RETAIN=1 for a fresh subscription,
binary payload identity, and the DB effect count. This is independent client
interoperability evidence only when executed. It does not replace the raw-wire
malformed-packet or process-kill tests. No production dependency is added.
