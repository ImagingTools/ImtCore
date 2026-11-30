// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "CDocumentShareSqlTest.h"


// Qt includes
#include <QtCore/QFile>
#include <QtCore/QUuid>
#include <QtSql/QSqlDatabase>
#include <QtSql/QSqlError>
#include <QtSql/QSqlQuery>

// ACF includes
#include <icomp/TSimComponentWrap.h>
#include <icomp/TSimComponentsFactory.h>
#include <itest/CStandardTestExecutor.h>

// ImtCore includes
#include <imtauth/CTenantFilterParam.h>
#include <imtdb/CSqlDatabaseDocumentDelegateComp.h>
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
	Engine on an SQLite database in memory, one connection for the whole test.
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

	void Open()
	{
		m_connectionName = QUuid::createUuid().toString(QUuid::WithoutBraces);
		QSqlDatabase database = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), m_connectionName);
		database.setDatabaseName(QStringLiteral(":memory:"));
		database.open();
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
		return QByteArrayLiteral("QSQLITE");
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
};


const QByteArray s_tenantId = QByteArrayLiteral("tenant-target");
const QByteArray s_ownerId = QByteArrayLiteral("tenant-owner");
const QByteArray s_otherOwnerId = QByteArrayLiteral("tenant-other");
const QByteArray s_contractId = QByteArrayLiteral("contract-1");
const QByteArray s_otherContractId = QByteArrayLiteral("contract-2");

// The table of the shares as the versions before the contracts made it
const char* s_oldTableScript =
			R"(CREATE TABLE "DocumentShares" ("Id" TEXT PRIMARY KEY, "CollectionId" TEXT NOT NULL, "EntityId" TEXT NOT NULL, "EntityName" TEXT, )"
			R"("OwnerTenantId" TEXT NOT NULL, "OwnerTenantName" TEXT, "TargetTenantId" TEXT NOT NULL, "TargetTenantName" TEXT, )"
			R"("TargetGroupIds" TEXT NOT NULL DEFAULT '', "AccessLevel" INTEGER NOT NULL, "Status" INTEGER NOT NULL, "ValidUntil" TEXT, )"
			R"("Message" TEXT, "CreatedByUserId" TEXT, "CreatedAt" TEXT NOT NULL, "UpdatedAt" TEXT, UNIQUE ("EntityId", "TargetTenantId")))";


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


bool InsertShare(const ShareRow& row, bool isOldTable = false)
{
	QVariantMap values;
	values.insert(":Id", QUuid::createUuid().toString(QUuid::WithoutBraces));
	values.insert(":EntityId", QString::fromUtf8(row.entityId));
	values.insert(":OwnerTenantId", QString::fromUtf8(row.ownerTenantId));
	values.insert(":TargetTenantId", QString::fromUtf8(row.targetTenantId));
	values.insert(":TargetGroupIds", row.targetGroupIds.isEmpty() ? QStringLiteral("") : row.targetGroupIds);
	values.insert(":AccessLevel", int(row.accessLevel));
	values.insert(":Status", int(row.status));
	values.insert(":ValidUntil", row.validUntil.isEmpty() ? QVariant(QMetaType(QMetaType::QString)) : QVariant(row.validUntil));

	QString statement;
	if (isOldTable){
		statement = QStringLiteral(
					R"(INSERT INTO "DocumentShares" ("Id", "CollectionId", "EntityId", "OwnerTenantId", "TargetTenantId", "TargetGroupIds", "AccessLevel", "Status", "ValidUntil", "CreatedAt") )"
					R"(VALUES (:Id, 'Devices', :EntityId, :OwnerTenantId, :TargetTenantId, :TargetGroupIds, :AccessLevel, :Status, :ValidUntil, '2026-01-01T00:00:00.000Z'))");
	}
	else{
		values.insert(":ContractId", NullableText(row.contractId));
		values.insert(":DistributionMode", int(row.distributionMode));
		statement = QStringLiteral(
					R"(INSERT INTO "DocumentShares" ("Id", "CollectionId", "EntityId", "OwnerTenantId", "TargetTenantId", "TargetGroupIds", "DistributionMode", "ContractId", )"
					R"("AccessLevel", "Status", "ValidUntil", "CreatedAt") VALUES (:Id, 'Devices', :EntityId, :OwnerTenantId, :TargetTenantId, :TargetGroupIds, :DistributionMode, )"
					R"(:ContractId, :AccessLevel, :Status, :ValidUntil, '2026-01-01T00:00:00.000Z'))");
	}

	QSqlError sqlError;
	s_enginePtr->ExecSqlQuery(statement.toUtf8(), values, &sqlError);
	return sqlError.type() == QSqlError::NoError;
}



// The delegate makes the current table when it starts: a test of an earlier version replaces it
bool CreateOldTable()
{
	return Exec(QStringLiteral(R"(DROP TABLE IF EXISTS "DocumentShares")")) && Exec(QString::fromUtf8(s_oldTableScript));
}


