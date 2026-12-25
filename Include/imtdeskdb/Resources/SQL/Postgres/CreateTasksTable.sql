CREATE TABLE IF NOT EXISTS "${TableScheme}"."Tasks"
(
    "Id"            UUID PRIMARY KEY DEFAULT gen_random_uuid(),
    "Number"        SERIAL NOT NULL UNIQUE,
    "Title"         TEXT NOT NULL,
    "Description"   TEXT NOT NULL DEFAULT '',
    "TicketId"      UUID,
    "ProjectId"     TEXT,
    "AssigneeId"    UUID,
    "CreatorId"     UUID,
    "Status"        INTEGER NOT NULL DEFAULT 0,
    "Priority"      INTEGER NOT NULL DEFAULT 1,
    "StartDate"     TIMESTAMP WITHOUT TIME ZONE,
    "DueDate"       TIMESTAMP WITHOUT TIME ZONE,
    "PlannedEffort" INTEGER NOT NULL DEFAULT 0,
    "CreatedAt"     TIMESTAMP WITHOUT TIME ZONE NOT NULL DEFAULT (NOW() AT TIME ZONE 'UTC'),
    "UpdatedAt"     TIMESTAMP WITHOUT TIME ZONE NOT NULL DEFAULT (NOW() AT TIME ZONE 'UTC'),
    "CompletedAt"   TIMESTAMP WITHOUT TIME ZONE
);
CREATE INDEX IF NOT EXISTS "IX_Tasks_TicketId" ON "${TableScheme}"."Tasks" ("TicketId");
CREATE INDEX IF NOT EXISTS "IX_Tasks_ProjectId" ON "${TableScheme}"."Tasks" ("ProjectId");
CREATE INDEX IF NOT EXISTS "IX_Tasks_AssigneeId" ON "${TableScheme}"."Tasks" ("AssigneeId");
CREATE INDEX IF NOT EXISTS "IX_Tasks_CreatorId" ON "${TableScheme}"."Tasks" ("CreatorId");
CREATE INDEX IF NOT EXISTS "IX_Tasks_Status" ON "${TableScheme}"."Tasks" ("Status");
CREATE INDEX IF NOT EXISTS "IX_Tasks_DueDate" ON "${TableScheme}"."Tasks" ("DueDate");
