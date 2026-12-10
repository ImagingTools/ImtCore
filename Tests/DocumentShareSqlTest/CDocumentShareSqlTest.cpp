// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "CDocumentShareSqlTest.h"


// Qt includes
#include <QtCore/QDateTime>
#include <QtCore/QFile>
#include <QtCore/QUuid>
#include <QtSql/QSqlDatabase>
#include <QtSql/QSqlError>
#include <QtSql/QSqlQuery>

// ACF includes
#include <icomp/TSimComponentWrap.h>
#include <icomp/TSimComponentsFactory.h>
#include <iprm/CParamsSet.h>
#include <itest/CStandardTestExecutor.h>

// ImtCore includes
#include <imtauth/CTenantFilterParam.h>
#include <imtbase/CComplexCollectionFilter.h>
#include <imtbase/CObjectCollection.h>
#include <imtcol/CDocumentCollectionFilter.h>
#include <imtcol/CObjectIdFilter.h>
#include <imtdb/CPostgresXPathExtractorComp.h>
#include <imtdb/CSqlDatabaseDocumentDelegateComp.h>
#include <imtdb/CSqlDatabaseObjectCollectionComp.h>
#include <imtdb/CSqliteXPathExtractorComp.h>
#include <imtdb/DocumentTableIndexes.h>
#include <imtdb/IDatabaseEngine.h>
#include <imtdb/imtdb.h>


// The scripts of the share table are resources of the static library
static void InitImtAuthDbResources()
{
	Q_INIT_RESOURCE(imtauthdb);
}
static const bool s_isResourcesInitialized = (InitImtAuthDbResources(), true);


namespace
{


/**
	Engine on one connection to a test database.
*/
class CSqliteMemoryEngineComp:
			public icomp::CComponentBase,
			virtual public imtdb::IDatabaseEngine
{
public:
	typedef icomp::CComponentBase BaseClass;

	I_BEGIN_COMPONENT(CSqliteMemoryEngineComp);
		I_REGISTER_INTERFACE(imtdb::IDatabaseEngine);
	I_END_COMPONENT;

	/**
		Open the database of the driver: SQLite in memory, or the PostgreSQL database of the environment.
		\return False with \a errorMessage when it cannot be opened.
	*/
	bool Open(const QString& driverId, QString& errorMessage)
	{
		m_driverId = driverId.toUtf8();
		m_connectionName = QUuid::createUuid().toString(QUuid::WithoutBraces);
		QSqlDatabase database = QSqlDatabase::addDatabase(driverId, m_connectionName);
		if (driverId == QStringLiteral("QSQLITE")){
			database.setDatabaseName(QStringLiteral(":memory:"));
		}
		else{
			const QString databaseName = qEnvironmentVariable("TEST_PG_DATABASE", QStringLiteral("documentshare_test"));
			if (!databaseName.endsWith(QStringLiteral("_test"))){
				errorMessage = QStringLiteral("TEST_PG_DATABASE must end with _test");

				return false;
			}

			database.setHostName(qEnvironmentVariable("TEST_PG_HOST"));
			database.setPort(qEnvironmentVariableIntValue("TEST_PG_PORT") > 0 ? qEnvironmentVariableIntValue("TEST_PG_PORT") : 5432);
			database.setUserName(qEnvironmentVariable("TEST_PG_USER", QStringLiteral("postgres")));
			database.setPassword(qEnvironmentVariable("TEST_PG_PASSWORD"));
			database.setDatabaseName(databaseName);
		}

		if (!database.open()){
			errorMessage = database.lastError().text();

			return false;
		}

		return true;
	}

	void Close()
	{
		{
			QSqlDatabase database = QSqlDatabase::database(m_connectionName, false);
			database.close();
		}

		QSqlDatabase::removeDatabase(m_connectionName);
	}

	// reimplemented (imtdb::IDatabaseEngine)
	virtual bool BeginTransaction() const override
	{
		return QSqlDatabase::database(m_connectionName).transaction();
	}

	virtual bool FinishTransaction() const override
	{
		return QSqlDatabase::database(m_connectionName).commit();
	}

	virtual bool CancelTransaction() const override
	{
		return QSqlDatabase::database(m_connectionName).rollback();
	}

	virtual QByteArray GetDatabaseDriverId() const override
	{
		return m_driverId;
	}

	virtual QSqlQuery ExecSqlQuery(const QByteArray& queryString, QSqlError* sqlError = nullptr, bool isForwardOnly = false) const override
	{
		return ExecSqlQuery(queryString, QVariantMap(), sqlError, isForwardOnly);
	}

	virtual QSqlQuery ExecSqlQuery(const QByteArray& queryString, const QVariantMap& bindValues, QSqlError* sqlError = nullptr, bool isForwardOnly = false) const override
	{
		QSqlQuery query(QSqlDatabase::database(m_connectionName));
		query.setForwardOnly(isForwardOnly);
		if (bindValues.isEmpty()){
			query.exec(QString::fromUtf8(queryString));
		}
		else if (query.prepare(QString::fromUtf8(queryString))){
			for (auto iter = bindValues.constBegin(); iter != bindValues.constEnd(); ++iter){
				query.bindValue(iter.key(), iter.value());
			}

			query.exec();
		}

		if (sqlError != nullptr){
			*sqlError = query.lastError();
		}

		return query;
	}

	virtual QSqlQuery ExecSqlQueryFromFile(const QString& filePath, QSqlError* sqlError = nullptr, bool isForwardOnly = false) const override
	{
		return ExecSqlQueryFromFile(filePath, QVariantMap(), sqlError, isForwardOnly);
	}

	virtual QSqlQuery ExecSqlQueryFromFile(const QString& filePath, const QVariantMap& bindValues, QSqlError* sqlError = nullptr, bool isForwardOnly = false) const override
	{
		QFile file(filePath);
		file.open(QFile::ReadOnly);

		return ExecSqlQuery(file.readAll(), bindValues, sqlError, isForwardOnly);
	}

private:
	QByteArray m_driverId;
	QString m_connectionName;
};


/**
	The document delegate of a collection "Devices", telling its selection of the received documents.
*/
class CTestDocumentDelegateComp: public imtdb::CSqlDatabaseDocumentDelegateComp
{
public:
	typedef imtdb::CSqlDatabaseDocumentDelegateComp BaseClass;

	I_BEGIN_COMPONENT(CTestDocumentDelegateComp);
	I_END_COMPONENT;

	QString GetReceivedDocumentsFilter(const imtauth::ITenantFilterParam& tenantFilter) const
	{
		return CreateTenantFilterQuery(tenantFilter);
	}

	void CreateBindingTable() const
	{
		EnsureTenantBindingTableExists();
	}

	bool CreateLastConnectionsTable()
	{
		return ExecuteTableScript(QByteArrayLiteral(":/SQL/SQLite/CreateUserLastConnectionsTable.sql"), QStringLiteral("UserLastConnections"));
	}
};


class CTestSqlCollectionComp: public imtdb::CSqlDatabaseObjectCollectionComp
{
public:
	typedef imtdb::CSqlDatabaseObjectCollectionComp BaseClass;

	I_BEGIN_COMPONENT(CTestSqlCollectionComp);
	I_END_COMPONENT;

