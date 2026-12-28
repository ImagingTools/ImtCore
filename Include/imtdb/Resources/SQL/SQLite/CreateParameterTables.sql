-- Parameters of the stored parameter sets, one row for each parameter; a set is a row without a value.
-- Id of a set that is stored by its own name is this name, any other Id is a UUID.
-- Value is a JSON object, TypeId and TypeVersion name its schema.
CREATE TABLE IF NOT EXISTS "Parameters" (
	"Id" TEXT NOT NULL PRIMARY KEY,
	"TypeId" TEXT NOT NULL,
	"TypeVersion" INTEGER NOT NULL,
	"Value" TEXT,
	"LastModified" TEXT NOT NULL DEFAULT CURRENT_TIMESTAMP
);

-- Hierarchy of the parameters: ParentId contains ChildId under the name ParameterId.
-- Composition: the set owns the parameter, it is removed with the set. Aggregation: the set only uses a parameter of another set.
CREATE TABLE IF NOT EXISTS "ParameterLinks" (
	"ParentId" TEXT NOT NULL REFERENCES "Parameters"("Id") ON DELETE CASCADE,
	"ParameterId" TEXT NOT NULL,
	"ChildId" TEXT NOT NULL REFERENCES "Parameters"("Id"),
	"Kind" TEXT NOT NULL CHECK ("Kind" IN ('Composition', 'Aggregation')),
	PRIMARY KEY ("ParentId", "ParameterId")
);

CREATE INDEX IF NOT EXISTS "ParameterLinksChild" ON "ParameterLinks"("ChildId");

-- A parameter has one owner at most
CREATE UNIQUE INDEX IF NOT EXISTS "ParameterLinksOwner" ON "ParameterLinks"("ChildId") WHERE "Kind" = 'Composition';
