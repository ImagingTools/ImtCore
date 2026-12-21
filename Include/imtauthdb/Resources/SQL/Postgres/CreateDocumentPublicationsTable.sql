DO $$
BEGIN
    IF EXISTS (
        SELECT 1 FROM information_schema.tables
        WHERE table_schema = '${TableScheme}'
          AND table_name = 'DocumentPublications'
    ) THEN
        RETURN;
    END IF;

    CREATE TABLE "${TableScheme}"."DocumentPublications"
    (
        "EntityType"        TEXT NOT NULL,
        "EntityId"          TEXT NOT NULL,
        "IsReadOnly"        INTEGER NOT NULL DEFAULT 1,
        "IsRemovable"       INTEGER NOT NULL DEFAULT 0,
        "PublishedByUserId" TEXT,
        "PublishedAt"       TIMESTAMP WITHOUT TIME ZONE NOT NULL,
        PRIMARY KEY ("EntityType", "EntityId")
    );
END
$$;
