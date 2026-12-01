CREATE TABLE IF NOT EXISTS "MfaCredentials" (
	"Id" TEXT PRIMARY KEY,
	"UserId" TEXT NOT NULL,
	"EnrolledAt" TEXT,
	"Data" TEXT
);

CREATE UNIQUE INDEX IF NOT EXISTS "IdxMfaCredentialsUserId" ON "MfaCredentials" ("UserId");