	using imtdb::CSqlDatabaseObjectCollectionComp::ExecuteTransaction;
};


const QByteArray s_tenantId = QByteArrayLiteral("tenant-target");
const QByteArray s_ownerId = QByteArrayLiteral("tenant-owner");
const QByteArray s_otherOwnerId = QByteArrayLiteral("tenant-other");
const QByteArray s_contractId = QByteArrayLiteral("contract-1");
const QByteArray s_otherContractId = QByteArrayLiteral("contract-2");

// The table of the shares after the migration of a product (ImagingTools/ImtCore#1224)
const char* s_migratedTableScript =
			R"(CREATE TABLE "DocumentShares" ("Id" TEXT PRIMARY KEY, "CollectionId" TEXT NOT NULL, "EntityId" TEXT NOT NULL, "EntityName" TEXT, )"
			R"("OwnerTenantId" TEXT NOT NULL, "OwnerTenantName" TEXT, "TargetTenantId" TEXT NOT NULL, "TargetTenantName" TEXT, )"
			R"("TargetGroupIds" TEXT NOT NULL DEFAULT '', "DistributionMode" INTEGER NOT NULL DEFAULT 1, "ContractId" TEXT, )"
			R"("AccessLevel" INTEGER NOT NULL, "Status" INTEGER NOT NULL, "ValidUntil" %1, "Message" TEXT, "CreatedByUserId" TEXT, )"
			R"("CreatedAt" %1 NOT NULL, "UpdatedAt" %1))";
const char* s_migratedIndexScript =
			R"(CREATE UNIQUE INDEX "UX_DocumentShares_Entity_Target_Contract" ON "DocumentShares" ("EntityId", "TargetTenantId", COALESCE("ContractId", '')))";


struct ShareRow
{
	QByteArray entityId;
	QByteArray ownerTenantId = s_ownerId;
	QByteArray targetTenantId = s_tenantId;
	QByteArray contractId = s_contractId;
	imtauth::IDocumentShareInfo::DistributionMode distributionMode = imtauth::IDocumentShareInfo::DDM_ALL_MEMBERS;
	QString targetGroupIds;
	imtauth::IDocumentShareInfo::AccessLevel accessLevel = imtauth::IDocumentShareInfo::DAL_VIEW;
	imtauth::IDocumentShareInfo::ShareStatus status = imtauth::IDocumentShareInfo::DSS_ACTIVE;
	QString validUntil;
};


struct CFixture
{
	icomp::TSimSharedComponentPtr<CSqliteMemoryEngineComp> engine;
	icomp::TSimSharedComponentPtr<CTestDocumentDelegateComp> delegate;
	icomp::TSimSharedComponentPtr<imtdb::CPostgresXPathExtractorComp> postgresExtractor;
	icomp::TSimSharedComponentPtr<imtdb::CSqliteXPathExtractorComp> sqliteExtractor;
};


CFixture* s_fixturePtr = nullptr;
CSqliteMemoryEngineComp* s_enginePtr = nullptr;
CTestDocumentDelegateComp* s_delegatePtr = nullptr;


bool Exec(const QString& statement, QSqlError* errorPtr = nullptr)
{
	QSqlError sqlError;
	s_enginePtr->ExecSqlQuery(statement.toUtf8(), &sqlError);
	if (errorPtr != nullptr){
		*errorPtr = sqlError;
	}

	if (sqlError.type() != QSqlError::NoError && errorPtr == nullptr){
		qWarning() << statement << sqlError.text();
	}

	return sqlError.type() == QSqlError::NoError;
}


QVariant NullableText(const QByteArray& value)
{
	return value.isEmpty() ? QVariant(QMetaType(QMetaType::QString)) : QVariant(QString::fromUtf8(value));
}


bool InsertShare(const ShareRow& row)
{
	QVariantMap values;
	values.insert(":Id", QUuid::createUuid().toString(QUuid::WithoutBraces));
	values.insert(":EntityId", QString::fromUtf8(row.entityId));
	values.insert(":OwnerTenantId", QString::fromUtf8(row.ownerTenantId));
	values.insert(":TargetTenantId", QString::fromUtf8(row.targetTenantId));
	values.insert(":TargetGroupIds", row.targetGroupIds.isEmpty() ? QStringLiteral("") : row.targetGroupIds);
	values.insert(":DistributionMode", int(row.distributionMode));
	values.insert(":ContractId", NullableText(row.contractId));
	values.insert(":AccessLevel", int(row.accessLevel));
	values.insert(":Status", int(row.status));
	values.insert(":ValidUntil", row.validUntil.isEmpty() ? QVariant(QMetaType(QMetaType::QDateTime)) : QVariant(QDateTime::fromString(row.validUntil, Qt::ISODateWithMs)));
	values.insert(":CreatedAt", QDateTime::currentDateTimeUtc());

	const QString statement = QStringLiteral(
				R"(INSERT INTO "DocumentShares" ("Id", "CollectionId", "EntityId", "OwnerTenantId", "TargetTenantId", "TargetGroupIds", "DistributionMode", "ContractId", )"
				R"("AccessLevel", "Status", "ValidUntil", "CreatedAt") VALUES (:Id, 'Devices', :EntityId, :OwnerTenantId, :TargetTenantId, :TargetGroupIds, :DistributionMode, )"
				R"(:ContractId, :AccessLevel, :Status, :ValidUntil, :CreatedAt))");

	QSqlError sqlError;
	s_enginePtr->ExecSqlQuery(statement.toUtf8(), values, &sqlError);

	return sqlError.type() == QSqlError::NoError;
}


bool IsSqlite()
{
	return s_enginePtr->GetDatabaseDriverId() == "QSQLITE";
}


// The tables of a previous test of the same database go first; the delegate may have made the table of an earlier version
bool CreateMigratedTable()
{
	const QString timeType = IsSqlite() ? QStringLiteral("TEXT") : QStringLiteral("TIMESTAMP WITHOUT TIME ZONE");

	return Exec(QStringLiteral(R"(DROP TABLE IF EXISTS "DocumentShares")"))
				&& Exec(QString::fromUtf8(s_migratedTableScript).arg(timeType))
				&& Exec(QString::fromUtf8(s_migratedIndexScript));
}


QStringList SelectStrings(const QString& statement)
{
	QStringList retVal;

	QSqlError sqlError;
	QSqlQuery query = s_enginePtr->ExecSqlQuery(statement.toUtf8(), &sqlError);
	if (sqlError.type() != QSqlError::NoError){
		qWarning() << statement << sqlError.text();

		return {QStringLiteral("<error>")};
	}

	while (query.next()){
		retVal << query.value(0).toString();
	}

	retVal.sort();

	return retVal;
}


// A document table with the rows "Id:DocumentId:State:RevisionNumber", an empty state is NULL; the time stamp is the ID
bool CreateDocumentTable(const QString& tableName, const QStringList& rows)
{
	const QString jsonType = IsSqlite() ? QStringLiteral("TEXT") : QStringLiteral("JSONB");
	if (!Exec(QStringLiteral(R"(DROP TABLE IF EXISTS "%1")").arg(tableName))
				|| !Exec(QStringLiteral(R"(CREATE TABLE "%1" ("Id" TEXT NOT NULL, "DocumentId" TEXT NOT NULL, "State" TEXT, "TimeStamp" TEXT, "RevisionInfo" %2))")
							.arg(tableName, jsonType)))
	{
		return false;
	}

	for (const QString& row : rows){
		const QStringList values = row.split(':');
		const QString state = values[2].isEmpty() ? QStringLiteral("NULL") : QStringLiteral("'%1'").arg(values[2]);
		if (!Exec(QStringLiteral(R"(INSERT INTO "%1" VALUES ('%2', '%3', %4, '%2', '{"RevisionNumber": %5}'))")
					.arg(tableName, values[0], values[1], state, values[3])))
		{
			return false;
		}
	}

	return true;
}


// The rows of a document table as "Id:State"
QStringList SelectDocumentRows(const QString& tableName)
{
	return SelectStrings(QStringLiteral(R"(SELECT "Id" || ':' || COALESCE("State", 'NULL') FROM "%1")").arg(tableName));
}


QStringList SelectTableIndexes(const QString& tableName)
{
	return SelectStrings(IsSqlite()
				? QStringLiteral("SELECT name FROM sqlite_master WHERE type = 'index' AND tbl_name = '%1'").arg(tableName)
				: QStringLiteral("SELECT indexname FROM pg_indexes WHERE schemaname = 'public' AND tablename = '%1'").arg(tableName));
}


QStringList SelectDevices(const imtauth::ITenantFilterParam& tenantFilter)
{
	const QString filter = s_delegatePtr->GetReceivedDocumentsFilter(tenantFilter);

	return SelectStrings(QStringLiteral(R"(SELECT root."DocumentId" FROM "Devices" root WHERE %1)").arg(filter));
}


// The documents in force, each bound to the organization given for it, in a table with the columns a list selects
bool AddBoundDevices(const QHash<QString, QByteArray>& tenantIds)
{
	const QString jsonType = IsSqlite() ? QStringLiteral("TEXT") : QStringLiteral("JSONB");

	s_delegatePtr->CreateBindingTable();
	if (!Exec(QStringLiteral(R"(DELETE FROM "TenantEntityBindings")"))
				|| !Exec(QStringLiteral(R"(DROP TABLE IF EXISTS "Devices")"))
				|| !Exec(QStringLiteral(R"(CREATE TABLE "Devices" ("DocumentId" TEXT NOT NULL, "State" TEXT NOT NULL, "TimeStamp" TEXT, "RevisionInfo" %1))").arg(jsonType)))
	{
		return false;
	}

	for (auto iter = tenantIds.constBegin(); iter != tenantIds.constEnd(); ++iter){
		if (!Exec(QStringLiteral(R"(INSERT INTO "Devices" ("DocumentId", "State") VALUES ('%1', 'Active'))").arg(iter.key()))){
			return false;
		}

		QVariantMap values;
		values.insert(QStringLiteral(":Id"), QUuid::createUuid().toString(QUuid::WithoutBraces));
		values.insert(QStringLiteral(":TenantId"), QString::fromUtf8(iter.value()));
		values.insert(QStringLiteral(":TenantType"), static_cast<int>(imtbase::TT_ORGANIZATION));
		values.insert(QStringLiteral(":EntityId"), iter.key());
		values.insert(QStringLiteral(":CreatedAt"), QDateTime::currentDateTimeUtc());

		QSqlError sqlError;
		s_enginePtr->ExecSqlQuery(
					QByteArrayLiteral(
								R"(INSERT INTO "TenantEntityBindings" ("Id", "TenantId", "TenantType", "EntityType", "EntityId", "CreatedAt") )"
								R"(VALUES (:Id, :TenantId, :TenantType, 'Devices', :EntityId, :CreatedAt))"),
					values,
					&sqlError);
		if (sqlError.type() != QSqlError::NoError){
			qWarning() << sqlError.text();

			return false;
		}
	}

	return true;
}


// Run the removal of the set that the delegate makes of the parameters; false if it makes none or the database fails it
bool RemoveDeviceSet(const iprm::IParamsSet& selectionParams)
{
	imtbase::CObjectCollection collection;
	const QByteArray query = s_delegatePtr->CreateDeleteObjectSetQuery(collection, &selectionParams, nullptr);
	if (query.isEmpty() || !s_enginePtr->BeginTransaction()){
		return false;
	}

	const QStringList statements = imtdb::SplitSqlStatements(QString::fromUtf8(query));
	for (const QString& statement : statements){
		if (!statement.trimmed().isEmpty() && !Exec(statement)){
			s_enginePtr->CancelTransaction();

			return false;
		}
	}

	return s_enginePtr->FinishTransaction();
}


// The IDs that the delegate selects with the parameters, as a collection reads them; "<none>" if it makes no selection
QStringList SelectDeviceIds(const iprm::IParamsSet& selectionParams)
{
	const QByteArray query = s_delegatePtr->GetSelectionQuery(QByteArray(), 0, -1, &selectionParams);
	if (query.isEmpty()){
		return {QStringLiteral("<none>")};
	}

	QSqlError sqlError;
	QSqlQuery sqlQuery = s_enginePtr->ExecSqlQuery(query, &sqlError);
	if (sqlError.type() != QSqlError::NoError){
		qWarning() << query << sqlError.text();

		return {QStringLiteral("<error>")};
	}

	QStringList retVal;
	while (sqlQuery.next()){
		retVal << sqlQuery.value(QStringLiteral("DocumentId")).toString();
	}

	retVal.sort();

	return retVal;
}


// The parameter that the collection controller adds to the selection of the documents it removes as a set
imtcol::CDocumentCollectionFilter RemovalOperation()
{
	imtcol::CDocumentCollectionFilter retVal;
	retVal.AddDocumentState(imtcol::IDocumentCollectionFilter::DS_ACTIVE);

	return retVal;
}


// The filter that the collection controller gives the removal of a set by an organization
imtauth::CTenantFilterParam RemovalFilter()
{
	imtauth::CTenantFilterParam retVal;
	retVal.SetTenantId(s_tenantId);
	retVal.SetSharingScope(imtauth::SS_ACCESSIBLE);
	retVal.SetMinimumAccessLevel(imtauth::IDocumentShareInfo::DAL_OWNER);

	return retVal;
}


imtauth::CTenantFilterParam IncomingFilter(const QByteArrayList& shareKeys)
{
	imtauth::CTenantFilterParam retVal;
	retVal.SetTenantId(s_tenantId);
	retVal.SetSharingScope(imtauth::SS_INCOMING);
	retVal.SetEffectiveShareKeys(shareKeys, true);

	return retVal;
}


} // anonymous namespace


