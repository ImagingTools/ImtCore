CREATE TABLE IF NOT EXISTS "DocumentPublications"
(
    "EntityType"        TEXT NOT NULL,
    "EntityId"          TEXT NOT NULL,
    "IsReadOnly"        INTEGER NOT NULL DEFAULT 1,
    "IsRemovable"       INTEGER NOT NULL DEFAULT 0,
    "PublishedByUserId" TEXT,
    "PublishedAt"       TEXT NOT NULL,
    PRIMARY KEY ("EntityType", "EntityId")
);
