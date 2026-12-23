CREATE TABLE IF NOT EXISTS "TenantConnectionCodes" (
"TenantId" UUID PRIMARY KEY,
"ConnectionCode" TEXT NOT NULL UNIQUE,
"AllowConnectionsByCode" BOOLEAN NOT NULL DEFAULT true,
"CreatedAt" TIMESTAMP NOT NULL,
CONSTRAINT "FK_TenantConnectionCodes_TenantId" FOREIGN KEY ("TenantId") REFERENCES "Tenants" ("Id") ON DELETE CASCADE
);

CREATE INDEX IF NOT EXISTS "IdxTenantConnectionCodesCode" ON "TenantConnectionCodes" ("ConnectionCode");

CREATE TABLE IF NOT EXISTS "TenantConnectionRequests" (
"Id" UUID PRIMARY KEY DEFAULT gen_random_uuid(),
"SourceTenantId" UUID NOT NULL,
"TargetTenantId" UUID NOT NULL,
"ConnectionCode" TEXT,
"Message" TEXT,
"Status" INTEGER NOT NULL DEFAULT 0,
"CreatedAt" TIMESTAMP NOT NULL,
"RespondedAt" TIMESTAMP,
CONSTRAINT "FK_TenantConnectionRequests_SourceTenantId" FOREIGN KEY ("SourceTenantId") REFERENCES "Tenants" ("Id") ON DELETE CASCADE,
CONSTRAINT "FK_TenantConnectionRequests_TargetTenantId" FOREIGN KEY ("TargetTenantId") REFERENCES "Tenants" ("Id") ON DELETE CASCADE
);

CREATE INDEX IF NOT EXISTS "IdxTenantConnectionRequestsSourceTenantId" ON "TenantConnectionRequests" ("SourceTenantId");
CREATE INDEX IF NOT EXISTS "IdxTenantConnectionRequestsTargetTenantId" ON "TenantConnectionRequests" ("TargetTenantId");

-- Two organizations have one pending request, whichever asks. Older databases may hold more: the oldest stays, the others are cancelled
UPDATE "TenantConnectionRequests" SET "Status" = 3, "RespondedAt" = (now() AT TIME ZONE 'UTC') WHERE "Id" IN (
SELECT "Id" FROM (
SELECT "Id", ROW_NUMBER() OVER (PARTITION BY LEAST("SourceTenantId", "TargetTenantId"), GREATEST("SourceTenantId", "TargetTenantId") ORDER BY "CreatedAt", "Id") AS "Number"
FROM "TenantConnectionRequests" WHERE "Status" = 0) AS "PendingRequests"
WHERE "Number" > 1);

CREATE UNIQUE INDEX IF NOT EXISTS "UqTenantConnectionRequestsPending" ON "TenantConnectionRequests" ((LEAST("SourceTenantId", "TargetTenantId")), (GREATEST("SourceTenantId", "TargetTenantId"))) WHERE "Status" = 0;

CREATE TABLE IF NOT EXISTS "TenantConnections" (
"Id" UUID PRIMARY KEY DEFAULT gen_random_uuid(),
"TenantAId" UUID NOT NULL,
"TenantBId" UUID NOT NULL,
"Status" INTEGER NOT NULL DEFAULT 0,
"CreatedAt" TIMESTAMP NOT NULL,
"UpdatedAt" TIMESTAMP,
UNIQUE ("TenantAId", "TenantBId"),
CONSTRAINT "FK_TenantConnections_TenantAId" FOREIGN KEY ("TenantAId") REFERENCES "Tenants" ("Id") ON DELETE CASCADE,
CONSTRAINT "FK_TenantConnections_TenantBId" FOREIGN KEY ("TenantBId") REFERENCES "Tenants" ("Id") ON DELETE CASCADE
);

CREATE INDEX IF NOT EXISTS "IdxTenantConnectionsTenantAId" ON "TenantConnections" ("TenantAId");
CREATE INDEX IF NOT EXISTS "IdxTenantConnectionsTenantBId" ON "TenantConnections" ("TenantBId");
