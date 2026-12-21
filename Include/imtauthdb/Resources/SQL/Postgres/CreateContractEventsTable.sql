CREATE TABLE IF NOT EXISTS "TenantContractEvents" (
	"Id" TEXT PRIMARY KEY,
	"ContractId" TEXT NOT NULL,
	"TenantId" TEXT,
	"Type" INTEGER NOT NULL,
	"Time" TIMESTAMP,
	"Data" TEXT,
	"IsPrivate" INTEGER,
	"PeerTenantId" TEXT,
	"SubjectId" TEXT
);

CREATE INDEX IF NOT EXISTS "IdxTenantContractEventsContractId" ON "TenantContractEvents" ("ContractId");
CREATE INDEX IF NOT EXISTS "IdxTenantContractEventsContractTime" ON "TenantContractEvents" ("ContractId", "Time");
CREATE INDEX IF NOT EXISTS "IdxTenantContractEventsContractType" ON "TenantContractEvents" ("ContractId", "Type", "SubjectId");
