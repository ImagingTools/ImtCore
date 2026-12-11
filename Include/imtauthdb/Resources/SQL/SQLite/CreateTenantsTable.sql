CREATE TABLE IF NOT EXISTS "Tenants"
(
    "Id"          TEXT PRIMARY KEY DEFAULT (lower(hex(randomblob(16)))),
    "Name"        TEXT NOT NULL,
    "Description" TEXT NOT NULL DEFAULT '',
    "OwnerId"     TEXT NOT NULL DEFAULT '',
    "CreatorId"   TEXT NOT NULL DEFAULT '',
    "IsActive"    INTEGER NOT NULL DEFAULT 1,
    "CreatedAt"   TEXT NOT NULL DEFAULT CURRENT_TIMESTAMP,
    "UpdatedAt"   TEXT NOT NULL DEFAULT CURRENT_TIMESTAMP,
    "ParentTenantId" TEXT DEFAULT NULL,
    "Country"     TEXT NOT NULL DEFAULT '',
    "PostalCode"  TEXT NOT NULL DEFAULT '',
    "City"        TEXT NOT NULL DEFAULT '',
    "Street"      TEXT NOT NULL DEFAULT '',
    "Email"       TEXT NOT NULL DEFAULT '',
    "Website"     TEXT NOT NULL DEFAULT ''
);