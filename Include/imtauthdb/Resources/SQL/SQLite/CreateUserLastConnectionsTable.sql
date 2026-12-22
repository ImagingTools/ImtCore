CREATE TABLE IF NOT EXISTS "UserLastConnections"
(
    "UserId" TEXT PRIMARY KEY,
    "LastConnection" TEXT NOT NULL -- UTC, ISO 8601
);

-- The former document table kept a revision per sign-in, its times are not carried over
DROP TABLE IF EXISTS "UserConnections";
