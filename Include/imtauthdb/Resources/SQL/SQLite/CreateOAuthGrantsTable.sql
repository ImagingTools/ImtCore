CREATE TABLE IF NOT EXISTS "OAuthGrants"
(
    "Id"        TEXT PRIMARY KEY,
    "ClientId"  TEXT NOT NULL DEFAULT '',
    "UserId"    TEXT NOT NULL DEFAULT '',
    "ProductId" TEXT NOT NULL DEFAULT '',
    "TenantId"  TEXT NOT NULL DEFAULT '',
    "ExpiresAt" TEXT NOT NULL DEFAULT '',
    "Revoked"   INTEGER NOT NULL DEFAULT 0,
    "Data"      TEXT
);

CREATE INDEX IF NOT EXISTS "IX_OAuthGrants_UserId"
    ON "OAuthGrants" ("UserId");

CREATE INDEX IF NOT EXISTS "IX_OAuthGrants_TenantId"
    ON "OAuthGrants" ("TenantId");