void CDocumentShareSqlTest::initTestCase_data()
{
	QTest::addColumn<QString>("driverId");

	QTest::newRow("SQLite") << QStringLiteral("QSQLITE");
	QTest::newRow("PostgreSQL") << QStringLiteral("QPSQL");
}


void CDocumentShareSqlTest::init()
{
	QFETCH_GLOBAL(QString, driverId);
	if (driverId == QStringLiteral("QPSQL") && qEnvironmentVariableIsEmpty("TEST_PG_HOST")){
		QSKIP("TEST_PG_HOST is not set");
	}

	s_fixturePtr = new CFixture;

	s_fixturePtr->engine->InitComponent();
	s_enginePtr = &s_fixturePtr->engine.GetImpl();

	QString errorMessage;
	QVERIFY2(s_enginePtr->Open(driverId, errorMessage), qPrintable(errorMessage));

	s_fixturePtr->postgresExtractor->InitComponent();
	s_fixturePtr->sqliteExtractor->InitComponent();

	s_fixturePtr->delegate->SetRef("DatabaseEngine", s_fixturePtr->engine);
	if (driverId == QStringLiteral("QSQLITE")){
		s_fixturePtr->delegate->SetRef("SqlJsonXPathExtractor", s_fixturePtr->sqliteExtractor);
	}
	else{
		s_fixturePtr->delegate->SetRef("SqlJsonXPathExtractor", s_fixturePtr->postgresExtractor);
	}
	s_fixturePtr->delegate->SetIdAttr("TableName", "Devices");
	s_fixturePtr->delegate->SetIdAttr("ObjectIdColumn", "Id");
	s_fixturePtr->delegate->SetIdAttr("ObjectTypeIdColumn", "TypeId");
	s_fixturePtr->delegate->SetBoolAttr("UseTenantEntityBindings", true);
	s_fixturePtr->delegate->SetBoolAttr("UseDataMetaInfo", false);
	s_fixturePtr->delegate->SetBoolAttr("SerializeHeader", true);
	s_fixturePtr->delegate->InitComponent();
	s_delegatePtr = &s_fixturePtr->delegate.GetImpl();

	QVERIFY(CreateMigratedTable());
}


