CREATE TABLE IF NOT EXISTS "Tasks"
(
    "Id"            TEXT PRIMARY KEY DEFAULT (lower(hex(randomblob(16)))),
    "Number"        INTEGER UNIQUE,
    "Title"         TEXT NOT NULL,
    "Description"   TEXT NOT NULL DEFAULT '',
    "TicketId"      TEXT,
    "ProjectId"     TEXT,
    "AssigneeId"    TEXT,
    "CreatorId"     TEXT,
    "Status"        INTEGER NOT NULL DEFAULT 0,
    "Priority"      INTEGER NOT NULL DEFAULT 1,
    "StartDate"     TEXT,
    "DueDate"       TEXT,
    "PlannedEffort" INTEGER NOT NULL DEFAULT 0,
    "CreatedAt"     TEXT NOT NULL DEFAULT CURRENT_TIMESTAMP,
    "UpdatedAt"     TEXT NOT NULL DEFAULT CURRENT_TIMESTAMP,
    "CompletedAt"   TEXT
);
CREATE INDEX IF NOT EXISTS "IX_Tasks_TicketId" ON "Tasks" ("TicketId");
CREATE INDEX IF NOT EXISTS "IX_Tasks_ProjectId" ON "Tasks" ("ProjectId");
CREATE INDEX IF NOT EXISTS "IX_Tasks_AssigneeId" ON "Tasks" ("AssigneeId");
CREATE INDEX IF NOT EXISTS "IX_Tasks_CreatorId" ON "Tasks" ("CreatorId");
CREATE INDEX IF NOT EXISTS "IX_Tasks_Status" ON "Tasks" ("Status");
CREATE INDEX IF NOT EXISTS "IX_Tasks_DueDate" ON "Tasks" ("DueDate");
