CREATE TABLE IF NOT EXISTS "${TableScheme}"."TicketAssignees"
(
    "TicketId" UUID NOT NULL,
    "UserId"   UUID NOT NULL,
    PRIMARY KEY ("TicketId", "UserId")
);
CREATE INDEX IF NOT EXISTS "IX_TicketAssignees_UserId" ON "${TableScheme}"."TicketAssignees" ("UserId");
