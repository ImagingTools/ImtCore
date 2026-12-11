BEGIN;
CREATE SCHEMA IF NOT EXISTS mqtt;
CREATE TABLE IF NOT EXISTS mqtt.sessions (
    client_id bytea NOT NULL CHECK (octet_length(client_id) BETWEEN 1 AND 65535),
    snapshot bytea NOT NULL CHECK (octet_length(snapshot) > 0),
    client_id_hash bytea GENERATED ALWAYS AS (sha256(client_id)) STORED PRIMARY KEY
);
CREATE TABLE IF NOT EXISTS mqtt.retained (
    topic bytea NOT NULL CHECK (octet_length(topic) BETWEEN 1 AND 65535),
    payload bytea NOT NULL CHECK (octet_length(payload) > 0),
    qos smallint NOT NULL CHECK (qos BETWEEN 0 AND 2),
    topic_hash bytea GENERATED ALWAYS AS (sha256(topic)) STORED PRIMARY KEY
);
CREATE TABLE IF NOT EXISTS mqtt.pending_wills (
    event_id bytea PRIMARY KEY CHECK (octet_length(event_id) = 16),
    record bytea NOT NULL CHECK (octet_length(record) > 0)
);
CREATE TABLE IF NOT EXISTS mqtt.broker_state (
    singleton boolean PRIMARY KEY CHECK (singleton),
    heartbeat_ms bigint NOT NULL CHECK (heartbeat_ms >= 0)
);
CREATE TABLE IF NOT EXISTS mqtt.incoming_events (
    client_id bytea NOT NULL CHECK (octet_length(client_id) BETWEEN 1 AND 65535),
    client_id_hash bytea GENERATED ALWAYS AS (sha256(client_id)) STORED REFERENCES mqtt.sessions(client_id_hash) ON DELETE CASCADE,
    packet_id integer NOT NULL CHECK (packet_id BETWEEN 1 AND 65535),
    fingerprint bytea NOT NULL CHECK (octet_length(fingerprint) = 32),
    event_id bytea NOT NULL UNIQUE CHECK (octet_length(event_id) = 16),
    PRIMARY KEY (client_id_hash, packet_id)
);
COMMIT;
