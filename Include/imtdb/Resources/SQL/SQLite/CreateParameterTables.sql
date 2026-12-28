-- Tables of a file with a parameter set. An existing content is replaced.
DROP TABLE IF EXISTS "ParameterLinks";
DROP TABLE IF EXISTS "Parameters";

-- One row for each parameter. A set is a row without a value, the stored set itself has the Id '/'.
-- Id is the path of the parameter in the set that owns it. Value is a JSON object, TypeId and TypeVersion name its schema.
CREATE TABLE "Parameters" (
	"Id" TEXT NOT NULL PRIMARY KEY,
	"TypeId" TEXT NOT NULL,
	"TypeVersion" INTEGER NOT NULL,
	"Value" TEXT
);

-- Hierarchy of the parameters: the set ParentId contains the parameter ChildId under the name ParameterId.
-- Composition: the set owns the parameter. Aggregation: the set only uses a parameter of another set.
CREATE TABLE "ParameterLinks" (
	"ParentId" TEXT NOT NULL REFERENCES "Parameters"("Id"),
	"ParameterId" TEXT NOT NULL,
	"ChildId" TEXT NOT NULL REFERENCES "Parameters"("Id"),
	"Kind" TEXT NOT NULL CHECK ("Kind" IN ('Composition', 'Aggregation')),
	PRIMARY KEY ("ParentId", "ParameterId")
);

-- A parameter has one owner at most
CREATE UNIQUE INDEX "ParameterLinksOwner" ON "ParameterLinks"("ChildId") WHERE "Kind" = 'Composition';