void CDocumentShareSqlTest::cleanup()
{
	if (s_fixturePtr == nullptr){
		return;
	}

	s_enginePtr->Close();

	delete s_fixturePtr;
	s_fixturePtr = nullptr;
	s_enginePtr = nullptr;
	s_delegatePtr = nullptr;
}


void CDocumentShareSqlTest::testLastConnectionsMigration()
{
	if (!IsSqlite()){
		QSKIP("SQLite migration");
	}

	QVERIFY(Exec(QStringLiteral(R"(CREATE TABLE "UserConnections" ("Id" TEXT))")));
	QVERIFY(s_delegatePtr->CreateLastConnectionsTable());
	QCOMPARE(SelectStrings(QStringLiteral("SELECT name FROM sqlite_master WHERE type = 'table' AND name IN ('UserConnections', 'UserLastConnections')")),
				QStringList({QStringLiteral("UserLastConnections")}));
	QVERIFY(s_delegatePtr->CreateLastConnectionsTable());
}


void CDocumentShareSqlTest::testDocumentWriteConflicts()
{
	const QString query = QStringLiteral(
				R"(UPDATE public."Users" SET "State" = 'InActive'; INSERT INTO public."Users" ("DocumentId") VALUES ('one'); )"
				R"(UPDATE public."UserGroups" SET "State" = 'InActive'; INSERT INTO public."UserGroups" ("DocumentId") VALUES ('two');)");
	for (const QString& tableName : {QStringLiteral("Users"), QStringLiteral("UserGroups")}){
		for (const QString& indexName : {imtdb::DocumentTableIndexes::GetActiveIndexName(tableName),
										imtdb::DocumentTableIndexes::GetRevisionIndexName(tableName)}){
			const QSqlError error(QString(), QStringLiteral("duplicate key violates unique constraint \"%1\"").arg(indexName),
									QSqlError::StatementError, QStringLiteral("23505"));
			QCOMPARE(imtdb::DocumentTableIndexes::GetWriteConflictTable(error, query), tableName);
		}

		const QSqlError sqliteError(QString(), QStringLiteral("UNIQUE constraint failed: %1.DocumentId").arg(tableName),
									QSqlError::StatementError, QStringLiteral("19"));
		QCOMPARE(imtdb::DocumentTableIndexes::GetWriteConflictTable(sqliteError, query), tableName);
		QCOMPARE(imtdb::DocumentTableIndexes::GetWriteConflictTable(sqliteError,
					QStringLiteral(" /* comment; */ -- comment\nINSERT INTO \"%1\" VALUES (1)").arg(tableName)), tableName);
	}

	const QSqlError unrelatedError(QString(), QStringLiteral("duplicate key violates unique constraint \"UsersLoginKey\""),
									QSqlError::StatementError, QStringLiteral("23505"));
	QVERIFY(imtdb::DocumentTableIndexes::GetWriteConflictTable(unrelatedError, query).isEmpty());
	const QSqlError otherTableError(QString(), QStringLiteral("UNIQUE constraint failed: Roles.DocumentId"),
									QSqlError::StatementError, QStringLiteral("19"));
	QVERIFY(imtdb::DocumentTableIndexes::GetWriteConflictTable(otherTableError, query).isEmpty());
	const QString longTableName(60, QChar('X'));
	const QString longIndexName = imtdb::DocumentTableIndexes::GetActiveIndexName(longTableName);
	const QSqlError longIndexError(QString(), QStringLiteral("duplicate key violates unique constraint \"%1\"").arg(longIndexName),
									QSqlError::StatementError, QStringLiteral("23505"));
	QCOMPARE(imtdb::DocumentTableIndexes::GetWriteConflictTable(longIndexError, QStringLiteral("INSERT INTO \"%1\" VALUES (1)").arg(longTableName)), longTableName);

	if (IsSqlite()){
		QVERIFY(Exec(QStringLiteral(R"(CREATE TABLE "UserGroups" ("DocumentId" TEXT, "State" TEXT))")));
		QVERIFY(Exec(QStringLiteral(R"(CREATE UNIQUE INDEX "UserGroupsActiveDocumentUniqueIndex" ON "UserGroups" ("DocumentId") WHERE "State" = 'Active')")));
		QVERIFY(Exec(QStringLiteral(R"(INSERT INTO "UserGroups" VALUES ('one', 'Active'))")));
		QSqlError error;
		QVERIFY(!Exec(QStringLiteral(R"(INSERT INTO "UserGroups" VALUES ('one', 'Active'))"), &error));
		QCOMPARE(imtdb::DocumentTableIndexes::GetWriteConflictTable(error, query), QStringLiteral("UserGroups"));
	}
}


void CDocumentShareSqlTest::testCrossTableTransactionConflicts()
{
	if (!IsSqlite()){
		QSKIP("SQLite transaction test");
	}

	for (const QString& tableName : {QStringLiteral("Users"), QStringLiteral("UserGroups")}){
		QVERIFY(Exec(QStringLiteral(R"(CREATE TABLE "%1" ("DocumentId" TEXT, "State" TEXT))").arg(tableName)));
		QVERIFY(Exec(QStringLiteral(R"(CREATE UNIQUE INDEX "%1ActiveDocumentUniqueIndex" ON "%1" ("DocumentId") WHERE "State" = 'Active')").arg(tableName)));
		QVERIFY(Exec(QStringLiteral(R"(INSERT INTO "%1" VALUES ('one', 'Active'))").arg(tableName)));
	}

	for (const QString& tableName : {QStringLiteral("Users"), QStringLiteral("UserGroups")}){
		icomp::TSimSharedComponentPtr<CTestSqlCollectionComp> collection;
		collection->SetRef("DatabaseEngine", s_fixturePtr->engine);
		collection->SetRef("ObjectDelegate", s_fixturePtr->delegate);
		collection->InitComponent();

		const QString otherTable = tableName == QStringLiteral("Users") ? QStringLiteral("UserGroups") : QStringLiteral("Users");
		const QByteArray transaction = QStringLiteral(
					R"(UPDATE "%1" SET "State" = 'InActive'; /* other table */ INSERT INTO "%2" VALUES ('one', 'Active');)")
					.arg(otherTable, tableName).toUtf8();
		QVERIFY(!collection.GetImpl().ExecuteTransaction(transaction));
		QCOMPARE(collection.GetImpl().GetLastOperationStatus(), imtbase::IObjectCollection::OS_CONFLICT);
		QCOMPARE(SelectStrings(QStringLiteral(R"(SELECT "State" FROM "%1")").arg(otherTable)), QStringList({QStringLiteral("Active")}));
	}

	icomp::TSimSharedComponentPtr<CTestSqlCollectionComp> collection;
	collection->SetRef("DatabaseEngine", s_fixturePtr->engine);
	collection->SetRef("ObjectDelegate", s_fixturePtr->delegate);
	collection->InitComponent();
	QVariantMap values;
	values.insert(QStringLiteral(":id"), QStringLiteral("one"));
	QVERIFY(!collection.GetImpl().ExecuteTransaction(QByteArrayLiteral(R"(INSERT INTO "UserGroups" VALUES (:id, 'Active'))"), values));
	QCOMPARE(collection.GetImpl().GetLastOperationStatus(), imtbase::IObjectCollection::OS_CONFLICT);
}


