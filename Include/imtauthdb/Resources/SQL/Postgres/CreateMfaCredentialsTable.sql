CREATE TABLE IF NOT EXISTS "MfaCredentials" (
	"Id" TEXT PRIMARY KEY,
	"UserId" TEXT NOT NULL,
	"EnrolledAt" TIMESTAMP,
	"Data" TEXT
);

CREATE UNIQUE INDEX IF NOT EXISTS "IdxMfaCredentialsUserId" ON "MfaCredentials" ("UserId");