bool CreateCurrentTable()
{
	QFile scriptFile(QStringLiteral(":/SQL/SQLite/CreateDocumentSharesTable.sql"));
	if (!scriptFile.open(QFile::ReadOnly)){
		return false;
	}

	for (const QString& statement : QString::fromUtf8(scriptFile.readAll()).split(';')){
		if (!statement.trimmed().isEmpty() && !Exec(statement)){
			return false;
		}
	}

	return true;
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


QStringList SelectDevices(const imtauth::ITenantFilterParam& tenantFilter)
{
	const QString filter = s_delegatePtr->GetReceivedDocumentsFilter(tenantFilter);

	return SelectStrings(QStringLiteral(R"(SELECT root."DocumentId" FROM "Devices" root WHERE %1)").arg(filter));
}


bool AddDevices(const QStringList& documentIds)
{
	if (!Exec(QStringLiteral(R"(CREATE TABLE IF NOT EXISTS "Devices" ("DocumentId" TEXT NOT NULL))"))){
		return false;
	}

	for (const QString& documentId : documentIds){
		if (!Exec(QStringLiteral(R"(INSERT INTO "Devices" ("DocumentId") VALUES ('%1'))").arg(documentId))){
			return false;
		}
	}

	return true;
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


void CDocumentShareSqlTest::init()
{
	s_fixturePtr = new CFixture;

	s_fixturePtr->engine->InitComponent();
	s_enginePtr = &s_fixturePtr->engine.GetImpl();
	s_enginePtr->Open();

	s_fixturePtr->delegate->SetRef("DatabaseEngine", s_fixturePtr->engine);
	s_fixturePtr->delegate->SetIdAttr("TableName", "Devices");
	s_fixturePtr->delegate->SetIdAttr("ObjectIdColumn", "Id");
	s_fixturePtr->delegate->SetIdAttr("ObjectTypeIdColumn", "TypeId");
	s_fixturePtr->delegate->SetBoolAttr("UseTenantEntityBindings", true);
	s_fixturePtr->delegate->SetBoolAttr("UseDataMetaInfo", false);
	s_fixturePtr->delegate->SetBoolAttr("SerializeHeader", true);
	s_fixturePtr->delegate->InitComponent();
	s_delegatePtr = &s_fixturePtr->delegate.GetImpl();
}


void CDocumentShareSqlTest::cleanup()
{
	s_enginePtr->Close();

	delete s_fixturePtr;
	s_fixturePtr = nullptr;
	s_enginePtr = nullptr;
	s_delegatePtr = nullptr;
}


void CDocumentShareSqlTest::testUpgrade_KeepsTheSharesAndTheirGroups()
{
	QVERIFY(CreateOldTable());

	ShareRow groupedRow;
	groupedRow.entityId = "device-1";
	groupedRow.targetGroupIds = QStringLiteral(",group-1,");
	QVERIFY(InsertShare(groupedRow, true));

	ShareRow openRow;
	openRow.entityId = "device-2";
	QVERIFY(InsertShare(openRow, true));

	QVERIFY(imtdb::UpgradeDocumentSharesTable(*s_enginePtr, QStringLiteral(R"("DocumentShares")")));

	// A share with groups keeps them as its distribution, any other one goes to every member; none has a contract yet
	QCOMPARE(SelectStrings(QStringLiteral(R"(SELECT "EntityId" || ':' || "DistributionMode" || ':' || "TargetGroupIds" FROM "DocumentShares")")),
				QStringList({QStringLiteral("device-1:2:,group-1,"), QStringLiteral("device-2:1:")}));
	QCOMPARE(SelectStrings(QStringLiteral(R"(SELECT COUNT(*) FROM "DocumentShares" WHERE "ContractId" IS NULL)")), QStringList({QStringLiteral("2")}));
	QCOMPARE(SelectStrings(QStringLiteral(R"(SELECT name FROM sqlite_master WHERE type = 'table' AND name LIKE 'DocumentShares%')")),
				QStringList({QStringLiteral("DocumentShares")}));
}


void CDocumentShareSqlTest::testUpgrade_AllowsAShareUnderEachContract()
{
	QVERIFY(CreateOldTable());
	QVERIFY(imtdb::UpgradeDocumentSharesTable(*s_enginePtr, QStringLiteral(R"("DocumentShares")")));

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
	QCOMPARE(SelectStrings(QStringLiteral(R"(SELECT name FROM sqlite_master WHERE type = 'index' AND name = 'IX_DocumentShares_ContractId_EntityId')")),
				QStringList({QStringLiteral("IX_DocumentShares_ContractId_EntityId")}));
}


void CDocumentShareSqlTest::testUpgrade_LeavesTheCurrentTableAsItIs()
{
	QVERIFY(CreateCurrentTable());

	ShareRow row;
	row.entityId = "device-1";
	row.distributionMode = imtauth::IDocumentShareInfo::DDM_UNDISTRIBUTED;
	QVERIFY(InsertShare(row));

	const QStringList tableDefinition = SelectStrings(QStringLiteral(R"(SELECT sql FROM sqlite_master WHERE name = 'DocumentShares')"));
	QVERIFY(imtdb::UpgradeDocumentSharesTable(*s_enginePtr, QStringLiteral(R"("DocumentShares")")));
	QVERIFY(imtdb::UpgradeDocumentSharesTable(*s_enginePtr, QStringLiteral(R"("DocumentShares")")));

	QCOMPARE(SelectStrings(QStringLiteral(R"(SELECT sql FROM sqlite_master WHERE name = 'DocumentShares')")), tableDefinition);
	QCOMPARE(SelectStrings(QStringLiteral(R"(SELECT "EntityId" || ':' || "DistributionMode" || ':' || "ContractId" FROM "DocumentShares")")),
				QStringList({QStringLiteral("device-1:0:contract-1")}));
}


void CDocumentShareSqlTest::testIncomingFilter_SelectsTheSharesOfTheContractsInForce()
{
	QVERIFY(AddDevices({"device-1", "device-2", "device-3", "device-4", "device-5", "device-6"}));
	QVERIFY(CreateCurrentTable());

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
	QVERIFY(AddDevices({"device-1", "device-2", "device-3", "device-4"}));
	QVERIFY(CreateCurrentTable());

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


void CDocumentShareSqlTest::testIncomingFilter_SkipsDeclinedExpiredAndLowLevels()
{
	QVERIFY(AddDevices({"device-1", "device-2", "device-3", "device-4"}));
	QVERIFY(CreateCurrentTable());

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


I_ADD_TEST(CDocumentShareSqlTest);
