CREATE TABLE IF NOT EXISTS "TaskWatchers"
(
    "TaskId"    TEXT NOT NULL,
    "UserId"    TEXT NOT NULL,
    "CreatedAt" TEXT NOT NULL DEFAULT CURRENT_TIMESTAMP,
    PRIMARY KEY ("TaskId", "UserId")
);
CREATE INDEX IF NOT EXISTS "IX_TaskWatchers_UserId" ON "TaskWatchers" ("UserId");
