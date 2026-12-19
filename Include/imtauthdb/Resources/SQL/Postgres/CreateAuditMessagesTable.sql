CREATE TABLE IF NOT EXISTS "AuditMessages" (
	"Id" TEXT PRIMARY KEY,
	"LogType" TEXT NOT NULL,
	"TenantId" TEXT NOT NULL,
	"Category" INTEGER NOT NULL,
	"EventId" TEXT,
	"ActorId" TEXT,
	"SubjectId" TEXT,
	"Text" TEXT,
	"Time" TIMESTAMP NOT NULL,
	"Data" TEXT
);

CREATE INDEX IF NOT EXISTS "IdxAuditMessagesTenantLogTypeTime" ON "AuditMessages" ("TenantId", "LogType", "Time");
