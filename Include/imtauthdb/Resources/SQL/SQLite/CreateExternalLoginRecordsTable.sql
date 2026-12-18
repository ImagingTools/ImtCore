CREATE TABLE IF NOT EXISTS "ExternalLoginRecords"
(
    "Id"        TEXT PRIMARY KEY,
    "Kind"      TEXT NOT NULL DEFAULT '',
    "LookupKey" TEXT NOT NULL DEFAULT '',
    "ExpiresAt" TEXT NOT NULL DEFAULT '',
    "Data"      TEXT
);

CREATE INDEX IF NOT EXISTS "IX_ExternalLoginRecords_Lookup"
    ON "ExternalLoginRecords" ("Kind", "LookupKey");

CREATE INDEX IF NOT EXISTS "IX_ExternalLoginRecords_Expiration"
    ON "ExternalLoginRecords" ("Kind", "ExpiresAt");