void CDocumentShareSqlTest::testDocumentIndexes_RepairAndProtectTheTable()
{
	const QString tableName = QStringLiteral("DocumentRevisions");

	// Two current rows of "a"; a revision number twice in "b" (current and older), "c" (current and NULL state), "d" (both older)
	QVERIFY(CreateDocumentTable(tableName, {
				QStringLiteral("1:a:InActive:1"), QStringLiteral("2:a:Active:2"), QStringLiteral("3:a:Active:3"),
				QStringLiteral("4:b:Disabled:1"), QStringLiteral("5:b:InActive:1"),
				QStringLiteral("6:c:Active:1"), QStringLiteral("7:c::1"),
				QStringLiteral("8:d:InActive:1"), QStringLiteral("9:d:InActive:1")}));

	imtdb::DocumentTableIndexes::EnsureResult result;
	QString errorMessage;
	QVERIFY2(imtdb::DocumentTableIndexes::EnsureIndexes(*s_enginePtr, QByteArray(), tableName, IsSqlite(), result, errorMessage), qPrintable(errorMessage));
	QCOMPARE(result.createdIndexes, QStringList({imtdb::DocumentTableIndexes::GetActiveIndexName(tableName), imtdb::DocumentTableIndexes::GetRevisionIndexName(tableName)}));
	QCOMPARE(result.deactivatedRows, 1);
	QCOMPARE(result.removedRows, 3);
	QCOMPARE(SelectDocumentRows(tableName), QStringList({
				QStringLiteral("1:InActive"), QStringLiteral("2:InActive"), QStringLiteral("3:Active"),
				QStringLiteral("4:Disabled"), QStringLiteral("6:Active"), QStringLiteral("9:InActive")}));

	// A second Active row and a repeated revision number are refused
	QSqlError error;
	QVERIFY(!Exec(QStringLiteral(R"(INSERT INTO "%1" VALUES ('10', 'a', 'Active', '10', '{"RevisionNumber": 4}'))").arg(tableName), &error));
	QVERIFY(imtdb::DocumentTableIndexes::IsWriteConflict(error, tableName));
	QVERIFY(!Exec(QStringLiteral(R"(INSERT INTO "%1" VALUES ('10', 'a', 'InActive', '10', '{"RevisionNumber": 3}'))").arg(tableName), &error));
	QVERIFY(imtdb::DocumentTableIndexes::IsWriteConflict(error, tableName));
	QVERIFY(Exec(QStringLiteral(R"(INSERT INTO "%1" VALUES ('10', 'a', 'InActive', '10', '{"RevisionNumber": 4}'))").arg(tableName)));

	imtdb::DocumentTableIndexes::EnsureResult repeatResult;
	QVERIFY2(imtdb::DocumentTableIndexes::EnsureIndexes(*s_enginePtr, QByteArray(), tableName, IsSqlite(), repeatResult, errorMessage), qPrintable(errorMessage));
	QVERIFY(repeatResult.createdIndexes.isEmpty());
	QCOMPARE(repeatResult.deactivatedRows, 0);
	QCOMPARE(repeatResult.removedRows, 0);
}


void CDocumentShareSqlTest::testDocumentIndexes_RollBackTheRepairWhenTheIndexFails()
{
	const QString tableName = QStringLiteral("DocumentRevisions");
	const QString triggerName = QStringLiteral("DocumentRevisionsKeepStuck");

	// The repair of "stuck" is skipped by a trigger, so the index cannot be created after the repair of "free"
	QVERIFY(CreateDocumentTable(tableName, {
				QStringLiteral("1:free:Active:1"), QStringLiteral("2:free:Active:2"),
				QStringLiteral("3:stuck:Active:1"), QStringLiteral("4:stuck:Active:2")}));
	if (IsSqlite()){
		QVERIFY(Exec(QStringLiteral(R"(CREATE TRIGGER "%1" BEFORE UPDATE ON "%2" WHEN OLD."DocumentId" = 'stuck' BEGIN SELECT RAISE(IGNORE); END)")
					.arg(triggerName, tableName)));
	}
	else{
		QVERIFY(Exec(QStringLiteral(R"(CREATE OR REPLACE FUNCTION "%1"() RETURNS trigger AS $$ BEGIN IF OLD."DocumentId" = 'stuck' THEN RETURN NULL; END IF; RETURN NEW; END $$ LANGUAGE plpgsql)")
					.arg(triggerName)));
		QVERIFY(Exec(QStringLiteral(R"(CREATE TRIGGER "%1" BEFORE UPDATE ON "%2" FOR EACH ROW EXECUTE FUNCTION "%1"())").arg(triggerName, tableName)));
	}

	imtdb::DocumentTableIndexes::EnsureResult result;
	QString errorMessage;
	QVERIFY(!imtdb::DocumentTableIndexes::EnsureIndexes(*s_enginePtr, QByteArray(), tableName, IsSqlite(), result, errorMessage));
	QVERIFY(!errorMessage.isEmpty());
	QVERIFY(result.createdIndexes.isEmpty());
	QCOMPARE(result.deactivatedRows, 0);
	QCOMPARE(SelectDocumentRows(tableName), QStringList({
				QStringLiteral("1:Active"), QStringLiteral("2:Active"), QStringLiteral("3:Active"), QStringLiteral("4:Active")}));
	QVERIFY(SelectTableIndexes(tableName).isEmpty());

	QVERIFY(Exec(IsSqlite()
				? QStringLiteral(R"(DROP TRIGGER "%1")").arg(triggerName)
				: QStringLiteral(R"(DROP TRIGGER "%1" ON "%2")").arg(triggerName, tableName)));
	errorMessage.clear();
	QVERIFY2(imtdb::DocumentTableIndexes::EnsureIndexes(*s_enginePtr, QByteArray(), tableName, IsSqlite(), result, errorMessage), qPrintable(errorMessage));
	QCOMPARE(result.createdIndexes.size(), 2);
	QCOMPARE(result.deactivatedRows, 2);
	QCOMPARE(SelectDocumentRows(tableName), QStringList({
				QStringLiteral("1:InActive"), QStringLiteral("2:Active"), QStringLiteral("3:InActive"), QStringLiteral("4:Active")}));
}


