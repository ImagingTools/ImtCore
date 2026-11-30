DO $$
BEGIN
    IF EXISTS (
        SELECT 1 FROM information_schema.tables
        WHERE table_schema = '${TableScheme}'
          AND table_name = 'DocumentShares'
    ) THEN
        RETURN;
    END IF;

    CREATE TABLE "${TableScheme}"."DocumentShares"
    (
        "Id"              TEXT PRIMARY KEY,
        "CollectionId"    TEXT NOT NULL,
        "EntityId"        TEXT NOT NULL,
        "EntityName"      TEXT,
        "OwnerTenantId"   TEXT NOT NULL,
        "OwnerTenantName" TEXT,
        "TargetTenantId"  TEXT NOT NULL,
        "TargetTenantName" TEXT,
        "TargetGroupIds"  TEXT NOT NULL DEFAULT '',
        "DistributionMode" INTEGER NOT NULL DEFAULT 1,
        "ContractId"      TEXT,
        "AccessLevel"     INTEGER NOT NULL,
        "Status"          INTEGER NOT NULL,
        "ValidUntil"      TIMESTAMP WITHOUT TIME ZONE,
        "Message"         TEXT,
        "CreatedByUserId" TEXT,
        "CreatedAt"       TIMESTAMP WITHOUT TIME ZONE NOT NULL,
        "UpdatedAt"       TIMESTAMP WITHOUT TIME ZONE
    );

    -- One share of a document with an organization per contract
    CREATE UNIQUE INDEX "UX_DocumentShares_Entity_Target_Contract" ON "${TableScheme}"."DocumentShares" ("EntityId", "TargetTenantId", COALESCE("ContractId", ''));
    CREATE INDEX "IX_DocumentShares_TargetTenantId_Status" ON "${TableScheme}"."DocumentShares" ("TargetTenantId", "Status");
    CREATE INDEX "IX_DocumentShares_OwnerTenantId" ON "${TableScheme}"."DocumentShares" ("OwnerTenantId");
    CREATE INDEX "IX_DocumentShares_ContractId_EntityId" ON "${TableScheme}"."DocumentShares" ("ContractId", "EntityId");
END
$$;
