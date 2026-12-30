CREATE TABLE IF NOT EXISTS "TenantMemberships"
(
    "Id"          TEXT PRIMARY KEY DEFAULT (lower(hex(randomblob(16)))),
    "UserId"      TEXT NOT NULL,
    "TenantId"    TEXT NOT NULL,
    "IsActive"    INTEGER NOT NULL DEFAULT 1,
    "JoinedAt"    TEXT NOT NULL DEFAULT CURRENT_TIMESTAMP,
    "UpdatedAt"   TEXT NOT NULL DEFAULT CURRENT_TIMESTAMP,
    "OrgPermissions" TEXT NOT NULL DEFAULT '',
    FOREIGN KEY ("TenantId") REFERENCES "Tenants" ("Id") ON DELETE CASCADE,
    CONSTRAINT "UQ_TenantMemberships_User_Tenant" UNIQUE ("UserId", "TenantId")
);
CREATE INDEX IF NOT EXISTS "IX_TenantMemberships_UserId" ON "TenantMemberships" ("UserId");
CREATE INDEX IF NOT EXISTS "IX_TenantMemberships_TenantId" ON "TenantMemberships" ("TenantId");