void CDocumentShareSqlTest::testDocumentIndexes_LongTableName()
{
	QCOMPARE(imtdb::DocumentTableIndexes::GetActiveIndexName(QStringLiteral("Users")), QStringLiteral("UsersActiveDocumentUniqueIndex"));
	QCOMPARE(imtdb::DocumentTableIndexes::GetRevisionIndexName(QStringLiteral("Users")), QStringLiteral("UsersDocumentRevisionUniqueIndex"));

	// The longest name PostgreSQL keeps; the index names cut to it would be the name of the table
	const QString tableName(63, QChar('L'));
	const QString activeIndexName = imtdb::DocumentTableIndexes::GetActiveIndexName(tableName);
	const QString revisionIndexName = imtdb::DocumentTableIndexes::GetRevisionIndexName(tableName);
	QVERIFY(activeIndexName != revisionIndexName);
	for (const QString& indexName : {activeIndexName, revisionIndexName}){
		QVERIFY(indexName != tableName);
		QVERIFY(indexName.toUtf8().size() <= 63);
	}

	QVERIFY(CreateDocumentTable(tableName, {QStringLiteral("1:a:Active:1"), QStringLiteral("2:a:Active:2")}));

	imtdb::DocumentTableIndexes::EnsureResult result;
	QString errorMessage;
	QVERIFY2(imtdb::DocumentTableIndexes::EnsureIndexes(*s_enginePtr, QByteArray(), tableName, IsSqlite(), result, errorMessage), qPrintable(errorMessage));
	QCOMPARE(result.createdIndexes, QStringList({activeIndexName, revisionIndexName}));
	QCOMPARE(result.deactivatedRows, 1);

	QStringList indexNames = {activeIndexName, revisionIndexName};
	indexNames.sort();
	QCOMPARE(SelectTableIndexes(tableName), indexNames);

	const QString insertQuery = QStringLiteral(R"(INSERT INTO "%1" VALUES ('3', 'a', 'InActive', '3', '{"RevisionNumber": 2}'))").arg(tableName);
	QSqlError error;
	QVERIFY(!Exec(insertQuery, &error));
	QCOMPARE(imtdb::DocumentTableIndexes::GetWriteConflictTable(error, insertQuery), tableName);
	QVERIFY(!Exec(QStringLiteral(R"(INSERT INTO "%1" VALUES ('3', 'a', 'Active', '3', '{"RevisionNumber": 3}'))").arg(tableName), &error));
	QVERIFY(imtdb::DocumentTableIndexes::IsWriteConflict(error, tableName));

	imtdb::DocumentTableIndexes::EnsureResult repeatResult;
	QVERIFY2(imtdb::DocumentTableIndexes::EnsureIndexes(*s_enginePtr, QByteArray(), tableName, IsSqlite(), repeatResult, errorMessage), qPrintable(errorMessage));
	QVERIFY(repeatResult.createdIndexes.isEmpty());
}


void CDocumentShareSqlTest::testTable_OneShareUnderEachContract()
{
	ShareRow row;
	row.entityId = "device-1";
	QVERIFY(InsertShare(row));

	row.contractId = s_otherContractId;
	QVERIFY(InsertShare(row));

	// One share of a document with an organization per contract, and one made before the contracts
	QVERIFY(!InsertShare(row));
	row.contractId.clear();
	QVERIFY(InsertShare(row));
	QVERIFY(!InsertShare(row));

	QCOMPARE(SelectStrings(QStringLiteral(R"(SELECT COUNT(*) FROM "DocumentShares")")), QStringList({QStringLiteral("3")}));
}


void CDocumentShareSqlTest::testIncomingFilter_SelectsTheSharesOfTheContractsInForce()
{
	QVERIFY(AddBoundDevices({
				{"device-1", s_ownerId},
				{"device-2", s_ownerId},
				{"device-3", s_otherOwnerId},
				{"device-4", s_ownerId},
				{"device-5", s_ownerId},
				{"device-6", s_ownerId}}));

	ShareRow row;
	row.entityId = "device-1";
	QVERIFY(InsertShare(row));

	// The same organization under a contract not in force, another organization under the same contract,
	// a share for another organization and one made before the contracts
	row.entityId = "device-2";
	row.contractId = s_otherContractId;
	QVERIFY(InsertShare(row));

	row.entityId = "device-3";
	row.contractId = s_contractId;
	row.ownerTenantId = s_otherOwnerId;
	QVERIFY(InsertShare(row));

	row.entityId = "device-4";
	row.ownerTenantId = s_ownerId;
	row.targetTenantId = s_otherOwnerId;
	QVERIFY(InsertShare(row));

	row.entityId = "device-5";
	row.targetTenantId = s_tenantId;
	row.contractId.clear();
	QVERIFY(InsertShare(row));

	// Shared under two contracts, one of them in force
	row.entityId = "device-6";
	row.contractId = s_otherContractId;
	QVERIFY(InsertShare(row));
	row.contractId = s_contractId;
	QVERIFY(InsertShare(row));

	QCOMPARE(SelectDevices(IncomingFilter({imtauth::MakeShareKey(s_ownerId, s_contractId)})), QStringList({"device-1", "device-6"}));
	QCOMPARE(SelectDevices(IncomingFilter({imtauth::MakeShareKey(s_ownerId, s_contractId), imtauth::MakeShareKey(s_ownerId, s_otherContractId)})),
				QStringList({"device-1", "device-2", "device-6"}));

	// No contract in force: nothing is received
	QCOMPARE(SelectDevices(IncomingFilter({})), QStringList());
}


void CDocumentShareSqlTest::testIncomingFilter_FollowsTheDistribution()
{
	QVERIFY(AddBoundDevices({
				{"device-1", s_ownerId},
				{"device-2", s_ownerId},
				{"device-3", s_ownerId},
				{"device-4", s_ownerId}}));

	ShareRow row;
	row.entityId = "device-1";
	QVERIFY(InsertShare(row));

	row.entityId = "device-2";
	row.distributionMode = imtauth::IDocumentShareInfo::DDM_GROUPS;
	row.targetGroupIds = QStringLiteral(",group-1,");
	QVERIFY(InsertShare(row));

	row.entityId = "device-3";
	row.targetGroupIds = QStringLiteral(",group-2,");
	QVERIFY(InsertShare(row));

	row.entityId = "device-4";
	row.distributionMode = imtauth::IDocumentShareInfo::DDM_UNDISTRIBUTED;
	row.targetGroupIds.clear();
	QVERIFY(InsertShare(row));

	imtauth::CTenantFilterParam filter = IncomingFilter({imtauth::MakeShareKey(s_ownerId, s_contractId)});

	// The owner of the organization and the superuser see every received document
	QCOMPARE(SelectDevices(filter), QStringList({"device-1", "device-2", "device-3", "device-4"}));

	// A member of the first group; a member of no group
	filter.SetUserGroupIds({"group-1"}, true);
	QCOMPARE(SelectDevices(filter), QStringList({"device-1", "device-2"}));
	filter.SetUserGroupIds({}, true);
	QCOMPARE(SelectDevices(filter), QStringList({"device-1"}));

	// A member distributing the received documents sees the ones not distributed yet
	filter.SetUserGroupIds({"group-1"}, true);
	filter.SetShareDistributor(true);
	QCOMPARE(SelectDevices(filter), QStringList({"device-1", "device-2", "device-4"}));
}


void CDocumentShareSqlTest::testIncomingFilter_FollowsTheDecisionForTheContract()
{
	QVERIFY(AddBoundDevices({
				{"device-1", s_ownerId},
				{"device-2", s_ownerId},
				{"device-3", s_ownerId}}));

	// Two contracts in force; the shares follow the decision of the organization for their contract, one decided for itself
	ShareRow row;
	row.entityId = "device-1";
	row.distributionMode = imtauth::IDocumentShareInfo::DDM_CONTRACT_DEFAULT;
	QVERIFY(InsertShare(row));

	row.entityId = "device-2";
	row.contractId = s_otherContractId;
	QVERIFY(InsertShare(row));

	row.entityId = "device-3";
	row.distributionMode = imtauth::IDocumentShareInfo::DDM_ALL_MEMBERS;
	QVERIFY(InsertShare(row));

	imtauth::CTenantFilterParam filter = IncomingFilter({imtauth::MakeShareKey(s_ownerId, s_contractId), imtauth::MakeShareKey(s_ownerId, s_otherContractId)});
	filter.SetUserGroupIds({"group-1"}, true);

	// The decisions let the user see the documents of the first contract only
	filter.SetDefaultDistributedShareKeys({imtauth::MakeShareKey(s_ownerId, s_contractId)});
	QCOMPARE(SelectDevices(filter), QStringList({"device-1", "device-3"}));

	filter.SetDefaultDistributedShareKeys({imtauth::MakeShareKey(s_ownerId, s_otherContractId)});
	QCOMPARE(SelectDevices(filter), QStringList({"device-2", "device-3"}));

	filter.SetDefaultDistributedShareKeys({});
	QCOMPARE(SelectDevices(filter), QStringList({"device-3"}));

	// Without the group restriction every received document is seen
	filter.SetUserGroupIds({}, false);
	QCOMPARE(SelectDevices(filter), QStringList({"device-1", "device-2", "device-3"}));
}


