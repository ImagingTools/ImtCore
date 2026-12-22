CREATE TABLE IF NOT EXISTS "ServerInstances" (
	"Id" TEXT PRIMARY KEY,
	"ProductId" TEXT NOT NULL,
	"ClientProductId" TEXT NOT NULL,
	"InstanceName" TEXT,
	"ProductName" TEXT,
	"ProductVersion" TEXT,
	"HostName" TEXT,
	"Status" TEXT NOT NULL,
	"FirstSeenAt" TIMESTAMP,
	"LastSeenAt" TIMESTAMP,
	"Data" TEXT
);

CREATE INDEX IF NOT EXISTS "IdxServerInstancesClientProductId" ON "ServerInstances" ("ClientProductId");
CREATE INDEX IF NOT EXISTS "IdxServerInstancesStatus" ON "ServerInstances" ("Status");
CREATE INDEX IF NOT EXISTS "IdxServerInstancesLastSeenAt" ON "ServerInstances" ("LastSeenAt");
