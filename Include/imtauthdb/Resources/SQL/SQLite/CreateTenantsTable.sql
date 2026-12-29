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
    "CreatorTenantId" TEXT DEFAULT NULL,
    "Icon"        TEXT NOT NULL DEFAULT ''
);
CREATE INDEX IF NOT EXISTS "IX_Tenants_CreatorTenantId" ON "Tenants" ("CreatorTenantId");

CREATE TABLE IF NOT EXISTS "Tenants_ReservedIds" ("Id" TEXT PRIMARY KEY);
