CREATE TABLE IF NOT EXISTS "ExternalServiceConfigurations" (
	"Id" TEXT PRIMARY KEY,
	"TenantId" TEXT NOT NULL,
	"Data" TEXT
);

CREATE UNIQUE INDEX IF NOT EXISTS "IdxExternalServiceConfigurationsTenantId" ON "ExternalServiceConfigurations" ("TenantId");
