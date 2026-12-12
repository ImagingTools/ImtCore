CREATE TABLE IF NOT EXISTS "ContractMemberAcceptances" (
	"Id" TEXT PRIMARY KEY,
	"ContractId" TEXT NOT NULL,
	"UserId" TEXT NOT NULL,
	"IsAccepted" INTEGER NOT NULL DEFAULT 0,
	"AnsweredAt" TEXT,
	"Data" TEXT
);

CREATE INDEX IF NOT EXISTS "IdxContractMemberAcceptancesContractId" ON "ContractMemberAcceptances" ("ContractId");

CREATE INDEX IF NOT EXISTS "IdxContractMemberAcceptancesUserId" ON "ContractMemberAcceptances" ("UserId");
