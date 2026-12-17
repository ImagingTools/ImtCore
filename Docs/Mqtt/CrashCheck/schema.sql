-- Test-only schema; apply ONLY to a disposable, isolated database.
BEGIN;
CREATE SCHEMA IF NOT EXISTS mqtt_crashcheck;
CREATE TABLE IF NOT EXISTS mqtt_crashcheck.receipts (
    event_id bytea PRIMARY KEY CHECK (octet_length(event_id) = 16),
    topic bytea NOT NULL,
    payload bytea NOT NULL
);
CREATE TABLE IF NOT EXISTS mqtt_crashcheck.effects (
    topic bytea NOT NULL,
    payload bytea NOT NULL
);
COMMIT;
