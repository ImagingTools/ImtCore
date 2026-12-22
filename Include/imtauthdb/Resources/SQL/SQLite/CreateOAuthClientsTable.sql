CREATE TABLE IF NOT EXISTS "OAuthClients"
(
    "Id"           TEXT PRIMARY KEY,
    "ClientName"   TEXT NOT NULL DEFAULT '',
    "Registration" TEXT NOT NULL DEFAULT '',
    "CreatedAt"    TEXT NOT NULL DEFAULT '',
    "Data"         TEXT
);