void CDocumentShareSqlTest::testIncomingFilter_SkipsDeclinedExpiredAndLowLevels()
{
	QVERIFY(AddBoundDevices({
				{"device-1", s_ownerId},
				{"device-2", s_ownerId},
				{"device-3", s_ownerId},
				{"device-4", s_ownerId}}));

	ShareRow row;
	row.entityId = "device-1";
	row.status = imtauth::IDocumentShareInfo::DSS_DECLINED;
	QVERIFY(InsertShare(row));

	row.entityId = "device-2";
	row.status = imtauth::IDocumentShareInfo::DSS_ACTIVE;
	row.validUntil = QStringLiteral("2020-01-01T00:00:00.000Z");
	QVERIFY(InsertShare(row));

	row.entityId = "device-3";
	row.validUntil = QStringLiteral("2099-01-01T00:00:00.000Z");
	QVERIFY(InsertShare(row));

	row.entityId = "device-4";
	row.validUntil.clear();
	row.accessLevel = imtauth::IDocumentShareInfo::DAL_EDIT;
	QVERIFY(InsertShare(row));

	imtauth::CTenantFilterParam filter = IncomingFilter({imtauth::MakeShareKey(s_ownerId, s_contractId)});
	QCOMPARE(SelectDevices(filter), QStringList({"device-3", "device-4"}));

	filter.SetMinimumAccessLevel(imtauth::IDocumentShareInfo::DAL_EDIT);
	QCOMPARE(SelectDevices(filter), QStringList({"device-4"}));
}


void CDocumentShareSqlTest::testIncomingFilter_ExcludesDocumentsMovedFromTheOwner()
{
	QVERIFY(AddBoundDevices({{"device-1", s_ownerId}, {"device-2", s_tenantId}}));

	ShareRow row;
	row.entityId = "device-1";
	QVERIFY(InsertShare(row));

	// This old share remains in the table after its document is moved to the receiving organization.
	row.entityId = "device-2";
	QVERIFY(InsertShare(row));

	const imtauth::CTenantFilterParam filter = IncomingFilter({imtauth::MakeShareKey(s_ownerId, s_contractId)});
	QCOMPARE(SelectDevices(filter), QStringList({"device-1"}));
}


/**
	A tenant filter alone stands for all documents of the organization. Their bindings and the shares they were given go
	with them; the documents of another organization keep theirs.
*/
void CDocumentShareSqlTest::testSetRemoval_TakesTheDocumentsOfTheOrganizationOnly()
{
	QVERIFY(AddBoundDevices({{"device-1", s_tenantId}, {"device-2", s_tenantId}, {"device-3", s_otherOwnerId}}));

	ShareRow row;
	row.entityId = "device-1";
	row.ownerTenantId = s_tenantId;
	row.targetTenantId = s_otherOwnerId;
	QVERIFY(InsertShare(row));

	row.entityId = "device-3";
	row.ownerTenantId = s_otherOwnerId;
	row.targetTenantId = s_ownerId;
	QVERIFY(InsertShare(row));

	imtauth::CTenantFilterParam tenantFilter = RemovalFilter();
	iprm::CParamsSet params;
	params.SetEditableParameter(QByteArrayLiteral("TenantFilter"), &tenantFilter);

	QVERIFY(RemoveDeviceSet(params));

	QCOMPARE(SelectStrings(QStringLiteral(R"(SELECT "DocumentId" FROM "Devices" WHERE "State" = 'Active')")), QStringList({"device-3"}));
	QCOMPARE(SelectStrings(QStringLiteral(R"(SELECT "EntityId" FROM "TenantEntityBindings")")), QStringList({"device-3"}));
	QCOMPARE(SelectStrings(QStringLiteral(R"(SELECT "EntityId" FROM "DocumentShares")")), QStringList({"device-3"}));
}


// The selection of the client takes only the documents of the organization out of those it lists
void CDocumentShareSqlTest::testSetRemoval_AppliesTheSelectionWithinTheOrganization()
{
	QVERIFY(AddBoundDevices({{"device-1", s_tenantId}, {"device-2", s_tenantId}, {"device-3", s_otherOwnerId}}));

	imtauth::CTenantFilterParam tenantFilter = RemovalFilter();
	imtcol::CObjectIdFilter objectIdFilter;
	objectIdFilter.SetObjectIds({"device-1", "device-3"});
	objectIdFilter.SetConditionType(imtcol::IObjectIdFilter::CT_IN);

	iprm::CParamsSet params;
	params.SetEditableParameter(QByteArrayLiteral("TenantFilter"), &tenantFilter);
	params.SetEditableParameter(imtcol::IObjectIdFilter::PARAM_ID, &objectIdFilter);

	QVERIFY(RemoveDeviceSet(params));

	QCOMPARE(SelectStrings(QStringLiteral(R"(SELECT "DocumentId" FROM "Devices" WHERE "State" = 'Active')")), QStringList({"device-2", "device-3"}));
	QCOMPARE(SelectStrings(QStringLiteral(R"(SELECT "EntityId" FROM "TenantEntityBindings")")), QStringList({"device-2", "device-3"}));
}


// The removal applies every filter of the selection of a list, also the document of a document filter
void CDocumentShareSqlTest::testSetRemoval_AppliesTheDocumentFilter()
{
	QVERIFY(AddBoundDevices({{"device-1", s_tenantId}, {"device-2", s_tenantId}}));

	imtauth::CTenantFilterParam tenantFilter = RemovalFilter();
	imtcol::CDocumentCollectionFilter documentFilter;
	documentFilter.SetDocumentId("device-2");

	iprm::CParamsSet params;
	params.SetEditableParameter(QByteArrayLiteral("TenantFilter"), &tenantFilter);
	params.SetEditableParameter(QByteArrayLiteral("DocumentFilter"), &documentFilter);

	QVERIFY(RemoveDeviceSet(params));

	QCOMPARE(SelectStrings(QStringLiteral(R"(SELECT "DocumentId" FROM "Devices" WHERE "State" = 'Active')")), QStringList({"device-1"}));
}


