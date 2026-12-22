CREATE TABLE IF NOT EXISTS "${TableScheme}"."TaskWatchers"
(
    "TaskId"    UUID NOT NULL,
    "UserId"    UUID NOT NULL,
    "CreatedAt" TIMESTAMP WITHOUT TIME ZONE NOT NULL DEFAULT (NOW() AT TIME ZONE 'UTC'),
    PRIMARY KEY ("TaskId", "UserId")
);
CREATE INDEX IF NOT EXISTS "IX_TaskWatchers_UserId" ON "${TableScheme}"."TaskWatchers" ("UserId");
