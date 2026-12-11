CREATE TABLE IF NOT EXISTS "UserLastConnections"
(
    "UserId" TEXT PRIMARY KEY,
    "LastConnection" timestamp without time zone NOT NULL -- UTC
);

-- The former document table kept a revision per sign-in; its times are not carried over
DROP TABLE IF EXISTS "UserConnections";

DO $$
BEGIN
    IF to_regclass('"TenantEntityBindings"') IS NOT NULL THEN
        DELETE FROM "TenantEntityBindings" WHERE "EntityType" = 'UserConnections';
    END IF;
END $$;
