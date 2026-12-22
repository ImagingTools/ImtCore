CREATE TABLE IF NOT EXISTS "MfaCredentials" (
	"Id" TEXT PRIMARY KEY,
	"UserId" TEXT NOT NULL,
	"EnrolledAt" TEXT,
	"Revision" BIGINT NOT NULL DEFAULT 0,
	"Data" TEXT
);

CREATE UNIQUE INDEX IF NOT EXISTS "IdxMfaCredentialsUserId" ON "MfaCredentials" ("UserId");
