CREATE TABLE IF NOT EXISTS "TicketAssignees"
(
    "TicketId" TEXT NOT NULL,
    "UserId"   TEXT NOT NULL,
    PRIMARY KEY ("TicketId", "UserId")
);
CREATE INDEX IF NOT EXISTS "IX_TicketAssignees_UserId" ON "TicketAssignees" ("UserId");