/**
	A filter of the client that makes no condition does not stand for all documents of the organization, also beside
	the tenant filter: a complex filter without conditions, and an ObjectIdFilter that excludes no IDs.
*/
void CDocumentShareSqlTest::testSetRemoval_RefusesFiltersWithoutConditions()
{
	QVERIFY(AddBoundDevices({{"device-1", s_tenantId}, {"device-2", s_tenantId}}));

	imtauth::CTenantFilterParam tenantFilter = RemovalFilter();
	imtbase::CComplexCollectionFilter complexFilter;
	imtcol::CObjectIdFilter objectIdFilter;
	objectIdFilter.SetConditionType(imtcol::IObjectIdFilter::CT_NOT_IN);

	iprm::CParamsSet complexFilterParams;
	complexFilterParams.SetEditableParameter(QByteArrayLiteral("TenantFilter"), &tenantFilter);
	complexFilterParams.SetEditableParameter(QByteArrayLiteral("ComplexFilter"), &complexFilter);
	QVERIFY(!RemoveDeviceSet(complexFilterParams));

	iprm::CParamsSet objectIdFilterParams;
	objectIdFilterParams.SetEditableParameter(QByteArrayLiteral("TenantFilter"), &tenantFilter);
	objectIdFilterParams.SetEditableParameter(imtcol::IObjectIdFilter::PARAM_ID, &objectIdFilter);
	QVERIFY(!RemoveDeviceSet(objectIdFilterParams));

	QCOMPARE(SelectStrings(QStringLiteral(R"(SELECT "DocumentId" FROM "Devices" WHERE "State" = 'Active')")), QStringList({"device-1", "device-2"}));
}


/**
	The collection controller removes the documents it checked, bound by their IDs on top of the selection: a document
	that the selection takes after the checks stays.
*/
void CDocumentShareSqlTest::testSetRemoval_TakesTheCheckedDocumentsOnly()
{
	QVERIFY(AddBoundDevices({{"device-1", s_tenantId}, {"device-2", s_tenantId}}));

	imtauth::CTenantFilterParam tenantFilter = RemovalFilter();
	imtcol::CDocumentCollectionFilter removalOperation = RemovalOperation();

	iprm::CParamsSet selectionParams;
	selectionParams.SetEditableParameter(QByteArrayLiteral("TenantFilter"), &tenantFilter);
	selectionParams.SetEditableParameter(imtcol::IDocumentCollectionFilter::SET_OPERATION_PARAM_ID, &removalOperation);

	imtcol::CObjectIdFilter checkedIdFilter;
	checkedIdFilter.SetObjectIds({"device-1"});

	iprm::CParamsSet removalParams;
	removalParams.SetSlaveSet(&selectionParams);
	removalParams.SetEditableParameter(imtcol::IObjectIdFilter::PARAM_ID, &checkedIdFilter);

	QVERIFY(RemoveDeviceSet(removalParams));

	QCOMPARE(SelectStrings(QStringLiteral(R"(SELECT "DocumentId" FROM "Devices" WHERE "State" = 'Active')")), QStringList({"device-2"}));
	QCOMPARE(SelectStrings(QStringLiteral(R"(SELECT "EntityId" FROM "TenantEntityBindings")")), QStringList({"device-2"}));
}


/**
	The removal of a set keeps the sharing scope of the list it was made from and takes the documents of the
	organization in it: the owner level of the removal does not drop the own documents.
*/
void CDocumentShareSqlTest::testSetRemoval_KeepsTheSharingScopeOfTheList()
{
	QVERIFY(AddBoundDevices({{"device-1", s_tenantId}, {"device-2", s_tenantId}, {"device-3", s_otherOwnerId}}));

	imtauth::CTenantFilterParam tenantFilter;
	tenantFilter.SetTenantId(s_tenantId);
	tenantFilter.SetSharingScope(imtauth::SS_OWN);
	tenantFilter.SetMinimumAccessLevel(imtauth::IDocumentShareInfo::DAL_OWNER);
	imtcol::CObjectIdFilter objectIdFilter;
	objectIdFilter.SetObjectIds({"device-1", "device-3"});

	iprm::CParamsSet params;
	params.SetEditableParameter(QByteArrayLiteral("TenantFilter"), &tenantFilter);
	params.SetEditableParameter(imtcol::IObjectIdFilter::PARAM_ID, &objectIdFilter);

	QVERIFY(RemoveDeviceSet(params));

	QCOMPARE(SelectStrings(QStringLiteral(R"(SELECT "DocumentId" FROM "Devices" WHERE "State" = 'Active')")), QStringList({"device-2", "device-3"}));
}


/**
	The documents checked before a removal are those the removal takes: the active documents of the organization out of
	the selection, also when the client asks for disabled documents.
*/
void CDocumentShareSqlTest::testSetSelection_GivesTheDocumentsTheRemovalTakes()
{
	QVERIFY(AddBoundDevices({{"device-1", s_tenantId}, {"device-2", s_tenantId}, {"device-3", s_otherOwnerId}}));

	imtauth::CTenantFilterParam tenantFilter = RemovalFilter();
	imtcol::CDocumentCollectionFilter removalOperation = RemovalOperation();
	imtcol::CDocumentCollectionFilter documentFilter;
	documentFilter.AddDocumentState(imtcol::IDocumentCollectionFilter::DS_DISABLED);
	imtcol::CObjectIdFilter objectIdFilter;
	objectIdFilter.SetObjectIds({"device-1", "device-3"});

	iprm::CParamsSet params;
	params.SetEditableParameter(QByteArrayLiteral("TenantFilter"), &tenantFilter);
	params.SetEditableParameter(imtcol::IDocumentCollectionFilter::SET_OPERATION_PARAM_ID, &removalOperation);
	params.SetEditableParameter(QByteArrayLiteral("DocumentFilter"), &documentFilter);
	params.SetEditableParameter(imtcol::IObjectIdFilter::PARAM_ID, &objectIdFilter);

	QCOMPARE(SelectDeviceIds(params), QStringList({"device-1"}));

	QVERIFY(RemoveDeviceSet(params));

	QCOMPARE(SelectStrings(QStringLiteral(R"(SELECT "DocumentId" FROM "Devices" WHERE "State" = 'Active')")), QStringList({"device-2", "device-3"}));
}


// A selection that the removal refuses gives no documents to check
void CDocumentShareSqlTest::testSetSelection_RefusesFiltersWithoutConditions()
{
	QVERIFY(AddBoundDevices({{"device-1", s_tenantId}, {"device-2", s_tenantId}}));

	imtauth::CTenantFilterParam tenantFilter = RemovalFilter();
	imtcol::CDocumentCollectionFilter removalOperation = RemovalOperation();
	imtbase::CComplexCollectionFilter complexFilter;

	iprm::CParamsSet params;
	params.SetEditableParameter(QByteArrayLiteral("TenantFilter"), &tenantFilter);
	params.SetEditableParameter(imtcol::IDocumentCollectionFilter::SET_OPERATION_PARAM_ID, &removalOperation);
	params.SetEditableParameter(QByteArrayLiteral("ComplexFilter"), &complexFilter);

	QCOMPARE(SelectDeviceIds(params), QStringList({"<none>"}));
}


// The parameter of the removal alone, a request for the whole collection, gives all active documents
void CDocumentShareSqlTest::testSetSelection_ParameterAloneGivesAllDocumentsOfTheState()
{
	QVERIFY(AddBoundDevices({{"device-1", s_tenantId}, {"device-2", s_otherOwnerId}, {"device-3", s_tenantId}}));
	QVERIFY(Exec(QStringLiteral(R"(UPDATE "Devices" SET "State" = 'Disabled' WHERE "DocumentId" = 'device-3')")));

	imtcol::CDocumentCollectionFilter removalOperation = RemovalOperation();

	iprm::CParamsSet params;
	params.SetEditableParameter(imtcol::IDocumentCollectionFilter::SET_OPERATION_PARAM_ID, &removalOperation);

	QCOMPARE(SelectDeviceIds(params), QStringList({"device-1", "device-2"}));
}


I_ADD_TEST(CDocumentShareSqlTest);
