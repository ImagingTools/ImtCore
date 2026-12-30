CREATE TABLE IF NOT EXISTS "TenantContracts" (
	"Id" TEXT PRIMARY KEY,
	"InitiatorTenantId" TEXT NOT NULL,
	"ProductId" TEXT NOT NULL,
	"Number" TEXT,
	"Name" TEXT,
	"State" INTEGER NOT NULL DEFAULT 0,
	"StartsAt" TIMESTAMP,
	"EndsAt" TIMESTAMP,
	"EndState" INTEGER,
	"Renewing" INTEGER,
	"PersonalAcceptanceRequired" INTEGER,
	"SubmittedAt" TIMESTAMP,
	"CreatedAt" TIMESTAMP,
	"UpdatedAt" TIMESTAMP,
	"Data" TEXT
);

CREATE INDEX IF NOT EXISTS "IdxTenantContractsProductId" ON "TenantContracts" ("ProductId");

CREATE INDEX IF NOT EXISTS "IdxTenantContractsInitiatorTenantId" ON "TenantContracts" ("InitiatorTenantId");
CREATE INDEX IF NOT EXISTS "IdxTenantContractsInitiatorNumber" ON "TenantContracts" ("InitiatorTenantId", (LENGTH("Number")), "Number");
CREATE INDEX IF NOT EXISTS "IdxTenantContractsProductUpdatedAt" ON "TenantContracts" ("ProductId", "UpdatedAt", "Id");

CREATE TABLE IF NOT EXISTS "TenantContractParties" (
	"ContractId" TEXT NOT NULL,
	"TenantId" TEXT NOT NULL,
	PRIMARY KEY ("ContractId", "TenantId")
);

CREATE INDEX IF NOT EXISTS "IdxTenantContractPartiesTenantId" ON "TenantContractParties" ("TenantId");

-- The permissions the contracts give: the rights of a user are found from its organizations and groups, not by reading every contract
CREATE TABLE IF NOT EXISTS "TenantContractAllocations" (
	"ContractId" TEXT NOT NULL,
	"AllocationId" TEXT NOT NULL,
	"ProductId" TEXT NOT NULL,
	"GrantorTenantId" TEXT NOT NULL,
	"GranteeTenantId" TEXT NOT NULL,
	"PermissionIds" TEXT,
	"Bound" INTEGER NOT NULL DEFAULT 0,
	"ValidFrom" TIMESTAMP,
	"ValidUntil" TIMESTAMP,
	PRIMARY KEY ("ContractId", "AllocationId")
);

CREATE INDEX IF NOT EXISTS "IdxTenantContractAllocationsGrantee" ON "TenantContractAllocations" ("GranteeTenantId", "ProductId", "GrantorTenantId");
