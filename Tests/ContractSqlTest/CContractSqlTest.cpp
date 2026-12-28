// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "CContractSqlTest.h"


// STL includes
#include <algorithm>
#include <functional>
#include <map>
#include <memory>
#include <utility>

// Qt includes
#include <QtCore/QElapsedTimer>
#include <QtCore/QFile>
#include <QtCore/QTimeZone>
#include <QtCore/QUuid>
#include <QtSql/QSqlDatabase>
#include <QtSql/QSqlError>
#include <QtSql/QSqlQuery>
#include <QtSql/QSqlRecord>

// ACF includes
#include <icomp/TSimComponentWrap.h>
#include <icomp/TSimComponentsFactory.h>
#include <iser/CJsonMemReadArchive.h>
#include <iser/CJsonMemWriteArchive.h>
#include <iser/CPrimitiveTypesSerializer.h>
#include <iprm/CEnableableParamComp.h>
#include <iprm/CParamsSet.h>
#include <iprm/CTextParam.h>
#include <itest/CStandardTestExecutor.h>

// ImtCore includes
#include <imtauth/CContractInfo.h>
#include <imtauth/CContractEventInfo.h>
#include <imtauth/CContractEventInfoComp.h>
#include <imtauth/CContractInfoComp.h>
#include <imtauth/CollectionSelection.h>
#include <imtauth/ContractState.h>
#include <imtauth/CTenantDirectoryProfile.h>
#include <imtauth/CTenantInfo.h>
#include <imtauth/CTenantInfoComp.h>
#include <imtauth/CTenantManagerComp.h>
#include <imtauth/ITenantConnectionRequestManager.h>
#include <imtauth/ITenantDirectory.h>
#include <imtauth/ITenantInvitation.h>
#include <imtauth/ITenantManager.h>
#include <imtauth/TenantEvents.h>
#include <imtauth/UserIdentifiers.h>
#include <imtauthdb/CAddressBookProviderComp.h>
#include <imtauthdb/CContractAudienceComp.h>
#include <imtauthdb/CContractGroupMembersComp.h>
#include <imtauthdb/CContractDbDelegateComp.h>
#include <imtauthdb/CContractEventDbDelegateComp.h>
#include <imtauthdb/CContractJournalComp.h>
#include <imtauthdb/CContractPartyCandidateProviderComp.h>
#include <imtauthdb/CCounterpartyProviderComp.h>
#include <imtauthdb/CTenantConnectionRequestManagerComp.h>
#include <imtauthdb/CTenantDbDelegateComp.h>
#include <imtauthdb/CUserContractProviderComp.h>
#include <imtauthdb/CUserTenantConnectionsComp.h>
#include <imtauthdb/CUserContractProposalsComp.h>
#include <imtauthdb/COrganizationMemberProviderComp.h>
#include <imtauthdb/CUserDatabaseDelegateComp.h>
#include <imtauthdb/COAuthRecordDbDelegateComp.h>
#include <imtauthdb/CTenantInvitationDbDelegateComp.h>
#include <imtauthdb/CTenantMembershipDbDelegateComp.h>
#include <imtbase/CComplexCollectionFilter.h>
#include <imtbase/COperationContext.h>
#include <imtauth/CTenantEntityBindingComp.h>
#include <imtauth/CTenantEntityBindingManagerComp.h>
#include <imtauthdb/CTenantEntityBindingDbDelegateComp.h>
#include <imtdb/CSqlDatabaseObjectCollectionComp.h>
#include <imttagdb/CTagAssignmentDbDelegateComp.h>
#include <imtdb/IDatabaseEngine.h>
#include <imtdb/ISqlDatabaseObjectDelegate.h>
#include <imtdb/imtdb.h>


// The scripts of the contract tables are resources of the static library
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
class CTestDatabaseEngineComp:
			public icomp::CComponentBase,
			virtual public imtdb::IDatabaseEngine
{
public:
	typedef icomp::CComponentBase BaseClass;

	I_BEGIN_COMPONENT(CTestDatabaseEngineComp);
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
			const QString databaseName = qEnvironmentVariable("TEST_PG_DATABASE", QStringLiteral("contracts_test"));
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
		if (beforeTransaction){
			beforeTransaction();
		}

		m_isTransactionActive = QSqlDatabase::database(m_connectionName).transaction();

		return m_isTransactionActive;
	}

	virtual bool FinishTransaction() const override
	{
		m_isTransactionActive = false;

		return QSqlDatabase::database(m_connectionName).commit();
	}

	virtual bool CancelTransaction() const override
	{
		m_isTransactionActive = false;

		return QSqlDatabase::database(m_connectionName).rollback();
	}

	virtual bool IsTransactionActive() const override
	{
		return m_isTransactionActive;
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
		if (beforeInsert && queryString.startsWith("INSERT")){
			const std::function<void()> change = std::exchange(beforeInsert, nullptr);
			change();
		}

		++m_queryCount;

		QSqlQuery query(QSqlDatabase::database(m_connectionName));
		query.setForwardOnly(isForwardOnly);
		if (!m_failingStatement.isEmpty() && queryString.startsWith(m_failingStatement) && queryString.contains(m_failingValue)){
			query.exec(QStringLiteral(R"(SELECT * FROM "MissingTableOfTheTest")"));
		}
		else if (bindValues.isEmpty()){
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

	/**
		The queries run since the last reset: a reading of the database must not make more of them with more rows.
	*/
	int GetQueryCount() const
	{
		return m_queryCount;
	}

	void ResetQueryCount()
	{
		m_queryCount = 0;
	}

	/// What another server does just before a transaction begins here
	std::function<void()> beforeTransaction;
	/// The same just before the next row is inserted here, once
	mutable std::function<void()> beforeInsert;

	/**
		Let the queries that begin with \a statement and contain \a value fail; an empty statement ends it.
	*/
	void SetFailingQuery(const QByteArray& statement, const QByteArray& value)
	{
		m_failingStatement = statement;
		m_failingValue = value;
	}

private:
	QByteArray m_driverId;
	QString m_connectionName;
	mutable bool m_isTransactionActive = false;
	mutable int m_queryCount = 0;
	QByteArray m_failingStatement;
	QByteArray m_failingValue;
};


/**
	The collection runs the queries of the delegate as the server does: split into statements, in one transaction.
*/
class CTestSqlCollectionComp: public imtdb::CSqlDatabaseObjectCollectionComp
{
public:
	typedef imtdb::CSqlDatabaseObjectCollectionComp BaseClass;

	I_BEGIN_COMPONENT(CTestSqlCollectionComp);
	I_END_COMPONENT;

	using imtdb::CSqlDatabaseObjectCollectionComp::ExecuteTransaction;
};


typedef icomp::TSimSharedComponentPtr<imtauthdb::CContractDbDelegateComp> DelegatePtr;


const QDateTime s_start = QDateTime(QDate(2026, 1, 1), QTime(12, 0), QTimeZone::UTC);
const QByteArray s_productId = QByteArrayLiteral("ProductP");
const QByteArray s_otherProductId = QByteArrayLiteral("ProductQ");


struct CFixture
{
	icomp::TSimSharedComponentPtr<CTestDatabaseEngineComp> engine;
	icomp::TSimComponentsFactory<imtauth::CContractInfoComp> contractFactory;
	DelegatePtr delegate;
	icomp::TSimSharedComponentPtr<CTestSqlCollectionComp> collection;
};


CFixture* s_fixturePtr = nullptr;
CTestDatabaseEngineComp* s_enginePtr = nullptr;
const imtdb::ISqlDatabaseObjectDelegate* s_delegatePtr = nullptr;
CTestSqlCollectionComp* s_collectionPtr = nullptr;


bool Exec(const QString& statement)
{
	QSqlError sqlError;
	s_enginePtr->ExecSqlQuery(statement.toUtf8(), &sqlError);
	if (sqlError.type() != QSqlError::NoError){
		qWarning() << statement << sqlError.text();
	}

	return sqlError.type() == QSqlError::NoError;
}


QStringList SelectStrings(const QString& statement, bool isSorted = true)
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

	if (isSorted){
		retVal.sort();
	}

	return retVal;
}


QStringList SelectAllocationRows()
{
	return SelectStrings(QStringLiteral(
				R"(SELECT "ContractId" || ':' || "AllocationId" || ':' || "ProductId" || ':' || "GrantorTenantId" || ':' || "GranteeTenantId" FROM "TenantContractAllocations")"));
}


// The delegate as the composition ContractSqlRepository configures it
void ConfigureDelegate(DelegatePtr& delegate)
{
	delegate->SetRef("DatabaseEngine", s_fixturePtr->engine);
	delegate->SetFactory("ContractFactory", &s_fixturePtr->contractFactory);
	delegate->SetIdAttr("TableName", "TenantContracts");
	delegate->SetIdAttr("ObjectIdColumn", "Id");
	delegate->SetIdAttr("ObjectTypeIdColumn", "TypeId");
	delegate->SetIdAttr("PartiesTableName", "TenantContractParties");
	delegate->SetIdAttr("AllocationsTableName", "TenantContractAllocations");
	delegate->SetIdAttr("CreateTableScriptPath", "CreateTenantContractsTable.sql");
	delegate->SetBoolAttr("AutoCreateTable", true);
	delegate->InitComponent();
}


imtauth::IContractInfo::Party MakeParty(const QByteArray& tenantId, imtauth::IContractInfo::PartyKind kind, bool isSigned)
{
	imtauth::IContractInfo::Party party;
	party.tenantId = tenantId;
	party.tenantName = QString::fromUtf8(tenantId);
	party.kind = kind;
	party.roleId = kind == imtauth::IContractInfo::PK_ORGANIZATION ? QByteArrayLiteral("Partner") : QByteArray();
	party.state = isSigned ? imtauth::IContractInfo::PS_SIGNED : imtauth::IContractInfo::PS_REVIEWING;

	return party;
}


imtauth::IContractInfo::Allocation MakeAllocation(const QByteArray& allocationId, const QByteArray& grantorId, const QByteArray& granteeId)
{
	imtauth::IContractInfo::Allocation allocation;
	allocation.allocationId = allocationId;
	allocation.linkId = grantorId + granteeId;
	allocation.grantorTenantId = grantorId;
	allocation.granteeTenantId = granteeId;
	allocation.permissionIds = {QByteArrayLiteral("/Administration/Users/View")};

	return allocation;
}


/**
	A contract of the organizations \a tenantIds, the first is its initiator; submitted at day 0 unless it is a draft.
*/
void FillContract(
			imtauth::IContractInfo& contract,
			const QByteArray& contractId,
			const QByteArrayList& tenantIds,
			bool isSubmitted = true,
			const QByteArray& productId = s_productId)
{
	imtauth::IContractInfo::Parties parties;
	imtauth::IContractInfo::Links links;
	for (const QByteArray& tenantId : tenantIds){
		parties.append(MakeParty(tenantId, imtauth::IContractInfo::PK_ORGANIZATION, false));
		if (tenantId != tenantIds.first()){
			imtauth::IContractInfo::Link link;
			link.linkId = tenantIds.first() + tenantId;
			link.tenantAId = tenantIds.first();
			link.tenantBId = tenantId;
			link.roleAId = "Partner";
			link.roleBId = "Partner";
			links.append(link);
		}
	}

	contract.SetContractId(contractId);
	contract.SetProductId(productId);
	contract.SetName(QStringLiteral("Supply ") + QString::fromUtf8(contractId));
	contract.SetNumber(QStringLiteral("N-") + QString::fromUtf8(contractId));
	contract.SetInitiatorTenantId(tenantIds.first());
	contract.SetParties(parties);
	contract.SetLinks(links);
	contract.SetCreatedAt(s_start);
	contract.SetUpdatedAt(s_start);
	if (isSubmitted){
		contract.SetSubmittedAt(s_start);
	}
}


/**
	An internal contract of the organization \a tenantId with its group \a groupId, concluded when \a isSigned.
*/
void FillInternalContract(imtauth::IContractInfo& contract, const QByteArray& contractId, const QByteArray& tenantId, const QByteArray& groupId, bool isSigned)
{
	imtauth::IContractInfo::Party organization = MakeParty(tenantId, imtauth::IContractInfo::PK_ORGANIZATION, isSigned);
	organization.roleId.clear();
	imtauth::IContractInfo::Party group = MakeParty(groupId, imtauth::IContractInfo::PK_GROUP, isSigned);

	imtauth::IContractInfo::Link link;
	link.linkId = tenantId + groupId;
	link.tenantAId = tenantId;
	link.tenantBId = groupId;

	contract.SetContractId(contractId);
	contract.SetProductId(s_productId);
	contract.SetName(QStringLiteral("Rules ") + QString::fromUtf8(contractId));
	contract.SetInitiatorTenantId(tenantId);
	contract.SetParties({organization, group});
	contract.SetLinks({link});
	contract.SetAllocations({MakeAllocation(contractId + "-" + groupId, tenantId, groupId)});
	contract.SetCreatedAt(s_start);
	contract.SetUpdatedAt(s_start);
	contract.SetSubmittedAt(s_start);
	if (isSigned){
		contract.SetSignedAt(s_start);
	}
}


bool Insert(const imtauth::IContractInfo& contract)
{
	const QByteArray query = s_delegatePtr->CreateNewObjectQuery("Contract", contract.GetContractId(), QString(), QString(), &contract, nullptr).query;

	return !query.isEmpty() && s_collectionPtr->ExecuteTransaction(query);
}


bool Update(const imtauth::IContractInfo& contract)
{
	const QByteArray query = s_delegatePtr->CreateUpdateObjectQuery(*s_collectionPtr, contract.GetContractId(), contract, nullptr);

	return !query.isEmpty() && s_collectionPtr->ExecuteTransaction(query);
}


bool Remove(const QByteArray& contractId)
{
	const QByteArray query = s_delegatePtr->CreateDeleteObjectsQuery(*s_collectionPtr, {contractId}, nullptr);

	return !query.isEmpty() && s_collectionPtr->ExecuteTransaction(query);
}


/**
	Text parameters of a filter, alive with the set.
*/
class CFilter
{
public:
	CFilter& Set(const QByteArray& paramId, const QString& value)
	{
		std::unique_ptr<iprm::CTextParam>& paramPtr = m_params[paramId];
		if (!paramPtr){
			paramPtr.reset(new iprm::CTextParam);
			m_paramsSet.SetEditableParameter(paramId, paramPtr.get());
		}

		paramPtr->SetText(value);

		return *this;
	}

	// The list of an organization as CContractManagerComp::ListContracts asks for it
	CFilter& List(const QByteArray& tenantId, bool includeOrganization, const QString& groupIds = QString(), const QString& text = QString())
	{
		Set("ListTenantId", QString::fromUtf8(tenantId));
		Set("ListOrganization", includeOrganization ? QStringLiteral("1") : QStringLiteral("0"));
		Set("ListGroupIds", groupIds);
		Set("ListText", text);

		return *this;
	}

	// The most recently changed first, then by the ID
	CFilter& Sorted()
	{
		imtbase::IComplexCollectionFilter::FieldMetaInfo descending;
		descending.flags = imtbase::IComplexCollectionFilter::SO_SORT;
		descending.sortingOrder = imtbase::IComplexCollectionFilter::SO_DESC;
		imtbase::IComplexCollectionFilter::FieldMetaInfo ascending;
		ascending.flags = imtbase::IComplexCollectionFilter::SO_SORT;
		ascending.sortingOrder = imtbase::IComplexCollectionFilter::SO_ASC;
		m_sortFilter.SetFields({
					imtbase::IComplexCollectionFilter::FieldInfo(QByteArrayLiteral("UpdatedAt"), descending),
					imtbase::IComplexCollectionFilter::FieldInfo(QByteArrayLiteral("Id"), ascending)});
		m_paramsSet.SetEditableParameter("ComplexFilter", &m_sortFilter);

		return *this;
	}

	// By the ID, after the cursor, as CContractManagerComp reads a portion
	CFilter& After(const QByteArray& cursor)
	{
		imtbase::IComplexCollectionFilter::FieldMetaInfo ascending;
		ascending.flags = imtbase::IComplexCollectionFilter::SO_SORT;
		ascending.sortingOrder = imtbase::IComplexCollectionFilter::SO_ASC;
		m_sortFilter.SetFields({imtbase::IComplexCollectionFilter::FieldInfo(QByteArrayLiteral("Id"), ascending)});
		if (!cursor.isEmpty()){
			imtbase::IComplexCollectionFilter::FilterExpression after;
			after.fieldFilters << imtbase::IComplexCollectionFilter::FieldFilter(
						QByteArrayLiteral("Id"), QString::fromUtf8(cursor), imtbase::IComplexCollectionFilter::FO_GREATER);
			m_sortFilter.SetFilterExpression(after);
		}

		m_paramsSet.SetEditableParameter("ComplexFilter", &m_sortFilter);

		return *this;
	}

	const iprm::IParamsSet& Params() const
	{
		return m_paramsSet;
	}

private:
	iprm::CParamsSet m_paramsSet;
	std::map<QByteArray, std::unique_ptr<iprm::CTextParam>> m_params;
	imtbase::CComplexCollectionFilter m_sortFilter;
};


QStringList SelectIds(const CFilter& filter, int offset = 0, int count = -1, bool isSorted = true)
{
	const QByteArray query = s_delegatePtr->GetSelectionQuery(QByteArray(), offset, count, &filter.Params());
	if (query.isEmpty()){
		return {QStringLiteral("<refused>")};
	}

	QStringList retVal;
	QSqlError sqlError;
	QSqlQuery sqlQuery = s_enginePtr->ExecSqlQuery(query, &sqlError);
	if (sqlError.type() != QSqlError::NoError){
		qWarning() << query << sqlError.text();

		return {QStringLiteral("<error>")};
	}

	while (sqlQuery.next()){
		retVal << sqlQuery.value(QStringLiteral("Id")).toString();
	}

	if (isSorted){
		retVal.sort();
	}

	return retVal;
}


int Count(const CFilter& filter)
{
	const QByteArray query = s_delegatePtr->GetCountQuery(&filter.Params());
	if (query.isEmpty()){
		return -1;
	}

	const QStringList values = SelectStrings(QString::fromUtf8(query));

	return values.size() == 1 ? values.first().toInt() : -1;
}


typedef icomp::TSimSharedComponentPtr<imtauthdb::CContractPartyCandidateProviderComp> CandidateProviderPtr;


// The organization of the test with the number: a UUID, as PostgreSQL keeps them
QByteArray TenantId(int number)
{
	return QStringLiteral("00000000-0000-4000-8000-%1").arg(number, 12, 10, QLatin1Char('0')).toUtf8();
}


bool InsertTenant(int number, const QString& name, bool isActive = true)
{
	return Exec(QStringLiteral(R"(INSERT INTO "Tenants" ("Id", "Name", "IsActive") VALUES ('%1', %2, %3))")
				.arg(QString::fromUtf8(TenantId(number)), imtdb::SqlLiteral(name), isActive ? QStringLiteral("TRUE") : QStringLiteral("FALSE")));
}


bool InsertConnection(int tenantANumber, int tenantBNumber, imtauth::TenantConnection::Status status)
{
	return Exec(QStringLiteral(R"(INSERT INTO "TenantConnections" ("Id", "TenantAId", "TenantBId", "Status") VALUES ('%1-%2', '%3', '%4', %5))")
				.arg(tenantANumber)
				.arg(tenantBNumber)
				.arg(QString::fromUtf8(TenantId(tenantANumber)), QString::fromUtf8(TenantId(tenantBNumber)))
				.arg(int(status)));
}


// A contract row with its parties as the delegate indexes them; the first party is the initiator
bool InsertContractRow(const QString& contractId, const QByteArray& productId, imtauth::ContractState state, const QByteArrayList& partyIds)
{
	if (!Exec(QStringLiteral(R"(INSERT INTO "TenantContracts" ("Id", "InitiatorTenantId", "ProductId", "State") VALUES ('%1', '%2', '%3', %4))")
				.arg(contractId, QString::fromUtf8(partyIds.first()), QString::fromUtf8(productId))
				.arg(int(state)))){
		return false;
	}

	for (const QByteArray& partyId : partyIds){
		if (!Exec(QStringLiteral(R"(INSERT INTO "TenantContractParties" ("ContractId", "TenantId") VALUES ('%1', '%2'))").arg(contractId, QString::fromUtf8(partyId)))){
			return false;
		}
	}

	return true;
}


/**
	The organizations of the organization 1 (Alpha) and the provider of its candidates:
	- the address book: Beta (2) and Gamma (3, on the other side), Kilo (11), Foxtrot (6) inactive, India (9) suspended,
	  Epsilon (5) removed;
	- the contracts of the product P: signed with Delta (4) and Beta, in force with Epsilon as initiator, a draft and a
	  terminated one with Golf (7), a signed internal one with the group G1;
	- of the product Q: signed with Hotel (8);
	- of others: Beta signed with Juliet (10).
*/
template <class ProviderPtr>
bool SeedPartners(ProviderPtr& provider)
{
	const bool isPostgres = s_enginePtr->GetDatabaseDriverId() == QByteArrayLiteral("QPSQL");
	const QString idType = isPostgres ? QStringLiteral("UUID") : QStringLiteral("TEXT");
	const QString cascade = isPostgres ? QStringLiteral(" CASCADE") : QString();

	const bool isCreated =
				Exec(QStringLiteral(R"(DROP TABLE IF EXISTS "TenantConnections")") + cascade)
				&& Exec(QStringLiteral(R"(DROP TABLE IF EXISTS "Tenants")") + cascade)
				&& Exec(QStringLiteral(R"(CREATE TABLE "Tenants" ("Id" %1 PRIMARY KEY, "Name" TEXT NOT NULL, "IsActive" %2 NOT NULL))")
							.arg(idType, isPostgres ? QStringLiteral("BOOLEAN") : QStringLiteral("INTEGER")))
				&& Exec(QStringLiteral(R"(CREATE TABLE "TenantConnections" ("Id" TEXT PRIMARY KEY, "TenantAId" %1 NOT NULL, "TenantBId" %1 NOT NULL, "Status" INTEGER NOT NULL))")
							.arg(idType));
	if (!isCreated){
		return false;
	}

	const bool isSeeded =
				InsertTenant(1, QStringLiteral("Alpha"))
				&& InsertTenant(2, QStringLiteral("Beta GmbH"))
				&& InsertTenant(3, QStringLiteral("Gamma_100%"))
				&& InsertTenant(4, QStringLiteral("Delta 100"))
				&& InsertTenant(5, QStringLiteral("Epsilon"))
				&& InsertTenant(6, QStringLiteral("Foxtrot"), false)
				&& InsertTenant(7, QStringLiteral("Golf"))
				&& InsertTenant(8, QStringLiteral("Hotel"))
				&& InsertTenant(9, QStringLiteral("India"))
				&& InsertTenant(10, QStringLiteral("Juliet"))
				&& InsertTenant(11, QStringLiteral("Kilo's"))
				&& InsertConnection(1, 2, imtauth::TenantConnection::S_ACTIVE)
				&& InsertConnection(3, 1, imtauth::TenantConnection::S_ACTIVE)
				&& InsertConnection(1, 11, imtauth::TenantConnection::S_ACTIVE)
				&& InsertConnection(1, 6, imtauth::TenantConnection::S_ACTIVE)
				&& InsertConnection(1, 9, imtauth::TenantConnection::S_SUSPENDED)
				&& InsertConnection(1, 5, imtauth::TenantConnection::S_REMOVED)
				&& InsertContractRow(QStringLiteral("k1"), s_productId, imtauth::CS_SIGNED, {TenantId(1), TenantId(4), TenantId(2)})
				&& InsertContractRow(QStringLiteral("k2"), s_productId, imtauth::CS_ACTIVE, {TenantId(5), TenantId(1)})
				&& InsertContractRow(QStringLiteral("k3"), s_productId, imtauth::CS_DRAFT, {TenantId(1), TenantId(7)})
				&& InsertContractRow(QStringLiteral("k4"), s_productId, imtauth::CS_TERMINATED, {TenantId(1), TenantId(7)})
				&& InsertContractRow(QStringLiteral("k5"), s_productId, imtauth::CS_SIGNED, {TenantId(1), QByteArrayLiteral("G1")})
				&& InsertContractRow(QStringLiteral("k6"), s_otherProductId, imtauth::CS_SIGNED, {TenantId(1), TenantId(8)})
				&& InsertContractRow(QStringLiteral("k7"), s_productId, imtauth::CS_SIGNED, {TenantId(2), TenantId(10)});
	if (!isSeeded){
		return false;
	}

	provider->SetRef("DatabaseEngine", s_fixturePtr->engine);
	provider->SetIdAttr("ContractsTableName", "TenantContracts");
	provider->SetIdAttr("PartiesTableName", "TenantContractParties");
	provider->SetIdAttr("ConnectionsTableName", "TenantConnections");
	provider->SetIdAttr("TenantsTableName", "Tenants");
	provider->InitComponent();

	return true;
}


imtauth::ContractPartyCandidateListRequest CandidateRequest(int tenantNumber, const QString& text = QString(), int offset = 0, int count = -1)
{
	imtauth::ContractPartyCandidateListRequest request;
	request.tenantId = TenantId(tenantNumber);
	request.productId = s_productId;
	request.text = text;
	request.offset = offset;
	request.count = count;

	return request;
}


// The names of the candidates in their order, each with where it comes from, and the total count at the end
QStringList Candidates(CandidateProviderPtr& provider, const imtauth::ContractPartyCandidateListRequest& request)
{
	imtauth::ContractPartyCandidatePage page;
	if (!provider->ListPartyCandidates(request, page)){
		return {QStringLiteral("<failed>")};
	}

	QStringList retVal;
	for (const imtauth::ContractPartyCandidate& candidate : std::as_const(page.candidates)){
		retVal << candidate.tenantName + (candidate.isInAddressBook ? QStringLiteral(":book") : QStringLiteral(":contract"));
	}

	retVal << QString::number(page.totalCount);

	return retVal;
}


typedef icomp::TSimSharedComponentPtr<imtauthdb::CCounterpartyProviderComp> CounterpartyProviderPtr;


imtauth::CounterpartyListRequest CounterpartyRequest(int tenantNumber, const QString& text = QString(), int offset = 0, int count = -1)
{
	imtauth::CounterpartyListRequest request;
	request.tenantId = TenantId(tenantNumber);
	request.productId = s_productId;
	request.text = text;
	request.offset = offset;
	request.count = count;

	return request;
}


// The counterparties in their order as "name:active/pending/ended", with ":book" and ":inactive" marks, and the total count at the end
QStringList Counterparties(CounterpartyProviderPtr& provider, const imtauth::CounterpartyListRequest& request)
{
	imtauth::CounterpartyPage page;
	if (!provider->ListCounterparties(request, page)){
		return {QStringLiteral("<failed>")};
	}

	QStringList retVal;
	for (const imtauth::Counterparty& counterparty : std::as_const(page.counterparties)){
		retVal << QStringLiteral("%1:%2/%3/%4%5%6")
					.arg(counterparty.name)
					.arg(counterparty.activeContractCount)
					.arg(counterparty.pendingContractCount)
					.arg(counterparty.endedContractCount)
					.arg(counterparty.isInAddressBook ? QStringLiteral(":book") : QString(),
								counterparty.isActive ? QString() : QStringLiteral(":inactive"));
	}

	retVal << QString::number(page.totalCount);

	return retVal;
}


bool SetContractTimes(const QString& contractId, const QDateTime& submittedAt, const QDateTime& updatedAt)
{
	return Exec(QStringLiteral(R"(UPDATE "TenantContracts" SET "SubmittedAt" = '%1', "UpdatedAt" = '%2' WHERE "Id" = '%3')")
				.arg(submittedAt.toUTC().toString(Qt::ISODateWithMs), updatedAt.toUTC().toString(Qt::ISODateWithMs), contractId));
}


/**
	The schedule of the states the delegate saves with a contract: what its dates make of it until it changes again.
*/
bool SetSchedule(const QString& contractId, const QDateTime& startsAt, const QDateTime& endsAt, imtauth::ContractState endState)
{
	auto time = [](const QDateTime& value){
		return value.isValid() ? QStringLiteral("'%1'").arg(value.toUTC().toString(Qt::ISODateWithMs)) : QStringLiteral("NULL");
	};

	return Exec(QStringLiteral(R"(UPDATE "TenantContracts" SET "StartsAt" = %1, "EndsAt" = %2, "EndState" = %3 WHERE "Id" = '%4')")
				.arg(time(startsAt), time(endsAt))
				.arg(int(endState))
				.arg(contractId));
}


typedef icomp::TSimSharedComponentPtr<imtauthdb::COrganizationMemberProviderComp> MemberProviderPtr;


// The user of the test with the number: a UUID, as PostgreSQL keeps them
QByteArray UserId(int number)
{
	return QStringLiteral("00000000-0000-4000-a000-%1").arg(number, 12, 10, QLatin1Char('0')).toUtf8();
}


// The invitation of the test with the number
QByteArray InvitationId(int number)
{
	return QStringLiteral("00000000-0000-4000-b000-%1").arg(number, 12, 10, QLatin1Char('0')).toUtf8();
}


bool InsertUser(int number, const QString& name, const QString& state = QStringLiteral("Active"))
{
	return Exec(QStringLiteral(R"(INSERT INTO "Users" ("Id", "DocumentId", "Name", "State") VALUES ('%1-%2', '%3', %4, '%2'))")
				.arg(number)
				.arg(state, QString::fromUtf8(UserId(number)), imtdb::SqlLiteral(name)));
}


bool InsertMembership(int tenantNumber, int userNumber, bool isActive, const QString& permissions = QString())
{
	return Exec(QStringLiteral(R"(INSERT INTO "TenantMemberships" ("UserId", "TenantId", "IsActive", "OrgPermissions") VALUES ('%1', '%2', %3, %4))")
				.arg(QString::fromUtf8(UserId(userNumber)), QString::fromUtf8(TenantId(tenantNumber)))
				.arg(isActive ? QStringLiteral("TRUE") : QStringLiteral("FALSE"), imtdb::SqlLiteral(permissions)));
}


bool InsertInvitation(int number, int tenantNumber, int userNumber, int invitedByNumber, int status)
{
	return Exec(QStringLiteral(
				R"(INSERT INTO "TenantInvitations" ("Id", "UserId", "TenantId", "Status", "InvitedByUserId", "CreatedAt", "UpdatedAt", "ExpiresAt") )"
				R"(VALUES ('%1', '%2', '%3', %4, '%5', '2026-01-02T10:00:00', '2026-01-02T10:00:00', '2026-01-09T10:00:00'))")
				.arg(QString::fromUtf8(InvitationId(number)), QString::fromUtf8(UserId(userNumber)), QString::fromUtf8(TenantId(tenantNumber)))
				.arg(status)
				.arg(QString::fromUtf8(UserId(invitedByNumber))));
}


/**
	The people of the organizations and the provider of their list:
	- Alpha (1), owned by Olga (1) and created by Ivan (9), who is no member of it: the members Olga, Anna_100% (2),
	  Boris (3), the nameless 4, Zoe (8), whose user is disabled, the creator Ivan, and Dmitri (6), who left; the pending
	  invitations of Eva (7) by Olga and of Dmitri by Boris, of the unknown 11 by the unknown 12, and the stale ones of
	  the member Anna and of the creator Ivan; a rejected one of 10;
	- Beta (2), owned by Fedor (5) without a membership and created by Ivan: the member Eva, the invitation of Boris and
	  the stale ones of Fedor and of Ivan;
	- Gamma (3), owned and created by Olga, its member.
	Boris has an older version under another name.
*/
bool SeedMembers(MemberProviderPtr& provider)
{
	const bool isPostgres = s_enginePtr->GetDatabaseDriverId() == QByteArrayLiteral("QPSQL");
	const QString idType = isPostgres ? QStringLiteral("UUID") : QStringLiteral("TEXT");
	const QString cascade = isPostgres ? QStringLiteral(" CASCADE") : QString();

	const bool isCreated =
				Exec(QStringLiteral(R"(DROP TABLE IF EXISTS "TenantEntityBindings")") + cascade)
				&& Exec(QStringLiteral(
							R"(CREATE TABLE "TenantEntityBindings" ("Id" TEXT PRIMARY KEY, "TenantId" TEXT NOT NULL, "TenantType" INTEGER NOT NULL DEFAULT 0, )"
							R"("EntityType" TEXT NOT NULL, "EntityId" TEXT NOT NULL, "CreatedAt" %1 NOT NULL, "CreatedByUserId" TEXT, )"
							R"(UNIQUE ("TenantId", "EntityType", "EntityId")))").arg(isPostgres ? QStringLiteral("TIMESTAMP") : QStringLiteral("TEXT")))
				&& Exec(QStringLiteral(R"(DROP TABLE IF EXISTS "TenantInvitations")") + cascade)
				&& Exec(QStringLiteral(R"(DROP TABLE IF EXISTS "TenantMemberships")") + cascade)
				&& Exec(QStringLiteral(R"(DROP TABLE IF EXISTS "Users")") + cascade)
				&& Exec(QStringLiteral(R"(DROP TABLE IF EXISTS "TenantConnections")") + cascade)
				&& Exec(QStringLiteral(R"(DROP TABLE IF EXISTS "Tenants")") + cascade)
				&& Exec(QStringLiteral(
							R"(CREATE TABLE "Tenants" ("Id" %1 PRIMARY KEY, "Name" TEXT NOT NULL, "IsActive" %2 NOT NULL DEFAULT TRUE, )"
							R"("OwnerId" TEXT NOT NULL DEFAULT '', "CreatorId" TEXT NOT NULL DEFAULT ''))")
							.arg(idType, isPostgres ? QStringLiteral("BOOLEAN") : QStringLiteral("INTEGER")))
				&& Exec(QStringLiteral(R"(CREATE TABLE "Users" ("Id" TEXT PRIMARY KEY, "DocumentId" %1 NOT NULL, "Name" TEXT NOT NULL, "State" TEXT NOT NULL))")
							.arg(idType))
				&& Exec(QStringLiteral(
							R"(CREATE TABLE "TenantMemberships" ("UserId" %1 NOT NULL, "TenantId" %1 NOT NULL, "IsActive" %2 NOT NULL, )"
							R"("OrgPermissions" TEXT NOT NULL DEFAULT ''))")
							.arg(idType, isPostgres ? QStringLiteral("BOOLEAN") : QStringLiteral("INTEGER")))
				&& Exec(QStringLiteral(
							R"(CREATE TABLE "TenantInvitations" ("Id" %1 PRIMARY KEY, "UserId" %1 NOT NULL, "TenantId" %1 NOT NULL, "Status" INTEGER NOT NULL, )"
							R"("InvitedByUserId" %1 NOT NULL, "CreatedAt" %2 NOT NULL, "UpdatedAt" %2 NOT NULL, "ExpiresAt" %2))")
							.arg(idType, isPostgres ? QStringLiteral("TIMESTAMP") : QStringLiteral("TEXT")));
	if (!isCreated){
		return false;
	}

	const bool isSeeded =
				Exec(QStringLiteral(R"(INSERT INTO "Tenants" ("Id", "Name", "OwnerId", "CreatorId") VALUES ('%1', 'Alpha', '%2', '%3'))")
							.arg(QString::fromUtf8(TenantId(1)), QString::fromUtf8(UserId(1)), QString::fromUtf8(UserId(9))))
				&& Exec(QStringLiteral(R"(INSERT INTO "Tenants" ("Id", "Name", "OwnerId", "CreatorId") VALUES ('%1', 'Beta', '%2', '%3'))")
							.arg(QString::fromUtf8(TenantId(2)), QString::fromUtf8(UserId(5)), QString::fromUtf8(UserId(9))))
				&& Exec(QStringLiteral(R"(INSERT INTO "Tenants" ("Id", "Name", "OwnerId", "CreatorId") VALUES ('%1', 'Gamma', '%2', '%2'))")
							.arg(QString::fromUtf8(TenantId(3)), QString::fromUtf8(UserId(1))))
				&& InsertUser(1, QStringLiteral("Olga"))
				&& InsertUser(2, QStringLiteral("Anna_100%"))
				&& InsertUser(3, QStringLiteral("Boris"))
				&& Exec(QStringLiteral(R"(INSERT INTO "Users" ("Id", "DocumentId", "Name", "State") VALUES ('3-old', '%1', 'Old Boris', 'InActive'))")
							.arg(QString::fromUtf8(UserId(3))))
				&& InsertUser(4, QString())
				&& InsertUser(5, QStringLiteral("Fedor"))
				&& InsertUser(6, QStringLiteral("Dmitri"))
				&& InsertUser(7, QStringLiteral("Eva"))
				&& InsertUser(8, QStringLiteral("Zoe"), QStringLiteral("Disabled"))
				&& InsertUser(9, QStringLiteral("Ivan"))
				&& InsertMembership(1, 1, true, QStringLiteral("ManageMembers|ViewData"))
				&& InsertMembership(1, 2, true)
				&& InsertMembership(1, 3, true, QStringLiteral("ViewData"))
				&& InsertMembership(1, 4, true)
				&& InsertMembership(1, 6, false, QStringLiteral("ViewData"))
				&& InsertMembership(1, 8, true)
				&& InsertMembership(1, 9, true)
				&& InsertMembership(2, 7, true)
				&& InsertMembership(3, 1, true, QStringLiteral("ViewData"))
				&& InsertInvitation(1, 1, 7, 1, int(imtauth::ITenantInvitation::TIS_PENDING))
				&& InsertInvitation(2, 1, 2, 1, int(imtauth::ITenantInvitation::TIS_PENDING))
				&& InsertInvitation(3, 1, 9, 1, int(imtauth::ITenantInvitation::TIS_PENDING))
				&& InsertInvitation(4, 1, 6, 3, int(imtauth::ITenantInvitation::TIS_PENDING))
				&& InsertInvitation(5, 1, 10, 1, int(imtauth::ITenantInvitation::TIS_REJECTED))
				&& InsertInvitation(6, 1, 11, 12, int(imtauth::ITenantInvitation::TIS_PENDING))
				&& InsertInvitation(7, 2, 3, 5, int(imtauth::ITenantInvitation::TIS_PENDING))
				&& InsertInvitation(8, 2, 5, 5, int(imtauth::ITenantInvitation::TIS_PENDING))
				&& InsertInvitation(9, 2, 9, 5, int(imtauth::ITenantInvitation::TIS_PENDING));
	if (!isSeeded){
		return false;
	}

	provider->SetRef("DatabaseEngine", s_fixturePtr->engine);
	provider->SetIdAttr("MembershipsTableName", "TenantMemberships");
	provider->SetIdAttr("InvitationsTableName", "TenantInvitations");
	provider->SetIdAttr("TenantsTableName", "Tenants");
	provider->SetIdAttr("UsersTableName", "Users");
	provider->InitComponent();

	return true;
}


imtauth::OrganizationMemberListRequest MemberRequest(int tenantNumber, const QString& text = QString(), int offset = 0, int count = -1)
{
	imtauth::OrganizationMemberListRequest request;
	request.tenantId = TenantId(tenantNumber);
	request.text = text;
	request.offset = offset;
	request.count = count;

	return request;
}


/**
	The people in their order: "invited <name> by <name>" or "<name> [<permissions>]", the user IDs as their numbers,
	and the total count at the end.
*/
QStringList Members(MemberProviderPtr& provider, const imtauth::OrganizationMemberListRequest& request)
{
	imtauth::OrganizationMemberPage page;
	if (!provider->ListOrganizationMembers(request, page)){
		return {QStringLiteral("<failed>")};
	}

	const QString userIdPrefix = QStringLiteral("00000000-0000-4000-a000-");

	QStringList retVal;
	for (const imtauth::OrganizationMemberRow& row : std::as_const(page.rows)){
		QString userName = row.userName;
		if (userName.startsWith(userIdPrefix)){
			userName = QString::number(userName.mid(userIdPrefix.size()).toInt());
		}

		if (row.kind == imtauth::OrganizationMemberRow::K_INVITATION){
			QString invitedByName = row.invitedByName;
			if (invitedByName.startsWith(userIdPrefix)){
				invitedByName = QString::number(invitedByName.mid(userIdPrefix.size()).toInt());
			}

			retVal << QStringLiteral("invited %1 by %2").arg(userName, invitedByName);
		}
		else if (row.kind == imtauth::OrganizationMemberRow::K_EXTERNAL){
			retVal << QStringLiteral("external %1").arg(userName);
		}
		else{
			QStringList permissions;
			for (const QByteArray& permission : std::as_const(row.organizationPermissions)){
				permissions << QString::fromUtf8(permission);
			}

			retVal << QStringLiteral("%1 [%2]").arg(userName, permissions.join(QLatin1Char(',')));
		}
	}

	retVal << QString::number(page.totalCount);

	return retVal;
}


} // anonymous namespace


void CContractSqlTest::initTestCase_data()
{
	QTest::addColumn<QString>("driverId");

	QTest::newRow("SQLite") << QStringLiteral("QSQLITE");
	QTest::newRow("PostgreSQL") << QStringLiteral("QPSQL");
}


void CContractSqlTest::init()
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

	// The tables of a previous test of the same database
	QVERIFY(Exec(QStringLiteral(R"(DROP TABLE IF EXISTS "ContractAudience")")));
	QVERIFY(Exec(QStringLiteral(R"(DROP TABLE IF EXISTS "ContractAudienceRevisions")")));
	QVERIFY(Exec(QStringLiteral(R"(DROP TABLE IF EXISTS "UserTenantConnections")")));
	QVERIFY(Exec(QStringLiteral(R"(DROP TABLE IF EXISTS "UserTenantConnectionRequests")")));
	QVERIFY(Exec(QStringLiteral(R"(DROP TABLE IF EXISTS "UserContractProposals")")));
	QVERIFY(Exec(QStringLiteral(R"(DROP TABLE IF EXISTS "TenantContractAllocations")")));
	QVERIFY(Exec(QStringLiteral(R"(DROP TABLE IF EXISTS "TenantContractParties")")));
	QVERIFY(Exec(QStringLiteral(R"(DROP TABLE IF EXISTS "TenantContracts")")));

	ConfigureDelegate(s_fixturePtr->delegate);
	s_delegatePtr = &s_fixturePtr->delegate.GetImpl();

	s_fixturePtr->collection->SetRef("DatabaseEngine", s_fixturePtr->engine);
	s_fixturePtr->collection->SetRef("ObjectDelegate", s_fixturePtr->delegate);
	s_fixturePtr->collection->InitComponent();
	s_collectionPtr = &s_fixturePtr->collection.GetImpl();

	QCOMPARE(SelectAllocationRows(), QStringList());
}


void CContractSqlTest::cleanup()
{
	if (s_fixturePtr == nullptr){
		return;
	}

	s_enginePtr->Close();

	delete s_fixturePtr;
	s_fixturePtr = nullptr;
	s_enginePtr = nullptr;
	s_delegatePtr = nullptr;
	s_collectionPtr = nullptr;
}


void CContractSqlTest::testAllocationIndex_FollowsTheContract()
{
	imtauth::CIdentifiableContractInfo contract;
	FillContract(contract, "c1", {"A", "B"});
	imtauth::IContractInfo::Allocation unassigned = MakeAllocation("a3", "A", QByteArray());
	contract.SetAllocations({MakeAllocation("a1", "A", "B"), MakeAllocation("a2", "B", "A"), unassigned});
	QVERIFY(Insert(contract));

	// An allocation without a grantee gives nothing yet
	QCOMPARE(SelectAllocationRows(), QStringList({QStringLiteral("c1:a1:ProductP:A:B"), QStringLiteral("c1:a2:ProductP:B:A")}));

	contract.SetAllocations({MakeAllocation("a1", "A", "B")});
	QVERIFY(Update(contract));
	QCOMPARE(SelectAllocationRows(), QStringList({QStringLiteral("c1:a1:ProductP:A:B")}));

	// The rows of another contract stay
	imtauth::CIdentifiableContractInfo other;
	FillContract(other, "c2", {"A", "C"});
	other.SetAllocations({MakeAllocation("a1", "A", "C")});
	QVERIFY(Insert(other));

	QVERIFY(Remove("c1"));
	QCOMPARE(SelectAllocationRows(), QStringList({QStringLiteral("c2:a1:ProductP:A:C")}));
	QCOMPARE(SelectStrings(QStringLiteral(R"(SELECT "ContractId" FROM "TenantContractParties" WHERE "ContractId" = 'c1')")), QStringList());
}


void CContractSqlTest::testGranteeFilter_SelectsTheContractsGivingToTheGrantees()
{
	struct Row
	{
		QByteArray contractId;
		QByteArray productId;
		imtauth::IContractInfo::Allocations allocations;
	};

	const QList<Row> rows = {
		{"c1", s_productId, {MakeAllocation("a1", "A", "B")}},
		{"c2", s_productId, {MakeAllocation("a1", "X", "G1")}},
		{"c3", s_productId, {MakeAllocation("a1", "X", "G2")}},
		{"c4", s_otherProductId, {MakeAllocation("a1", "A", "B")}},
		{"c5", s_productId, {}},
		// Two allocations to one grantee select the contract once
		{"c6", s_productId, {MakeAllocation("a1", "C", "B"), MakeAllocation("a2", "C", "B")}}};
	for (const Row& row : rows){
		imtauth::CIdentifiableContractInfo contract;
		FillContract(contract, row.contractId, {"A", "B"}, true, row.productId);
		contract.SetAllocations(row.allocations);
		QVERIFY(Insert(contract));
	}

	QCOMPARE(SelectIds(CFilter().Set("GranteeTenantIds", "B,G1")), QStringList({"c1", "c2", "c4", "c6"}));
	QCOMPARE(Count(CFilter().Set("GranteeTenantIds", "B,G1")), 4);
	QCOMPARE(SelectIds(CFilter().Set("GranteeTenantIds", " B , ")), QStringList({"c1", "c4", "c6"}));
	QCOMPARE(SelectIds(CFilter().Set("GranteeTenantIds", "B,G1").Set("ProductId", QString::fromUtf8(s_productId))), QStringList({"c1", "c2", "c6"}));
	QCOMPARE(SelectIds(CFilter().Set("GranteeTenantIds", "B,G1,G2").Set("GrantorTenantId", "X")), QStringList({"c2", "c3"}));
	QCOMPARE(SelectIds(CFilter().Set("GranteeTenantIds", "B").Set("GrantorTenantId", "X")), QStringList());

	// No grantee selects nothing, never every contract
	QCOMPARE(SelectIds(CFilter().Set("GranteeTenantIds", QString())), QStringList());
	QCOMPARE(SelectIds(CFilter().Set("GranteeTenantIds", " , ")), QStringList());
	QCOMPARE(Count(CFilter().Set("GranteeTenantIds", QString())), 0);

	// An ID is a literal, not a part of the query
	QCOMPARE(SelectIds(CFilter().Set("GranteeTenantIds", "B') OR ('1' = '1")), QStringList());
}


void CContractSqlTest::testGranteeFilter_RefusesAGrantorAlone()
{
	imtauth::CIdentifiableContractInfo contract;
	FillContract(contract, "c1", {"A", "B"});
	contract.SetAllocations({MakeAllocation("a1", "A", "B")});
	QVERIFY(Insert(contract));

	// The grantor is not indexed alone: the filter is refused instead of reading the whole table
	QCOMPARE(SelectIds(CFilter().Set("GrantorTenantId", "A")), QStringList({QStringLiteral("<refused>")}));
	QCOMPARE(Count(CFilter().Set("GrantorTenantId", "A")), -1);

	// An empty grantor narrows nothing
	QCOMPARE(SelectIds(CFilter().Set("GranteeTenantIds", "B").Set("GrantorTenantId", QString())), QStringList({"c1"}));
}


void CContractSqlTest::testListFilter_DraftOnlyForItsInitiator()
{
	imtauth::CIdentifiableContractInfo draft;
	FillContract(draft, "d", {"A", "B"}, false);
	imtauth::CIdentifiableContractInfo sent;
	FillContract(sent, "s", {"A", "B"});
	imtauth::CIdentifiableContractInfo received;
	FillContract(received, "r", {"B", "A"});
	imtauth::CIdentifiableContractInfo foreign;
	FillContract(foreign, "f", {"C", "D"});
	for (const imtauth::CIdentifiableContractInfo* contractPtr : {&draft, &sent, &received, &foreign}){
		QVERIFY(Insert(*contractPtr));
	}

	QCOMPARE(SelectIds(CFilter().List("A", true)), QStringList({"d", "r", "s"}));
	QCOMPARE(SelectIds(CFilter().List("B", true)), QStringList({"r", "s"}));
	QCOMPARE(Count(CFilter().List("B", true)), 2);
	QCOMPARE(SelectIds(CFilter().List("C", true)), QStringList({"f"}));
	QCOMPARE(SelectIds(CFilter().List("E", true)), QStringList());
}


void CContractSqlTest::testListFilter_ConcludedInternalContractsOfTheGroups()
{
	imtauth::CIdentifiableContractInfo first;
	FillInternalContract(first, "i1", "X", "G1", true);
	imtauth::CIdentifiableContractInfo second;
	FillInternalContract(second, "i2", "X", "G2", true);
	imtauth::CIdentifiableContractInfo pending;
	FillInternalContract(pending, "i3", "X", "G1", false);
	imtauth::CIdentifiableContractInfo otherOrganization;
	FillInternalContract(otherOrganization, "i4", "Y", "G1", true);
	imtauth::CIdentifiableContractInfo partner;
	FillContract(partner, "o1", {"X", "B"});
	for (const imtauth::CIdentifiableContractInfo* contractPtr : {&first, &second, &pending, &otherOrganization, &partner}){
		QVERIFY(Insert(*contractPtr));
	}

	const QDateTime now = QDateTime::currentDateTimeUtc();
	QCOMPARE(int(imtauth::ComputeContractState(first, now).state), int(imtauth::CS_ACTIVE));
	QVERIFY(imtauth::ComputeContractState(pending, now).state < imtauth::CS_SIGNED);

	// A member: only the concluded contracts of the organization binding one of its groups
	QCOMPARE(SelectIds(CFilter().List("X", false, "G1")), QStringList({"i1"}));
	QCOMPARE(SelectIds(CFilter().List("X", false, "G1,G2")), QStringList({"i1", "i2"}));
	QCOMPARE(SelectIds(CFilter().List("Y", false, "G1")), QStringList({"i4"}));
	QCOMPARE(SelectIds(CFilter().List("X", false, "G3")), QStringList());

	// A manager who is a member: the contracts of the organization and those of its groups, each once
	QCOMPARE(SelectIds(CFilter().List("X", true, "G1")), QStringList({"i1", "i2", "i3", "o1"}));
	QCOMPARE(Count(CFilter().List("X", true, "G1")), 4);
}


void CContractSqlTest::testListFilter_NothingToSeeIsNothing()
{
	imtauth::CIdentifiableContractInfo contract;
	FillInternalContract(contract, "i1", "X", "G1", true);
	QVERIFY(Insert(contract));

	QCOMPARE(SelectIds(CFilter().List("X", false)), QStringList());
	QCOMPARE(Count(CFilter().List("X", false)), 0);
	QCOMPARE(SelectIds(CFilter().List("X", false, " , ")), QStringList());
	QCOMPARE(SelectIds(CFilter().List(QByteArray(), true)), QStringList());

	// A literal, not a part of the query
	QCOMPARE(SelectIds(CFilter().List("X' OR '1' = '1", true)), QStringList());
	QCOMPARE(SelectIds(CFilter().List("X", false, "G1') OR ('1' = '1")), QStringList());
}


void CContractSqlTest::testListFilter_TextIgnoresCaseAndWildcards()
{
	const QList<QPair<QByteArray, QString>> names = {
		{"c1", QStringLiteral("Supply of parts")},
		{"c2", QStringLiteral("Service_Level 100%")},
		{"c3", QStringLiteral("Other")}};
	for (const QPair<QByteArray, QString>& name : names){
		imtauth::CIdentifiableContractInfo contract;
		FillContract(contract, name.first, {"A", "B"});
		contract.SetName(name.second);
		QVERIFY(Insert(contract));
	}

	const auto find = [](const QString& text){
		return SelectIds(CFilter().List("A", true, QString(), text));
	};

	QCOMPARE(find(QStringLiteral("SUPPLY")), QStringList({"c1"}));
	QCOMPARE(find(QStringLiteral("  supply  ")), QStringList({"c1"}));
	QCOMPARE(find(QStringLiteral("n-c2")), QStringList({"c2"}));
	QCOMPARE(find(QStringLiteral("_level")), QStringList({"c2"}));
	QCOMPARE(find(QStringLiteral("100%")), QStringList({"c2"}));

	// As wildcards they would match the others too
	QCOMPARE(find(QStringLiteral("s_p")), QStringList());
	QCOMPARE(find(QStringLiteral("%")), QStringList({"c2"}));
	QCOMPARE(find(QStringLiteral("_")), QStringList({"c2"}));
	QCOMPARE(find(QStringLiteral("!")), QStringList());

	QCOMPARE(find(QStringLiteral("o'clock")), QStringList());
	QCOMPARE(find(QStringLiteral("parts; DROP TABLE x")), QStringList());
	QCOMPARE(SelectIds(CFilter().List("A", true)), QStringList({"c1", "c2", "c3"}));
}


void CContractSqlTest::testListFilter_SentOnlyWithoutTheExcludedContract()
{
	imtauth::CIdentifiableContractInfo draft;
	FillContract(draft, "d", {"A", "B"}, false);
	imtauth::CIdentifiableContractInfo sent;
	FillContract(sent, "s", {"A", "B"});
	imtauth::CIdentifiableContractInfo received;
	FillContract(received, "r", {"B", "A"});
	for (const imtauth::CIdentifiableContractInfo* contractPtr : {&draft, &sent, &received}){
		QVERIFY(Insert(*contractPtr));
	}

	QCOMPARE(SelectIds(CFilter().List("A", true).Set("ListSentOnly", "1")), QStringList({"r", "s"}));
	QCOMPARE(Count(CFilter().List("A", true).Set("ListSentOnly", "1")), 2);
	QCOMPARE(SelectIds(CFilter().List("A", true).Set("ListSentOnly", "0")), QStringList({"d", "r", "s"}));
	QCOMPARE(SelectIds(CFilter().List("A", true).Set("ListSentOnly", "1").Set("ListExcludedId", "s")), QStringList({"r"}));
	QCOMPARE(SelectIds(CFilter().List("A", true).Set("ListExcludedId", "d")), QStringList({"r", "s"}));

	// An empty ID leaves out nothing; an ID is a literal, not a part of the query
	QCOMPARE(SelectIds(CFilter().List("A", true).Set("ListExcludedId", QString())), QStringList({"d", "r", "s"}));
	QCOMPARE(SelectIds(CFilter().List("A", true).Set("ListExcludedId", "s' OR '1' = '1")), QStringList({"d", "r", "s"}));
}


void CContractSqlTest::testListPages_StableOrderAndCount()
{
	// The day of the last change of each contract; equal days are ordered by the ID
	const QList<QPair<QByteArray, int>> changes = {{"c0", 1}, {"c1", 3}, {"c2", 3}, {"c3", 2}, {"c4", 5}, {"c5", 3}, {"c6", 4}};
	for (const QPair<QByteArray, int>& change : changes){
		imtauth::CIdentifiableContractInfo contract;
		FillContract(contract, change.first, {"A", "B"});
		contract.SetUpdatedAt(s_start.addDays(change.second));
		QVERIFY(Insert(contract));
	}

	const QStringList expected = {"c4", "c6", "c1", "c2", "c5", "c3", "c0"};

	CFilter filter;
	filter.List("A", true).Set("ProductId", QString::fromUtf8(s_productId)).Sorted();
	QCOMPARE(SelectIds(filter, 0, -1, false), expected);
	QCOMPARE(Count(filter), expected.size());

	QStringList pages;
	for (int offset = 0; offset < expected.size(); offset += 3){
		const QStringList page = SelectIds(filter, offset, 3, false);
		QVERIFY(page.size() <= 3);
		pages += page;
	}

	QCOMPARE(pages, expected);
	QCOMPARE(SelectIds(filter, expected.size(), 3, false), QStringList());

	// The other product counts nothing
	CFilter otherProduct;
	otherProduct.List("A", true).Set("ProductId", QString::fromUtf8(s_otherProductId)).Sorted();
	QCOMPARE(Count(otherProduct), 0);
}


void CContractSqlTest::testAllocationIndex_FilledForAnOlderDatabase()
{
	// More than two pages of the filling
	constexpr int s_contractCount = 1101;
	constexpr int s_withoutAllocation = 7;

	QStringList expected;
	for (int index = 0; index < s_contractCount; ++index){
		const QByteArray contractId = QByteArray("c") + QByteArray::number(index).rightJustified(5, '0');
		imtauth::CIdentifiableContractInfo contract;
		FillContract(contract, contractId, {"A", "B"});
		if (index % (s_contractCount / s_withoutAllocation) != 0){
			contract.SetAllocations({MakeAllocation("a1", "A", "B")});
			expected << QStringLiteral("%1:a1:ProductP:A:B").arg(QString::fromUtf8(contractId));
		}

		QVERIFY(Insert(contract));
	}

	imtauth::CIdentifiableContractInfo internal;
	FillInternalContract(internal, "i1", "X", "G1", true);
	QVERIFY(Insert(internal));
	expected << QStringLiteral("i1:i1-G1:ProductP:X:G1");

	expected.sort();
	QCOMPARE(SelectAllocationRows(), expected);
	QCOMPARE(SelectIds(CFilter().List("X", false, "G1")), QStringList({"i1"}));

	// A database of the version before the index: no permissions, and the parties without the groups
	QVERIFY(Exec(QStringLiteral(R"(DROP TABLE "TenantContractAllocations")")));
	QVERIFY(Exec(QStringLiteral(R"(DELETE FROM "TenantContractParties" WHERE "TenantId" = 'G1')")));
	QCOMPARE(SelectIds(CFilter().List("X", false, "G1")), QStringList());

	DelegatePtr upgraded;
	ConfigureDelegate(upgraded);
	QCOMPARE(SelectAllocationRows(), expected);
	QCOMPARE(SelectIds(CFilter().List("X", false, "G1")), QStringList({"i1"}));
	QCOMPARE(SelectIds(CFilter().List("A", true)).size(), s_contractCount);

	// The next start finds the index and leaves it
	QVERIFY(Exec(QStringLiteral(R"(DELETE FROM "TenantContractParties" WHERE "TenantId" = 'G1')")));
	DelegatePtr restarted;
	ConfigureDelegate(restarted);
	QCOMPARE(SelectAllocationRows().size(), expected.size());
	QCOMPARE(SelectIds(CFilter().List("X", false, "G1")), QStringList());
}


void CContractSqlTest::testStateSchedule_FilledForAnOlderDatabase()
{
	const QDateTime now = QDateTime::currentDateTimeUtc();
	imtauth::CIdentifiableContractInfo terms;
	FillInternalContract(terms, "i1", "X", "G1", true);
	terms.SetPersonalAcceptanceRequired(true);
	terms.SetValidUntil(now.addDays(1));
	imtauth::CIdentifiableContractInfo ended;
	FillInternalContract(ended, "i2", "X", "G1", true);
	ended.SetPersonalAcceptanceRequired(false);
	ended.SetValidUntil(now.addDays(-1));
	QVERIFY(Insert(terms));
	QVERIFY(Insert(ended));

	// A table of the version before the schedule; i2 was saved while it was in force
	const QString activeState = QString::number(int(imtauth::CS_ACTIVE));
	QVERIFY(Exec(QStringLiteral(
				R"(CREATE TABLE "TenantContractsOld" AS SELECT "Id", "InitiatorTenantId", "ProductId", "Number", "Name", "State", )"
				R"("SubmittedAt", "CreatedAt", "UpdatedAt", "Data" FROM "TenantContracts")")));
	QVERIFY(Exec(QStringLiteral(R"(DROP TABLE "TenantContracts")")));
	QVERIFY(Exec(QStringLiteral(R"(ALTER TABLE "TenantContractsOld" RENAME TO "TenantContracts")")));
	QVERIFY(Exec(QStringLiteral(R"(UPDATE "TenantContracts" SET "State" = %1)").arg(activeState)));

	DelegatePtr upgraded;
	ConfigureDelegate(upgraded);

	// Every stored contract has its schedule, its state of now and whether it needs the acceptance
	QCOMPARE(SelectStrings(QStringLiteral(
				R"(SELECT "Id" || ':' || "State" || ':' || "PersonalAcceptanceRequired" || ':' || CASE WHEN "EndsAt" IS NULL THEN 'open' ELSE 'ends' END )"
				R"(FROM "TenantContracts")")),
				QStringList({
							QStringLiteral("i1:%1:1:ends").arg(activeState),
							QStringLiteral("i2:%1:0:ends").arg(int(imtauth::CS_EXPIRED))}));
	QCOMPARE(SelectIds(CFilter().List("X", false, "G1")), QStringList({"i1"}));
}

void CContractSqlTest::testPartyCandidates_TheAddressBookAndTheConcludedContracts()
{
	CandidateProviderPtr provider;
	QVERIFY(SeedPartners(provider));

	// Not itself, the inactive, suspended or removed, the draft or ended contracts, the group or another product
	QCOMPARE(Candidates(provider, CandidateRequest(1)), QStringList({
				QStringLiteral("Beta GmbH:book"),
				QStringLiteral("Delta 100:contract"),
				QStringLiteral("Epsilon:contract"),
				QStringLiteral("Gamma_100%:book"),
				QStringLiteral("Kilo's:book"),
				QStringLiteral("5")}));

	imtauth::ContractPartyCandidatePage page;
	QVERIFY(provider->ListPartyCandidates(CandidateRequest(1, QString(), 0, 1), page));
	QCOMPARE(page.candidates.size(), 1);
	QCOMPARE(page.candidates.first().tenantId, TenantId(2));

	// From the other side of the address book and of the contracts
	QCOMPARE(Candidates(provider, CandidateRequest(2)), QStringList({
				QStringLiteral("Alpha:book"),
				QStringLiteral("Delta 100:contract"),
				QStringLiteral("Juliet:contract"),
				QStringLiteral("3")}));

	imtauth::ContractPartyCandidateListRequest otherProduct = CandidateRequest(1);
	otherProduct.productId = s_otherProductId;
	QCOMPARE(Candidates(provider, otherProduct), QStringList({
				QStringLiteral("Beta GmbH:book"),
				QStringLiteral("Gamma_100%:book"),
				QStringLiteral("Hotel:contract"),
				QStringLiteral("Kilo's:book"),
				QStringLiteral("4")}));

	// An organization without partners, and none
	QCOMPARE(Candidates(provider, CandidateRequest(99)), QStringList({QStringLiteral("0")}));
	imtauth::ContractPartyCandidateListRequest noOrganization = CandidateRequest(1);
	noOrganization.tenantId.clear();
	QCOMPARE(Candidates(provider, noOrganization), QStringList({QStringLiteral("0")}));
}


void CContractSqlTest::testPartyCandidates_PortionsByName()
{
	CandidateProviderPtr provider;
	QVERIFY(SeedPartners(provider));

	QCOMPARE(Candidates(provider, CandidateRequest(1, QString(), 1, 2)), QStringList({
				QStringLiteral("Delta 100:contract"),
				QStringLiteral("Epsilon:contract"),
				QStringLiteral("5")}));
	QCOMPARE(Candidates(provider, CandidateRequest(1, QString(), 4, 10)), QStringList({QStringLiteral("Kilo's:book"), QStringLiteral("5")}));
	QCOMPARE(Candidates(provider, CandidateRequest(1, QString(), 5, 10)), QStringList({QStringLiteral("5")}));

	// To the end from an offset, and the count only
	QCOMPARE(Candidates(provider, CandidateRequest(1, QString(), 3, -1)), QStringList({
				QStringLiteral("Gamma_100%:book"),
				QStringLiteral("Kilo's:book"),
				QStringLiteral("5")}));
	QCOMPARE(Candidates(provider, CandidateRequest(1, QString(), 0, 0)), QStringList({QStringLiteral("5")}));
}


void CContractSqlTest::testPartyCandidates_SearchesTheNameAsText()
{
	CandidateProviderPtr provider;
	QVERIFY(SeedPartners(provider));

	QCOMPARE(Candidates(provider, CandidateRequest(1, QStringLiteral(" gmbh "))), QStringList({QStringLiteral("Beta GmbH:book"), QStringLiteral("1")}));
	QCOMPARE(Candidates(provider, CandidateRequest(1, QStringLiteral("o's"))), QStringList({QStringLiteral("Kilo's:book"), QStringLiteral("1")}));

	// The wildcards of SQL are letters: "Delta 100" has neither "100%" nor "a_1"
	QCOMPARE(Candidates(provider, CandidateRequest(1, QStringLiteral("100%"))), QStringList({QStringLiteral("Gamma_100%:book"), QStringLiteral("1")}));
	QCOMPARE(Candidates(provider, CandidateRequest(1, QStringLiteral("A_1"))), QStringList({QStringLiteral("Gamma_100%:book"), QStringLiteral("1")}));

	// A portion of the found
	QCOMPARE(Candidates(provider, CandidateRequest(1, QStringLiteral("a"), 1, 1)), QStringList({QStringLiteral("Delta 100:contract"), QStringLiteral("3")}));

	// A candidate that is not a partner is not found by its name
	QCOMPARE(Candidates(provider, CandidateRequest(1, QStringLiteral("Juliet"))), QStringList({QStringLiteral("0")}));
}


void CContractSqlTest::testPartyCandidates_WithoutTheChosenParties()
{
	CandidateProviderPtr provider;
	QVERIFY(SeedPartners(provider));

	imtauth::ContractPartyCandidateListRequest request = CandidateRequest(1);
	request.excludedTenantIds = {TenantId(2), TenantId(4), QByteArrayLiteral("unknown")};
	QCOMPARE(Candidates(provider, request), QStringList({
				QStringLiteral("Epsilon:contract"),
				QStringLiteral("Gamma_100%:book"),
				QStringLiteral("Kilo's:book"),
				QStringLiteral("3")}));
}


void CContractSqlTest::testListFilter_WithACounterparty()
{
	imtauth::CIdentifiableContractInfo withB;
	FillContract(withB, "b", {"A", "B"});
	imtauth::CIdentifiableContractInfo withC;
	FillContract(withC, "c", {"C", "A"});
	imtauth::CIdentifiableContractInfo withBoth;
	FillContract(withBoth, "bc", {"A", "B", "C"});
	imtauth::CIdentifiableContractInfo others;
	FillContract(others, "o", {"B", "C"});
	for (const imtauth::CIdentifiableContractInfo* contractPtr : {&withB, &withC, &withBoth, &others}){
		QVERIFY(Insert(*contractPtr));
	}

	QCOMPARE(SelectIds(CFilter().List("A", true).Set("ListPartyId", "C")), QStringList({"bc", "c"}));
	QCOMPARE(Count(CFilter().List("A", true).Set("ListPartyId", "C")), 2);
	QCOMPARE(SelectIds(CFilter().List("A", true).Set("ListPartyId", "B")), QStringList({"b", "bc"}));

	// No party keeps all; a party is a literal, not a part of the query
	QCOMPARE(SelectIds(CFilter().List("A", true).Set("ListPartyId", QString())), QStringList({"b", "bc", "c"}));
	QCOMPARE(SelectIds(CFilter().List("A", true).Set("ListPartyId", "B' OR '1' = '1")), QStringList());
	QCOMPARE(SelectIds(CFilter().List("A", true).Set("ListPartyId", "Z")), QStringList());
}


void CContractSqlTest::testCounterparties_TheOtherOrganizationsOfTheContracts()
{
	CounterpartyProviderPtr provider;
	QVERIFY(SeedPartners(provider));
	QVERIFY(InsertContractRow(QStringLiteral("k8"), s_productId, imtauth::CS_NEGOTIATION, {TenantId(4), TenantId(1)}));
	QVERIFY(InsertContractRow(QStringLiteral("k9"), s_productId, imtauth::CS_REJECTED, {TenantId(1), TenantId(9)}));
	QVERIFY(InsertContractRow(QStringLiteral("k10"), s_productId, imtauth::CS_CANCELLED, {TenantId(1), TenantId(10)}));
	QVERIFY(InsertContractRow(QStringLiteral("k11"), s_productId, imtauth::CS_EXPIRED, {TenantId(1), TenantId(6)}));
	QVERIFY(SetContractTimes(QStringLiteral("k1"), s_start, s_start.addDays(4)));
	QVERIFY(SetContractTimes(QStringLiteral("k8"), s_start.addDays(31), s_start.addDays(40)));

	// Not itself, the drafts, rejected or cancelled, the group or another product; the inactive ones stay, they were partners
	QCOMPARE(Counterparties(provider, CounterpartyRequest(1)), QStringList({
				QStringLiteral("Beta GmbH:1/0/0:book"),
				QStringLiteral("Delta 100:1/1/0"),
				QStringLiteral("Epsilon:1/0/0"),
				QStringLiteral("Foxtrot:0/0/1:book:inactive"),
				QStringLiteral("Golf:0/0/1"),
				QStringLiteral("5")}));

	// Since the first contract was sent, changed with the last one
	imtauth::CounterpartyPage page;
	QVERIFY(provider->ListCounterparties(CounterpartyRequest(1, QStringLiteral("Delta")), page));
	QCOMPARE(page.counterparties.size(), 1);
	QCOMPARE(page.counterparties.first().tenantId, TenantId(4));
	QCOMPARE(page.counterparties.first().since, s_start);
	QCOMPARE(page.counterparties.first().lastChangedAt, s_start.addDays(40));
	QVERIFY(provider->ListCounterparties(CounterpartyRequest(1, QStringLiteral("Golf")), page));
	QVERIFY(!page.counterparties.first().since.isValid());

	// From the other side
	QCOMPARE(Counterparties(provider, CounterpartyRequest(2)), QStringList({
				QStringLiteral("Alpha:1/0/0:book"),
				QStringLiteral("Delta 100:1/0/0"),
				QStringLiteral("Juliet:1/0/0"),
				QStringLiteral("3")}));

	imtauth::CounterpartyListRequest otherProduct = CounterpartyRequest(1);
	otherProduct.productId = s_otherProductId;
	QCOMPARE(Counterparties(provider, otherProduct), QStringList({QStringLiteral("Hotel:1/0/0"), QStringLiteral("1")}));

	// No product: every product
	imtauth::CounterpartyListRequest everyProduct = CounterpartyRequest(1);
	everyProduct.productId.clear();
	QCOMPARE(Counterparties(provider, everyProduct).last(), QStringLiteral("6"));

	// An organization without contracts, and none
	QCOMPARE(Counterparties(provider, CounterpartyRequest(99)), QStringList({QStringLiteral("0")}));
	imtauth::CounterpartyListRequest noOrganization = CounterpartyRequest(1);
	noOrganization.tenantId.clear();
	QCOMPARE(Counterparties(provider, noOrganization), QStringList({QStringLiteral("0")}));

	// The stored state is the one of the last save: Epsilon's contract ended by its date since, Delta's came into force
	const QDateTime now = QDateTime::currentDateTimeUtc();
	QVERIFY(SetSchedule(QStringLiteral("k2"), s_start, now.addDays(-1), imtauth::CS_EXPIRED));
	QVERIFY(SetSchedule(QStringLiteral("k1"), now.addDays(-1), QDateTime(), imtauth::CS_ACTIVE));
	QVERIFY(SetSchedule(QStringLiteral("k11"), s_start, now.addDays(-1), imtauth::CS_EXPIRED));
	QCOMPARE(Counterparties(provider, CounterpartyRequest(1)), QStringList({
				QStringLiteral("Beta GmbH:1/0/0:book"),
				QStringLiteral("Delta 100:1/1/0"),
				QStringLiteral("Epsilon:0/0/1"),
				QStringLiteral("Foxtrot:0/0/1:book:inactive"),
				QStringLiteral("Golf:0/0/1"),
				QStringLiteral("5")}));
	imtauth::CounterpartyListRequest activeOnly = CounterpartyRequest(1);
	activeOnly.activeOnly = true;
	QCOMPARE(Counterparties(provider, activeOnly), QStringList({
				QStringLiteral("Beta GmbH:1/0/0:book"),
				QStringLiteral("Delta 100:1/1/0"),
				QStringLiteral("2")}));

	// A contract whose end is still to come stays in force
	QVERIFY(SetSchedule(QStringLiteral("k2"), s_start, now.addDays(30), imtauth::CS_EXPIRED));
	QCOMPARE(Counterparties(provider, activeOnly).constLast(), QStringLiteral("3"));
}


void CContractSqlTest::testCounterparties_PortionsSearchAndActiveOnly()
{
	CounterpartyProviderPtr provider;
	QVERIFY(SeedPartners(provider));
	QVERIFY(InsertContractRow(QStringLiteral("k8"), s_productId, imtauth::CS_SIGNING, {TenantId(1), TenantId(3)}));

	QCOMPARE(Counterparties(provider, CounterpartyRequest(1, QString(), 1, 2)), QStringList({
				QStringLiteral("Delta 100:1/0/0"),
				QStringLiteral("Epsilon:1/0/0"),
				QStringLiteral("5")}));
	QCOMPARE(Counterparties(provider, CounterpartyRequest(1, QString(), 4, 10)), QStringList({QStringLiteral("Golf:0/0/1"), QStringLiteral("5")}));
	QCOMPARE(Counterparties(provider, CounterpartyRequest(1, QString(), 5, 10)), QStringList({QStringLiteral("5")}));
	QCOMPARE(Counterparties(provider, CounterpartyRequest(1, QString(), 3, -1)), QStringList({
				QStringLiteral("Gamma_100%:0/1/0:book"),
				QStringLiteral("Golf:0/0/1"),
				QStringLiteral("5")}));
	QCOMPARE(Counterparties(provider, CounterpartyRequest(1, QString(), 0, 0)), QStringList({QStringLiteral("5")}));

	// The wildcards of SQL are letters
	QCOMPARE(Counterparties(provider, CounterpartyRequest(1, QStringLiteral(" gmbh "))), QStringList({QStringLiteral("Beta GmbH:1/0/0:book"), QStringLiteral("1")}));
	QCOMPARE(Counterparties(provider, CounterpartyRequest(1, QStringLiteral("A_1"))), QStringList({QStringLiteral("Gamma_100%:0/1/0:book"), QStringLiteral("1")}));
	QCOMPARE(Counterparties(provider, CounterpartyRequest(1, QStringLiteral("100%"))), QStringList({QStringLiteral("Gamma_100%:0/1/0:book"), QStringLiteral("1")}));
	QCOMPARE(Counterparties(provider, CounterpartyRequest(1, QStringLiteral("x' OR '1' = '1"))), QStringList({QStringLiteral("0")}));

	// Only the ones with a contract signed or in force, counted and cut alike
	imtauth::CounterpartyListRequest activeOnly = CounterpartyRequest(1, QString(), 1, 1);
	activeOnly.activeOnly = true;
	QCOMPARE(Counterparties(provider, activeOnly), QStringList({QStringLiteral("Delta 100:1/0/0"), QStringLiteral("3")}));
	activeOnly.text = QStringLiteral("a");
	activeOnly.offset = 0;
	activeOnly.count = -1;
	QCOMPARE(Counterparties(provider, activeOnly), QStringList({
				QStringLiteral("Beta GmbH:1/0/0:book"),
				QStringLiteral("Delta 100:1/0/0"),
				QStringLiteral("2")}));
}


void CContractSqlTest::testOrganizationMembers_MembersAndPendingInvitations()
{
	MemberProviderPtr provider;
	QVERIFY(SeedMembers(provider));

	QCOMPARE(Members(provider, MemberRequest(1)), QStringList({
				QStringLiteral("invited 11 by 12"),
				QStringLiteral("invited Dmitri by Boris"),
				QStringLiteral("invited Eva by Olga"),
				QStringLiteral("4 []"),
				QStringLiteral("8 []"),
				QStringLiteral("Anna_100% []"),
				QStringLiteral("Boris [ViewData]"),
				QStringLiteral("Olga [ManageMembers,ViewData]"),
				QStringLiteral("8")}));

	// The owner without a membership is a member; the invitations of the owner and of the creator are stale
	QCOMPARE(Members(provider, MemberRequest(2)), QStringList({
				QStringLiteral("invited Boris by Fedor"),
				QStringLiteral("Eva []"),
				QStringLiteral("Fedor []"),
				QStringLiteral("3")}));

	// The creator that owns the organization is its member
	QCOMPARE(Members(provider, MemberRequest(3)), QStringList({QStringLiteral("Olga [ViewData]"), QStringLiteral("1")}));

	imtauth::OrganizationMemberPage page;
	QVERIFY(provider->ListOrganizationMembers(MemberRequest(1, QStringLiteral("Eva")), page));
	QCOMPARE(page.rows.size(), 1);
	QCOMPARE(page.rows[0].kind, imtauth::OrganizationMemberRow::K_INVITATION);
	QCOMPARE(page.rows[0].invitationId, InvitationId(1));
	QCOMPARE(page.rows[0].userId, UserId(7));
	QCOMPARE(page.rows[0].invitedByUserId, UserId(1));
	QCOMPARE(page.rows[0].createdAt, QStringLiteral("2026-01-02T10:00:00.000Z"));
	QCOMPARE(page.rows[0].expiresAt, QStringLiteral("2026-01-09T10:00:00.000Z"));

	QVERIFY(provider->ListOrganizationMembers(MemberRequest(1, QStringLiteral("Olga")), page));
	QCOMPARE(page.rows.size(), 1);
	QCOMPARE(page.rows[0].kind, imtauth::OrganizationMemberRow::K_MEMBER);
	QCOMPARE(page.rows[0].userId, UserId(1));
	QCOMPARE(page.rows[0].invitationId, QByteArray());
	QCOMPARE(page.rows[0].createdAt, QString());
}


void CContractSqlTest::testOrganizationMembers_PortionsInTheOrder()
{
	MemberProviderPtr provider;
	QVERIFY(SeedMembers(provider));

	QCOMPARE(Members(provider, MemberRequest(1, QString(), 0, 3)), QStringList({
				QStringLiteral("invited 11 by 12"),
				QStringLiteral("invited Dmitri by Boris"),
				QStringLiteral("invited Eva by Olga"),
				QStringLiteral("8")}));
	QCOMPARE(Members(provider, MemberRequest(1, QString(), 3, 3)), QStringList({
				QStringLiteral("4 []"),
				QStringLiteral("8 []"),
				QStringLiteral("Anna_100% []"),
				QStringLiteral("8")}));

	// The rest without a count
	QCOMPARE(Members(provider, MemberRequest(1, QString(), 6)), QStringList({
				QStringLiteral("Boris [ViewData]"),
				QStringLiteral("Olga [ManageMembers,ViewData]"),
				QStringLiteral("8")}));

	// Only the count
	QCOMPARE(Members(provider, MemberRequest(1, QString(), 0, 0)), QStringList({QStringLiteral("8")}));
	QCOMPARE(Members(provider, MemberRequest(1, QString(), 8, 5)), QStringList({QStringLiteral("8")}));
}


void CContractSqlTest::testOrganizationMembers_SearchesTheNameAsText()
{
	MemberProviderPtr provider;
	QVERIFY(SeedMembers(provider));

	QCOMPARE(Members(provider, MemberRequest(1, QStringLiteral("bOR"))), QStringList({QStringLiteral("Boris [ViewData]"), QStringLiteral("1")}));
	QCOMPARE(Members(provider, MemberRequest(1, QStringLiteral("e"))), QStringList({QStringLiteral("invited Eva by Olga"), QStringLiteral("1")}));
	QCOMPARE(Members(provider, MemberRequest(1, QStringLiteral("_100%"))), QStringList({QStringLiteral("Anna_100% []"), QStringLiteral("1")}));
	QCOMPARE(Members(provider, MemberRequest(1, QStringLiteral("%"))), QStringList({QStringLiteral("Anna_100% []"), QStringLiteral("1")}));
	QCOMPARE(Members(provider, MemberRequest(1, QStringLiteral("_"))), QStringList({QStringLiteral("Anna_100% []"), QStringLiteral("1")}));
	QCOMPARE(Members(provider, MemberRequest(1, QStringLiteral("'"))), QStringList({QStringLiteral("0")}));

	// A text like a place marker of the statement is a text
	QVERIFY(Exec(QStringLiteral(R"(UPDATE "Users" SET "Name" = 'Boris %5' WHERE "Name" = 'Boris')")));
	for (const QString& text : {QStringLiteral("%5"), QStringLiteral("s %5")}){
		QCOMPARE(Members(provider, MemberRequest(1, text)), QStringList({QStringLiteral("Boris %5 [ViewData]"), QStringLiteral("1")}));
	}

	// An older version of a user is not its name
	QCOMPARE(Members(provider, MemberRequest(1, QStringLiteral("Old"))), QStringList({QStringLiteral("0")}));

	// A user without a name is found by its ID
	QCOMPARE(Members(provider, MemberRequest(1, QStringLiteral("A000"), 1, 1)), QStringList({QStringLiteral("4 []"), QStringLiteral("3")}));
}


void CContractSqlTest::testOrganizationMembers_OnlyMembersOrOnlyTheChosenUsers()
{
	MemberProviderPtr provider;
	QVERIFY(SeedMembers(provider));

	imtauth::OrganizationMemberListRequest request = MemberRequest(1);
	request.isMembersOnly = true;
	QCOMPARE(Members(provider, request), QStringList({
				QStringLiteral("4 []"),
				QStringLiteral("8 []"),
				QStringLiteral("Anna_100% []"),
				QStringLiteral("Boris [ViewData]"),
				QStringLiteral("Olga [ManageMembers,ViewData]"),
				QStringLiteral("5")}));

	request = MemberRequest(2);
	request.isMembersOnly = true;
	QCOMPARE(Members(provider, request), QStringList({QStringLiteral("Eva []"), QStringLiteral("Fedor []"), QStringLiteral("2")}));

	// The names of chosen users, whether they are members or invited
	request = MemberRequest(1);
	request.userIds = {UserId(7), UserId(3), UserId(99)};
	QCOMPARE(Members(provider, request), QStringList({QStringLiteral("invited Eva by Olga"), QStringLiteral("Boris [ViewData]"), QStringLiteral("2")}));

	// Both conditions hold
	request.text = QStringLiteral("eva");
	QCOMPARE(Members(provider, request), QStringList({QStringLiteral("invited Eva by Olga"), QStringLiteral("1")}));

	request.text.clear();
	request.isMembersOnly = true;
	QCOMPARE(Members(provider, request), QStringList({QStringLiteral("Boris [ViewData]"), QStringLiteral("1")}));

	request.userIds = {QByteArrayLiteral("x'y")};
	QCOMPARE(Members(provider, request), QStringList({QStringLiteral("0")}));
}


void CContractSqlTest::testOrganizationMembers_NoOrganizationNoPeople()
{
	MemberProviderPtr provider;
	QVERIFY(SeedMembers(provider));

	QCOMPARE(Members(provider, MemberRequest(99)), QStringList({QStringLiteral("0")}));

	imtauth::OrganizationMemberListRequest request = MemberRequest(1);
	request.tenantId = QByteArrayLiteral("Alpha");
	QCOMPARE(Members(provider, request), QStringList({QStringLiteral("0")}));

	request.tenantId.clear();
	QCOMPARE(Members(provider, request), QStringList({QStringLiteral("0")}));
}



// Runs a table script of the imtauthdb resources statement by statement, as CTenantDbDelegateComp does on SQLite
bool ExecScript(const QString& resourcePath)
{
	QFile scriptFile(resourcePath);
	if (!scriptFile.open(QFile::ReadOnly)){
		qWarning() << resourcePath << "could not be loaded";

		return false;
	}

	const QList<QByteArray> statements = scriptFile.readAll().split(';');
	for (const QByteArray& statement : statements){
		const QString text = QString::fromUtf8(statement).trimmed();
		if (!text.isEmpty() && !Exec(text)){
			return false;
		}
	}

	return true;
}


// "name unique partial (columns)" of every index of the table but its primary key
QStringList Indexes(const QString& tableName)
{
	return SelectStrings(QStringLiteral(
				R"(SELECT il."name" || ' ' || il."unique" || ' ' || il."partial" || ' (' || )"
				R"((SELECT group_concat("name", ',') FROM (SELECT ii."name" FROM pragma_index_info(il."name") ii ORDER BY ii."seqno")) || ')' )"
				R"(FROM pragma_index_list('%1') il WHERE il."origin" <> 'pk')").arg(tableName));
}


void CContractSqlTest::testOrganizationMembers_SqliteTablesAreIndexed()
{
	if (s_enginePtr->GetDatabaseDriverId() == QByteArrayLiteral("QPSQL")){
		QSKIP("The SQLite table scripts");
	}

	QVERIFY(Exec(QStringLiteral(R"(DROP TABLE IF EXISTS "TenantInvitations")")));
	QVERIFY(Exec(QStringLiteral(R"(DROP TABLE IF EXISTS "TenantMemberships")")));
	QVERIFY(ExecScript(QStringLiteral(":/SQL/SQLite/CreateTenantMembershipsTable.sql")));
	QVERIFY(ExecScript(QStringLiteral(":/SQL/SQLite/CreateTenantInvitationsTable.sql")));

	QCOMPARE(Indexes(QStringLiteral("TenantMemberships")), QStringList({
				QStringLiteral("IX_TenantMemberships_TenantId 0 0 (TenantId)"),
				QStringLiteral("IX_TenantMemberships_UserId 0 0 (UserId)"),
				QStringLiteral("sqlite_autoindex_TenantMemberships_2 1 0 (UserId,TenantId)")}));
	QCOMPARE(Indexes(QStringLiteral("TenantInvitations")), QStringList({
				QStringLiteral("IdxTenantInvitationsTenantId 0 0 (TenantId)"),
				QStringLiteral("IdxTenantInvitationsUserId 0 0 (UserId)"),
				QStringLiteral("UqTenantInvitationsPending 1 1 (TenantId,UserId)")}));

	// One membership of a user in an organization and one pending invitation; answered invitations repeat
	QVERIFY(Exec(QStringLiteral(R"(INSERT INTO "TenantMemberships" ("UserId", "TenantId") VALUES ('U', 'T'))")));
	QVERIFY(!Exec(QStringLiteral(R"(INSERT INTO "TenantMemberships" ("UserId", "TenantId") VALUES ('U', 'T'))")));
	QVERIFY(Exec(QStringLiteral(R"(INSERT INTO "TenantMemberships" ("UserId", "TenantId") VALUES ('U', 'T2'))")));

	const QString invitation = QStringLiteral(
				R"(INSERT INTO "TenantInvitations" ("Id", "UserId", "TenantId", "Status", "InvitedByUserId", "CreatedAt", "UpdatedAt") )"
				R"(VALUES ('%1', 'U', 'T', %2, 'O', '2026-01-01', '2026-01-01'))");
	QVERIFY(Exec(invitation.arg(QStringLiteral("I1")).arg(0)));
	QVERIFY(!Exec(invitation.arg(QStringLiteral("I2")).arg(0)));
	QVERIFY(Exec(invitation.arg(QStringLiteral("I3")).arg(2)));
	QVERIFY(Exec(invitation.arg(QStringLiteral("I4")).arg(2)));
}


namespace
{


/**
	The users delegate on the plain table of the users of the test, telling its bindings of the creating organization.
*/
class CTestUserDelegateComp: public imtauthdb::CUserDatabaseDelegateComp
{
public:
	typedef imtauthdb::CUserDatabaseDelegateComp BaseClass;

	I_BEGIN_COMPONENT(CTestUserDelegateComp);
	I_END_COMPONENT;

	QString GetTenantFilter(const QByteArray& tenantId, imtauth::TenantFilterMode filterMode) const
	{
		return CreateTenantBindingFilterQuery(tenantId, filterMode);
	}

	QByteArray GetBindingInsert(const QByteArray& tenantId, const QByteArray& userId, const imtbase::IOperationContext* operationContextPtr) const
	{
		return CreateTenantBindingInsertQuery(tenantId, userId, operationContextPtr);
	}

	QByteArray GetBindingDelete(const QByteArrayList& userIds) const
	{
		return CreateTenantBindingDeleteQuery(userIds);
	}

protected:
	// reimplemented (imtdb::CSqlDatabaseObjectDelegateCompBase)
	virtual bool CreateTableIfNeeded() override
	{
		// The users table of the test is not the one of the documents
		return true;
	}
};


// The organization creates the user as a document saved in its session
bool CreateUserIn(CTestUserDelegateComp& delegate, int tenantNumber, int userNumber, imtbase::TenantType tenantType = imtbase::TT_ORGANIZATION)
{
	imtbase::COperationContext operationContext;
	operationContext.SetTenantId(TenantId(tenantNumber), tenantType);

	const QByteArray query = delegate.GetBindingInsert(TenantId(tenantNumber), UserId(userNumber), &operationContext);

	return query.isEmpty() || Exec(QString::fromUtf8(query));
}


// The users the organization sees, or those hidden from it with TFM_EXCLUDE, by their numbers
QStringList UsersSeenBy(const CTestUserDelegateComp& delegate, int tenantNumber, imtauth::TenantFilterMode filterMode = imtauth::TFM_INCLUDE)
{
	const QString filter = delegate.GetTenantFilter(TenantId(tenantNumber), filterMode);
	const QStringList ids = SelectStrings(QStringLiteral(R"(SELECT CAST(root."DocumentId" AS TEXT) FROM "Users" root WHERE root."State" = 'Active' AND %1)").arg(filter));

	QStringList retVal;
	for (const QString& id : ids){
		retVal << QString::number(id.mid(id.lastIndexOf(QLatin1Char('-')) + 1).toInt());
	}
	retVal.sort();

	return retVal;
}


} // anonymous namespace


void CContractSqlTest::testTenantPermissions_FailedReadIsNotAnEmptyList()
{
	QVERIFY(Exec(QStringLiteral(R"(CREATE TEMP TABLE "TestTenantPermissions" ("TenantId" TEXT, "PermissionId" TEXT))")));

	icomp::TSimComponentsFactory<imtauth::CTenantInfoComp> tenantFactory;
	icomp::TSimSharedComponentPtr<imtauthdb::CTenantDbDelegateComp> delegate;
	delegate->SetRef("DatabaseEngine", s_fixturePtr->engine);
	delegate->SetFactory("TenantFactory", &tenantFactory);
	delegate->SetIdAttr("TableName", "TestTenants");
	delegate->SetIdAttr("ObjectIdColumn", "Id");
	delegate->SetIdAttr("PermissionsTableName", "TestTenantPermissions");
	delegate->SetBoolAttr("AutoCreateTable", false);
	delegate->SetBoolAttr("AutoCreatePermissionsTable", false);
	delegate->SetBoolAttr("AutoCreateMembershipsTable", false);
	delegate->SetBoolAttr("AutoCreateInvitationsTable", false);
	delegate->SetBoolAttr("AutoCreateConnectionsTable", false);
	delegate->InitComponent();

	QSqlQuery query = s_enginePtr->ExecSqlQuery(R"(SELECT 'A' AS "Id")");
	QVERIFY(query.next());
	const QSqlRecord record = query.record();
	query.finish();
	QVERIFY(delegate->CreateObjectFromRecord(record).IsValid());

	QVERIFY(Exec(QStringLiteral(R"(INSERT INTO "TestTenantPermissions" VALUES ('A', '/Devices/View'))")));
	s_enginePtr->SetFailingQuery("SELECT", "TestTenantPermissions");
	QVERIFY(!delegate->CreateObjectFromRecord(record).IsValid());
	s_enginePtr->SetFailingQuery(QByteArray(), QByteArray());

	const istd::IChangeableUniquePtr dataPtr = delegate->CreateObjectFromRecord(record);
	const auto* tenantPtr = dynamic_cast<const imtauth::ITenantInfo*>(dataPtr.GetPtr());
	QVERIFY(tenantPtr != nullptr);
	QCOMPARE(tenantPtr->GetTenantPermissions(), QByteArrayList({"/Devices/View"}));

	if (s_enginePtr->GetDatabaseDriverId() == "QSQLITE"){
		// SQLite reports this overflow only when fetching the second row.
		QVERIFY(Exec(QStringLiteral(R"(DROP TABLE "TestTenantPermissions")")));
		QVERIFY(Exec(QStringLiteral(R"(CREATE TEMP VIEW "TestTenantPermissions" AS
					SELECT 'A' AS "TenantId", '/Devices/View' AS "PermissionId"
					UNION ALL SELECT 'A', abs(-9223372036854775808))")));
		QVERIFY(!delegate->CreateObjectFromRecord(record).IsValid());
	}
}


void CContractSqlTest::testRemovedTenant_ItsIdIsKnown()
{
	QVERIFY(Exec(QStringLiteral(
				R"(CREATE TEMP TABLE "TestTenants" ("Id" UUID PRIMARY KEY, "Name" TEXT, "Description" TEXT, "OwnerId" TEXT, "CreatorId" TEXT, )"
				R"("IsActive" BOOLEAN, "CreatedAt" TIMESTAMP, "UpdatedAt" TIMESTAMP, "ParentTenantId" TEXT, "CreatorTenantId" TEXT))")));
	QVERIFY(Exec(QStringLiteral(R"(CREATE TEMP TABLE "TestTenants_ReservedIds" ("Id" TEXT PRIMARY KEY))")));
	QVERIFY(Exec(QStringLiteral(R"(CREATE TEMP TABLE "TestTenantPermissions" ("TenantId" TEXT, "ProductId" TEXT, "PermissionId" TEXT))")));

	icomp::TSimComponentsFactory<imtauth::CTenantInfoComp> tenantFactory;
	icomp::TSimSharedComponentPtr<imtauthdb::CTenantDbDelegateComp> delegate;
	delegate->SetRef("DatabaseEngine", s_fixturePtr->engine);
	delegate->SetFactory("TenantFactory", &tenantFactory);
	delegate->SetIdAttr("TableName", "TestTenants");
	delegate->SetIdAttr("ObjectIdColumn", "Id");
	delegate->SetIdAttr("PermissionsTableName", "TestTenantPermissions");
	delegate->SetBoolAttr("AutoCreateTable", false);
	delegate->SetBoolAttr("AutoCreatePermissionsTable", false);
	delegate->SetBoolAttr("AutoCreateMembershipsTable", false);
	delegate->SetBoolAttr("AutoCreateInvitationsTable", false);
	delegate->SetBoolAttr("AutoCreateConnectionsTable", false);
	delegate->InitComponent();

	icomp::TSimSharedComponentPtr<CTestSqlCollectionComp> collection;
	collection->SetRef("DatabaseEngine", s_fixturePtr->engine);
	collection->SetRef("ObjectDelegate", delegate);
	collection->InitComponent();

	icomp::TSimSharedComponentPtr<imtauth::CTenantManagerComp> manager;
	manager->SetRef("TenantCollection", collection);
	manager->SetFactory("TenantFactory", &tenantFactory);
	manager->InitComponent();

	const QByteArray utilityId = "11111111-1111-4111-8111-111111111111";
	const QByteArray supplierId = "abcdef01-abcd-4321-8765-1234abcdef01";
	const auto createSupplier = [&](){
		return manager->CreatePartnerTenant(
					supplierId,
					QStringLiteral("Supplier"),
					QString(),
					QByteArrayLiteral("owner"),
					utilityId,
					{"/Devices/View"});
	};

	bool isRead = false;
	QVERIFY(!manager->IsRemovedTenantId(supplierId, &isRead));
	QVERIFY(isRead);
	QCOMPARE(createSupplier(), supplierId);

	// The ID is reserved from the creation on, but it counts as removed only once the organization is gone
	QCOMPARE(SelectStrings(QStringLiteral(R"(SELECT "Id" FROM "TestTenants_ReservedIds")")), QStringList({QString(supplierId)}));
	QVERIFY(!manager->IsRemovedTenantId(supplierId, &isRead));
	QVERIFY(isRead);

	QVERIFY(manager->RemoveTenant(supplierId));
	QVERIFY(manager->IsRemovedTenantId("{" + supplierId.toUpper() + "}", &isRead));
	QVERIFY(isRead);
	QVERIFY(!manager->IsRemovedTenantId(utilityId, &isRead));
	QVERIFY(isRead);
	QVERIFY(createSupplier().isEmpty());

	// A failed read is not an answer
	s_enginePtr->SetFailingQuery("SELECT", "TestTenants_ReservedIds");
	QVERIFY(!manager->IsRemovedTenantId(supplierId, &isRead));
	QVERIFY(!isRead);
	s_enginePtr->SetFailingQuery(QByteArray(), QByteArray());
}


void CContractSqlTest::testExternalUsers_CreatedByTheOrganization()
{
	MemberProviderPtr provider;
	QVERIFY(SeedMembers(provider));
	QVERIFY(InsertUser(13, QStringLiteral("Kira")));

	icomp::TSimSharedComponentPtr<CTestUserDelegateComp> delegate;
	delegate->SetRef("DatabaseEngine", s_fixturePtr->engine);
	delegate->SetIdAttr("TableName", "Users");
	delegate->SetBoolAttr("UseTenantEntityBindings", false);
	delegate->InitComponent();

	// Alpha creates Fedor and Kira outside it, the member Anna, the disabled Zoe, the lost 10 and Dmitri, who is invited again;
	// a user of a personal space has no creator, and a binding of a membership of an older version is none of a creator
	QVERIFY(CreateUserIn(delegate.GetImpl(), 1, 5));
	QVERIFY(CreateUserIn(delegate.GetImpl(), 1, 13));
	QVERIFY(CreateUserIn(delegate.GetImpl(), 1, 2));
	QVERIFY(CreateUserIn(delegate.GetImpl(), 1, 8));
	QVERIFY(CreateUserIn(delegate.GetImpl(), 1, 10));
	QVERIFY(CreateUserIn(delegate.GetImpl(), 1, 6));
	QVERIFY(CreateUserIn(delegate.GetImpl(), 1, 1));
	QVERIFY(delegate->GetBindingInsert(TenantId(2), UserId(13), nullptr).isEmpty());
	QVERIFY(CreateUserIn(delegate.GetImpl(), 2, 3, imtbase::TT_USER));
	QVERIFY(Exec(QStringLiteral(R"(INSERT INTO "TenantEntityBindings" ("Id", "TenantId", "EntityType", "EntityId", "CreatedAt") VALUES ('legacy', '%1', 'Users', '%2', '2026-01-01'))")
				.arg(QString::fromUtf8(TenantId(2)), QString::fromUtf8(UserId(13)))));
	QCOMPARE(SelectStrings(QStringLiteral(R"(SELECT "EntityType" || ':' || "TenantType" FROM "TenantEntityBindings" WHERE "EntityId" = '%1')").arg(QString::fromUtf8(UserId(5)))),
				QStringList({QStringLiteral("CreatedUsers:0")}));

	// The external users come after the members, by name
	QCOMPARE(Members(provider, MemberRequest(1)), QStringList({
				QStringLiteral("invited 11 by 12"),
				QStringLiteral("invited Dmitri by Boris"),
				QStringLiteral("invited Eva by Olga"),
				QStringLiteral("4 []"),
				QStringLiteral("8 []"),
				QStringLiteral("Anna_100% []"),
				QStringLiteral("Boris [ViewData]"),
				QStringLiteral("Olga [ManageMembers,ViewData]"),
				QStringLiteral("external Fedor"),
				QStringLiteral("external Kira"),
				QStringLiteral("10")}));
	QCOMPARE(Members(provider, MemberRequest(1, QString(), 8, 1)), QStringList({QStringLiteral("external Fedor"), QStringLiteral("10")}));
	QCOMPARE(Members(provider, MemberRequest(1, QStringLiteral("kIR"))), QStringList({QStringLiteral("external Kira"), QStringLiteral("1")}));
	QCOMPARE(Members(provider, MemberRequest(2)), QStringList({
				QStringLiteral("invited Boris by Fedor"),
				QStringLiteral("Eva []"),
				QStringLiteral("Fedor []"),
				QStringLiteral("3")}));

	imtauth::OrganizationMemberListRequest request = MemberRequest(1);
	request.userIds = {UserId(13), UserId(1)};
	QCOMPARE(Members(provider, request), QStringList({QStringLiteral("Olga [ManageMembers,ViewData]"), QStringLiteral("external Kira"), QStringLiteral("2")}));

	// The members alone are no external users
	request.userIds.clear();
	request.isMembersOnly = true;
	QCOMPARE(Members(provider, request).constLast(), QStringLiteral("5"));

	imtauth::OrganizationMemberPage page;
	QVERIFY(provider->ListOrganizationMembers(MemberRequest(1, QStringLiteral("Fedor")), page));
	QCOMPARE(page.rows.size(), 1);
	QCOMPARE(page.rows[0].kind, imtauth::OrganizationMemberRow::K_EXTERNAL);
	QCOMPARE(page.rows[0].userId, UserId(5));
	QVERIFY(page.rows[0].organizationPermissions.isEmpty());

	// The organization sees its members, its creator and the users it created, the disabled ones apart
	QCOMPARE(UsersSeenBy(delegate.GetImpl(), 1), QStringList({
				QStringLiteral("1"), QStringLiteral("13"), QStringLiteral("2"), QStringLiteral("3"), QStringLiteral("4"),
				QStringLiteral("5"), QStringLiteral("6"), QStringLiteral("9")}));
	QCOMPARE(UsersSeenBy(delegate.GetImpl(), 2), QStringList({QStringLiteral("7"), QStringLiteral("9")}));

	// Every active user is either seen or hidden
	const int activeUserCount = SelectStrings(QStringLiteral(R"(SELECT "DocumentId" FROM "Users" WHERE "State" = 'Active')")).size();
	QCOMPARE(UsersSeenBy(delegate.GetImpl(), 1).size() + UsersSeenBy(delegate.GetImpl(), 1, imtauth::TFM_EXCLUDE).size(), activeUserCount);
	QCOMPARE(UsersSeenBy(delegate.GetImpl(), 2).size() + UsersSeenBy(delegate.GetImpl(), 2, imtauth::TFM_EXCLUDE).size(), activeUserCount);

	// A deleted user loses his creator, and only that binding
	QVERIFY(Exec(QString::fromUtf8(delegate->GetBindingDelete({UserId(13)}))));
	QCOMPARE(Members(provider, MemberRequest(1, QStringLiteral("Kira"))), QStringList({QStringLiteral("0")}));
	QCOMPARE(SelectStrings(QStringLiteral(R"(SELECT "EntityType" FROM "TenantEntityBindings" WHERE "EntityId" = '%1')").arg(QString::fromUtf8(UserId(13)))),
				QStringList({QStringLiteral("Users")}));
}


typedef icomp::TSimSharedComponentPtr<imtauthdb::CAddressBookProviderComp> AddressBookProviderPtr;


QString AddressBookTime(int days)
{
	return s_start.addDays(days).toUTC().toString(Qt::ISODateWithMs);
}


bool InsertConnectionRequest(int number, int sourceNumber, int targetNumber, imtauth::TenantConnectionRequest::Status status, const QString& message, int days)
{
	return Exec(QStringLiteral(R"(INSERT INTO "TenantConnectionRequests" ("Id", "SourceTenantId", "TargetTenantId", "Message", "Status", "CreatedAt") VALUES ('00000000-0000-4000-b000-%1', '%2', '%3', %4, %5, '%6'))")
				.arg(number, 12, 10, QLatin1Char('0'))
				.arg(QString::fromUtf8(TenantId(sourceNumber)), QString::fromUtf8(TenantId(targetNumber)), message.isNull() ? QStringLiteral("NULL") : imtdb::SqlLiteral(message))
				.arg(int(status))
				.arg(AddressBookTime(days)));
}


bool InsertAddressBookConnection(int number, int tenantANumber, int tenantBNumber, imtauth::TenantConnection::Status status, int days)
{
	return Exec(QStringLiteral(R"(INSERT INTO "TenantConnections" ("Id", "TenantAId", "TenantBId", "Status", "CreatedAt") VALUES ('00000000-0000-4000-c000-%1', '%2', '%3', %4, '%5'))")
				.arg(number, 12, 10, QLatin1Char('0'))
				.arg(QString::fromUtf8(TenantId(tenantANumber)), QString::fromUtf8(TenantId(tenantBNumber)))
				.arg(int(status))
				.arg(AddressBookTime(days)));
}


bool SetCreatorTenant(int tenantNumber, int creatorTenantNumber)
{
	return Exec(QStringLiteral(R"(UPDATE "Tenants" SET "CreatorTenantId" = '%1' WHERE "Id" = '%2')")
				.arg(QString::fromUtf8(TenantId(creatorTenantNumber)), QString::fromUtf8(TenantId(tenantNumber))));
}


/**
	The address book of the organization 1 (Alpha) in the tables of the product scripts:
	- requests to it: Golf (7) and Hotel (8) pending, Juliet (10) rejected;
	- requests from it: Delta 100 (4) and the organization 12 without a name pending, Foxtrot (6) cancelled;
	- partners: Beta GmbH (2), Gamma_100% (3, on the other side) and Kilo's (11) active, India (9) suspended, Epsilon (5) removed;
	- of others: Beta asks Gamma, Delta and Foxtrot are partners;
	- Alpha set up Gamma, and Beta set up Alpha.
*/
bool SeedAddressBook(AddressBookProviderPtr& provider)
{
	const bool isPostgres = s_enginePtr->GetDatabaseDriverId() == QByteArrayLiteral("QPSQL");
	const QString idType = isPostgres ? QStringLiteral("UUID") : QStringLiteral("TEXT");
	const QString cascade = isPostgres ? QStringLiteral(" CASCADE") : QString();

	const bool isCreated =
				Exec(QStringLiteral(R"(DROP TABLE IF EXISTS "TenantConnectionCodes")") + cascade)
				&& Exec(QStringLiteral(R"(DROP TABLE IF EXISTS "TenantConnectionRequests")") + cascade)
				&& Exec(QStringLiteral(R"(DROP TABLE IF EXISTS "TenantConnections")") + cascade)
				&& Exec(QStringLiteral(R"(DROP TABLE IF EXISTS "Tenants")") + cascade)
				&& Exec(QStringLiteral(R"(CREATE TABLE "Tenants" ("Id" %1 PRIMARY KEY, "Name" TEXT NOT NULL, "IsActive" %2 NOT NULL, "CreatorTenantId" TEXT DEFAULT NULL))")
							.arg(idType, isPostgres ? QStringLiteral("BOOLEAN") : QStringLiteral("INTEGER")))
				&& ExecScript(isPostgres ? QStringLiteral(":/SQL/Postgres/CreateTenantConnectionsTable.sql") : QStringLiteral(":/SQL/SQLite/CreateTenantConnectionsTable.sql"));
	if (!isCreated){
		return false;
	}

	typedef imtauth::TenantConnectionRequest Request;
	typedef imtauth::TenantConnection Connection;
	const bool isSeeded =
				InsertTenant(1, QStringLiteral("Alpha"))
				&& InsertTenant(2, QStringLiteral("Beta GmbH"))
				&& InsertTenant(3, QStringLiteral("Gamma_100%"))
				&& InsertTenant(4, QStringLiteral("Delta 100"))
				&& InsertTenant(5, QStringLiteral("Epsilon"))
				&& InsertTenant(6, QStringLiteral("Foxtrot"))
				&& InsertTenant(7, QStringLiteral("Golf"))
				&& InsertTenant(8, QStringLiteral("Hotel"))
				&& InsertTenant(9, QStringLiteral("India"))
				&& InsertTenant(10, QStringLiteral("Juliet"))
				&& InsertTenant(11, QStringLiteral("Kilo's"))
				&& InsertTenant(12, QString())
				&& InsertConnectionRequest(1, 8, 1, Request::S_PENDING, QStringLiteral("From Hotel"), 1)
				&& InsertConnectionRequest(2, 7, 1, Request::S_PENDING, QString(), 2)
				&& InsertConnectionRequest(3, 10, 1, Request::S_REJECTED, QStringLiteral("Declined"), 3)
				&& InsertConnectionRequest(4, 1, 4, Request::S_PENDING, QStringLiteral("Join us"), 4)
				&& InsertConnectionRequest(5, 1, 12, Request::S_PENDING, QString(), 5)
				&& InsertConnectionRequest(6, 1, 6, Request::S_CANCELED, QString(), 6)
				&& InsertConnectionRequest(7, 2, 3, Request::S_PENDING, QString(), 7)
				&& InsertAddressBookConnection(1, 1, 2, Connection::S_ACTIVE, 10)
				&& InsertAddressBookConnection(2, 3, 1, Connection::S_ACTIVE, 11)
				&& InsertAddressBookConnection(3, 1, 11, Connection::S_ACTIVE, 12)
				&& InsertAddressBookConnection(4, 1, 9, Connection::S_SUSPENDED, 13)
				&& InsertAddressBookConnection(5, 5, 1, Connection::S_REMOVED, 14)
				&& InsertAddressBookConnection(6, 4, 6, Connection::S_ACTIVE, 15)
				&& SetCreatorTenant(3, 1)
				&& SetCreatorTenant(1, 2);
	if (!isSeeded){
		return false;
	}

	provider->SetRef("DatabaseEngine", s_fixturePtr->engine);
	provider->SetIdAttr("RequestsTableName", "TenantConnectionRequests");
	provider->SetIdAttr("ConnectionsTableName", "TenantConnections");
	provider->SetIdAttr("TenantsTableName", "Tenants");
	provider->InitComponent();

	return true;
}


imtauth::AddressBookListRequest AddressBookRequest(int tenantNumber, const QString& text = QString(), int offset = 0, int count = -1)
{
	imtauth::AddressBookListRequest request;
	request.tenantId = TenantId(tenantNumber);
	request.text = text;
	request.offset = offset;
	request.count = count;

	return request;
}


// The rows in their order as "in|out|partner:name[:message]", then the total count and the count of the requests to the organization
QStringList AddressBook(AddressBookProviderPtr& provider, const imtauth::AddressBookListRequest& request)
{
	imtauth::AddressBookPage page;
	if (!provider->ListAddressBook(request, page)){
		return {QStringLiteral("<failed>")};
	}

	QStringList retVal;
	for (const imtauth::AddressBookEntry& entry : std::as_const(page.entries)){
		const QString kind = entry.kind == imtauth::AddressBookEntry::K_INCOMING_REQUEST ? QStringLiteral("in")
					: entry.kind == imtauth::AddressBookEntry::K_OUTGOING_REQUEST ? QStringLiteral("out")
					: QStringLiteral("partner");
		retVal << kind + QLatin1Char(':') + entry.partnerName + (entry.message.isEmpty() ? QString() : QLatin1Char(':') + entry.message);
	}

	retVal << QString::number(page.totalCount) << QStringLiteral("in=%1").arg(page.incomingRequestCount);

	return retVal;
}


void CContractSqlTest::testAddressBook_RequestsThenPartners()
{
	AddressBookProviderPtr provider;
	QVERIFY(SeedAddressBook(provider));

	// The answers wanted first, then the requests sent, then the partners; the answered, removed and suspended ones not
	const QString unnamed = QString::fromUtf8(TenantId(12));
	QCOMPARE(AddressBook(provider, AddressBookRequest(1)), QStringList({
				QStringLiteral("in:Golf"),
				QStringLiteral("in:Hotel:From Hotel"),
				QStringLiteral("out:") + unnamed,
				QStringLiteral("out:Delta 100:Join us"),
				QStringLiteral("partner:Beta GmbH"),
				QStringLiteral("partner:Gamma_100%"),
				QStringLiteral("partner:Kilo's"),
				QStringLiteral("7"),
				QStringLiteral("in=2")}));

	// The IDs a row is answered or removed by, and since when
	imtauth::AddressBookPage page;
	QVERIFY(provider->ListAddressBook(AddressBookRequest(1, QStringLiteral("hotel")), page));
	QCOMPARE(page.entries.size(), 1);
	QCOMPARE(page.entries.first().requestId, QByteArrayLiteral("00000000-0000-4000-b000-000000000001"));
	QVERIFY(page.entries.first().connectionId.isEmpty());
	QCOMPARE(page.entries.first().partnerId, TenantId(8));
	QCOMPARE(page.entries.first().since, AddressBookTime(1));
	QVERIFY(provider->ListAddressBook(AddressBookRequest(1, QStringLiteral("gamma")), page));
	QCOMPARE(page.entries.size(), 1);
	QCOMPARE(page.entries.first().connectionId, QByteArrayLiteral("00000000-0000-4000-c000-000000000002"));
	QVERIFY(page.entries.first().requestId.isEmpty());
	QCOMPARE(page.entries.first().partnerId, TenantId(3));
	QCOMPARE(page.entries.first().since, AddressBookTime(11));

	// Alpha set up Gamma and changes its permissions; Beta did not set up Alpha's other partners, nor Alpha Beta
	QVERIFY(page.entries.first().isSetUpByOrganization);
	QVERIFY(provider->ListAddressBook(AddressBookRequest(1, QStringLiteral("beta")), page));
	QCOMPARE(page.entries.size(), 1);
	QVERIFY(!page.entries.first().isSetUpByOrganization);
	QVERIFY(provider->ListAddressBook(AddressBookRequest(3, QStringLiteral("alpha")), page));
	QCOMPARE(page.entries.size(), 1);
	QVERIFY(!page.entries.first().isSetUpByOrganization);
	QVERIFY(provider->ListAddressBook(AddressBookRequest(2, QStringLiteral("alpha")), page));
	QCOMPARE(page.entries.size(), 1);
	QVERIFY(page.entries.first().isSetUpByOrganization);

	// From the other sides
	QCOMPARE(AddressBook(provider, AddressBookRequest(2)), QStringList({
				QStringLiteral("out:Gamma_100%"),
				QStringLiteral("partner:Alpha"),
				QStringLiteral("2"),
				QStringLiteral("in=0")}));
	QCOMPARE(AddressBook(provider, AddressBookRequest(4)), QStringList({
				QStringLiteral("in:Alpha:Join us"),
				QStringLiteral("partner:Foxtrot"),
				QStringLiteral("2"),
				QStringLiteral("in=1")}));

	// An organization without an address book, and none
	QCOMPARE(AddressBook(provider, AddressBookRequest(99)), QStringList({QStringLiteral("0"), QStringLiteral("in=0")}));
	imtauth::AddressBookListRequest noOrganization = AddressBookRequest(1);
	noOrganization.tenantId.clear();
	QCOMPARE(AddressBook(provider, noOrganization), QStringList({QStringLiteral("0"), QStringLiteral("in=0")}));
}


void CContractSqlTest::testAddressBook_PortionsSearchAndChosenPartners()
{
	AddressBookProviderPtr provider;
	QVERIFY(SeedAddressBook(provider));

	QCOMPARE(AddressBook(provider, AddressBookRequest(1, QString(), 1, 2)), QStringList({
				QStringLiteral("in:Hotel:From Hotel"),
				QStringLiteral("out:") + QString::fromUtf8(TenantId(12)),
				QStringLiteral("7"),
				QStringLiteral("in=2")}));
	QCOMPARE(AddressBook(provider, AddressBookRequest(1, QString(), 6, 10)), QStringList({QStringLiteral("partner:Kilo's"), QStringLiteral("7"), QStringLiteral("in=2")}));
	QCOMPARE(AddressBook(provider, AddressBookRequest(1, QString(), 7, 10)), QStringList({QStringLiteral("7"), QStringLiteral("in=2")}));
	QCOMPARE(AddressBook(provider, AddressBookRequest(1, QString(), 5, -1)), QStringList({
				QStringLiteral("partner:Gamma_100%"),
				QStringLiteral("partner:Kilo's"),
				QStringLiteral("7"),
				QStringLiteral("in=2")}));

	// The count only, for the badge of the requests
	QCOMPARE(AddressBook(provider, AddressBookRequest(1, QString(), 0, 0)), QStringList({QStringLiteral("7"), QStringLiteral("in=2")}));

	// The name of the other organization; the wildcards of SQL are letters; the requests to it are counted whatever the search
	QCOMPARE(AddressBook(provider, AddressBookRequest(1, QStringLiteral(" gmbh "))), QStringList({QStringLiteral("partner:Beta GmbH"), QStringLiteral("1"), QStringLiteral("in=2")}));
	QCOMPARE(AddressBook(provider, AddressBookRequest(1, QStringLiteral("A_1"))), QStringList({QStringLiteral("partner:Gamma_100%"), QStringLiteral("1"), QStringLiteral("in=2")}));
	QCOMPARE(AddressBook(provider, AddressBookRequest(1, QStringLiteral("100%"))), QStringList({QStringLiteral("partner:Gamma_100%"), QStringLiteral("1"), QStringLiteral("in=2")}));
	QCOMPARE(AddressBook(provider, AddressBookRequest(1, QStringLiteral("o'"))), QStringList({QStringLiteral("partner:Kilo's"), QStringLiteral("1"), QStringLiteral("in=2")}));
	QCOMPARE(AddressBook(provider, AddressBookRequest(1, QStringLiteral("x' OR '1' = '1"))), QStringList({QStringLiteral("0"), QStringLiteral("in=2")}));
	QCOMPARE(AddressBook(provider, AddressBookRequest(1, QStringLiteral("Join"))), QStringList({QStringLiteral("0"), QStringLiteral("in=2")}));

	// The rows of the organizations a search of the directory found; an ID is a literal, not a part of the query
	imtauth::AddressBookListRequest chosen = AddressBookRequest(1);
	chosen.partnerIds = {TenantId(4), TenantId(2), TenantId(7), TenantId(9), QByteArrayLiteral("x' OR '1' = '1")};
	QCOMPARE(AddressBook(provider, chosen), QStringList({
				QStringLiteral("in:Golf"),
				QStringLiteral("out:Delta 100:Join us"),
				QStringLiteral("partner:Beta GmbH"),
				QStringLiteral("3"),
				QStringLiteral("in=2")}));
	chosen.text = QStringLiteral("e");
	QCOMPARE(AddressBook(provider, chosen), QStringList({
				QStringLiteral("out:Delta 100:Join us"),
				QStringLiteral("partner:Beta GmbH"),
				QStringLiteral("2"),
				QStringLiteral("in=2")}));
}


namespace
{


/**
	The organizations 1 to 12 of the address book.
*/
class CTestTenantManagerComp:
			public icomp::CComponentBase,
			virtual public imtauth::ITenantManager
{
public:
	typedef icomp::CComponentBase BaseClass;

	I_BEGIN_COMPONENT(CTestTenantManagerComp);
		I_REGISTER_INTERFACE(imtauth::ITenantManager);
	I_END_COMPONENT;

	// reimplemented (imtauth::ITenantManager)
	virtual QByteArrayList GetTenantIds() const override { return {}; }
	virtual imtauth::ITenantInfoUniquePtr GetTenant(const QByteArray& tenantId, bool* isReadPtr = nullptr) const override
	{
		if (isReadPtr != nullptr){
			*isReadPtr = true;
		}

		for (int number = 1; number <= 12; ++number){
			if (tenantId == TenantId(number)){
				imtauth::ITenantInfoUniquePtr tenantPtr(new imtauth::CIdentifiableTenantInfo);
				tenantPtr->SetTenantId(tenantId);

				return tenantPtr;
			}
		}

		return imtauth::ITenantInfoUniquePtr();
	}
	virtual QByteArrayList GetOwnedOrCreatedTenantIds(const QByteArray& /*userId*/, bool* /*isReadPtr*/ = nullptr) const override { return {}; }
	virtual QByteArrayList GetChildTenantIds(const QByteArray& /*tenantId*/, bool* /*isReadPtr*/ = nullptr) const override { return {}; }
	virtual QByteArrayList FindTenantIdsByName(const QString& /*tenantName*/) const override { return {}; }
	virtual QByteArrayList GetTenantPermissions(const QByteArray& /*tenantId*/) const override { return {}; }
	virtual QByteArray CreateTenant(
				const QString& /*tenantName*/,
				const QString& /*description*/ = QString(),
				const QByteArray& /*ownerId*/ = QByteArray(),
				const QByteArray& /*creatorId*/ = QByteArray(),
				const QByteArray& /*parentTenantId*/ = QByteArray()) override { return {}; }
	virtual QByteArray CreatePartnerTenant(
				const QByteArray& /*tenantId*/,
				const QString& /*tenantName*/,
				const QString& /*description*/,
				const QByteArray& /*ownerId*/,
				const QByteArray& /*creatorTenantId*/,
				const QByteArrayList& /*permissions*/) override { return {}; }
	virtual bool RemoveTenant(const QByteArray& /*tenantId*/) override { return false; }
	virtual bool UpdateTenant(
				const QByteArray& /*tenantId*/,
				const QString& /*tenantName*/,
				const QString& /*description*/,
				const QByteArray& /*ownerId*/ = QByteArray(),
				bool /*updateOwner*/ = false) override { return false; }
	virtual bool SetTenantActive(const QByteArray& /*tenantId*/, bool /*isActive*/) override { return false; }
	virtual bool SetTenantPermissions(const QByteArray& /*tenantId*/, const QByteArrayList& /*permissions*/) override { return false; }
	virtual QByteArray GetSystemTenantId() const override { return {}; }
	virtual bool EnsureSystemTenant() override { return false; }
};


/**
	Juliet (10) is listed in the directory, and an organization that does not exist any more (99).
*/
class CTestDirectoryComp:
			public icomp::CComponentBase,
			virtual public imtauth::ITenantDirectory
{
public:
	typedef icomp::CComponentBase BaseClass;

	I_BEGIN_COMPONENT(CTestDirectoryComp);
		I_REGISTER_INTERFACE(imtauth::ITenantDirectory);
	I_END_COMPONENT;

	// reimplemented (imtauth::ITenantDirectory)
	virtual imtauth::ITenantDirectoryProfileUniquePtr GetProfile(const QByteArray& tenantId) const override
	{
		imtauth::ITenantDirectoryProfileUniquePtr profilePtr(new imtauth::CTenantDirectoryProfile);
		profilePtr->SetTenantId(tenantId);
		profilePtr->SetListed(tenantId == TenantId(10) || tenantId == TenantId(99));

		return profilePtr;
	}
	virtual bool SetProfile(const imtauth::ITenantDirectoryProfile& /*profile*/, QString& /*errorMessage*/) override { return false; }
};


/**
	The connection manager keeping the events it publishes.
*/
class CTestConnectionManagerComp: public imtauthdb::CTenantConnectionRequestManagerComp
{
public:
	typedef imtauthdb::CTenantConnectionRequestManagerComp BaseClass;

	I_BEGIN_COMPONENT(CTestConnectionManagerComp);
	I_END_COMPONENT;

	/**
		The events since the last call: "<type>" or "<type>:<status>".
	*/
	QStringList TakeEvents()
	{
		QStringList retVal;
		for (const QVariantMap& event : std::as_const(m_events)){
			const QString type = event.value(imtauth::TenantEvent::s_type).toString();
			retVal << (event.contains(imtauth::TenantEvent::s_status) ? type + QLatin1Char(':') + event.value(imtauth::TenantEvent::s_status).toString() : type);
		}

		m_events.clear();

		return retVal;
	}

	// reimplemented (istd::IChangeable)
	virtual void EndChanges(const ChangeSet& changeSet) override
	{
		m_events += imtauth::TenantEvent::GetEvents(changeSet);

		BaseClass::EndChanges(changeSet);
	}

private:
	QList<QVariantMap> m_events;
};


/**
	The connection manager on the address book of SeedAddressBook.
*/
struct CConnectionManagerFixture
{
	bool Init()
	{
		if (!SeedAddressBook(addressBook)){
			return false;
		}

		tenants->InitComponent();
		directory->InitComponent();
		manager->SetRef("DatabaseEngine", s_fixturePtr->engine);
		manager->SetRef("TenantManager", tenants);
		manager->SetRef("TenantDirectory", directory);
		codesEnabled->InitComponent();
		codesEnabled->SetEnabled(true);
		manager->SetRef("ConnectionCodesEnabledParam", codesEnabled);
		manager->InitComponent();

		return true;
	}

	/// The stored state of the request, -1 when there is none
	int Status(const QByteArray& requestId)
	{
		imtauth::TenantConnectionRequest request;

		return manager->GetConnectionRequest(requestId, request) ? int(request.status) : -1;
	}

	AddressBookProviderPtr addressBook;
	icomp::TSimSharedComponentPtr<CTestTenantManagerComp> tenants;
	icomp::TSimSharedComponentPtr<CTestDirectoryComp> directory;
	icomp::TSimSharedComponentPtr<iprm::CEnableableParamComp> codesEnabled;
	icomp::TSimSharedComponentPtr<CTestConnectionManagerComp> manager;
};


QByteArray SeededRequestId(int number)
{
	return QStringLiteral("00000000-0000-4000-b000-%1").arg(number, 12, 10, QLatin1Char('0')).toUtf8();
}


QByteArray SeededConnectionId(int number)
{
	return QStringLiteral("00000000-0000-4000-c000-%1").arg(number, 12, 10, QLatin1Char('0')).toUtf8();
}


QByteArrayList SortedIds(QByteArrayList ids)
{
	std::sort(ids.begin(), ids.end());

	return ids;
}


} // anonymous namespace


void CContractSqlTest::testConnectionManager_TheCodeOfAnOrganization()
{
	CConnectionManagerFixture fixture;
	QVERIFY(fixture.Init());

	// Made at the first use and kept
	const QString code = fixture.manager->GetConnectionCode(TenantId(1));
	QCOMPARE(code.size(), 12);
	QCOMPARE(fixture.manager->GetConnectionCode(TenantId(1)), code);
	QCOMPARE(fixture.manager->FindTenantByConnectionCode(code), TenantId(1));
	QVERIFY(fixture.manager->GetAllowConnectionsByCode(TenantId(1)));
	QVERIFY(fixture.manager->GetConnectionCode(TenantId(2)) != code);

	// The old code finds nobody
	const QString newCode = fixture.manager->RegenerateConnectionCode(TenantId(1));
	QCOMPARE(newCode.size(), 12);
	QVERIFY(newCode != code);
	QCOMPARE(fixture.manager->GetConnectionCode(TenantId(1)), newCode);
	QCOMPARE(fixture.manager->FindTenantByConnectionCode(newCode), TenantId(1));
	QVERIFY(fixture.manager->FindTenantByConnectionCode(code).isEmpty());
	QVERIFY(fixture.manager->FindTenantByConnectionCode(QString()).isEmpty());
	QVERIFY(fixture.manager->FindTenantByConnectionCode(QStringLiteral("x' OR '1' = '1")).isEmpty());

	// The setting stays with a new code
	QVERIFY(fixture.manager->SetAllowConnectionsByCode(TenantId(1), false));
	QVERIFY(!fixture.manager->GetAllowConnectionsByCode(TenantId(1)));
	QVERIFY(!fixture.manager->RegenerateConnectionCode(TenantId(1)).isEmpty());
	QVERIFY(!fixture.manager->GetAllowConnectionsByCode(TenantId(1)));
	QVERIFY(fixture.manager->SetAllowConnectionsByCode(TenantId(1), true));
	QVERIFY(fixture.manager->GetAllowConnectionsByCode(TenantId(1)));

	// No organization, no code
	QVERIFY(fixture.manager->GetConnectionCode("not-a-tenant").isEmpty());
	QVERIFY(fixture.manager->RegenerateConnectionCode("not-a-tenant").isEmpty());
	QVERIFY(!fixture.manager->SetAllowConnectionsByCode("not-a-tenant", true));

	// A setting that cannot be read lets nobody in
	QVERIFY(Exec(QStringLiteral(R"(DROP TABLE "TenantConnectionCodes")")));
	QVERIFY(!fixture.manager->GetAllowConnectionsByCode(TenantId(1)));
	QVERIFY(fixture.manager->RegenerateConnectionCode(TenantId(1)).isEmpty());
}


void CContractSqlTest::testConnectionManager_TheCodesSwitchedOffForTheInstallation()
{
	CConnectionManagerFixture fixture;
	QVERIFY(fixture.Init());

	const QString code = fixture.manager->GetConnectionCode(TenantId(1));
	QVERIFY(!code.isEmpty());
	QVERIFY(fixture.manager->AreConnectionCodesEnabled());

	// The code given before works no more, and nobody gets a new one
	fixture.codesEnabled->SetEnabled(false);
	QVERIFY(!fixture.manager->AreConnectionCodesEnabled());
	QVERIFY(fixture.manager->FindTenantByConnectionCode(code).isEmpty());
	QVERIFY(fixture.manager->GetConnectionCode(TenantId(1)).isEmpty());
	QVERIFY(!fixture.manager->GetAllowConnectionsByCode(TenantId(1)));
	QVERIFY(fixture.manager->RegenerateConnectionCode(TenantId(1)).isEmpty());
	QVERIFY(!fixture.manager->SetAllowConnectionsByCode(TenantId(1), false));
	QVERIFY(fixture.manager->GetConnectionCode(TenantId(9)).isEmpty());

	QString error;
	QVERIFY(fixture.manager->CreateConnectionRequest(TenantId(9), code, QString(), &error).isEmpty());
	QCOMPARE(error, QStringLiteral("Connection codes are switched off"));

	// The organizations still connect by their contracts
	QVERIFY(!fixture.manager->EnsureConnection(TenantId(1), TenantId(9)).isEmpty());

	fixture.codesEnabled->SetEnabled(true);
	QCOMPARE(fixture.manager->GetConnectionCode(TenantId(1)), code);
	QVERIFY(fixture.manager->GetAllowConnectionsByCode(TenantId(1)));
}


void CContractSqlTest::testConnectionManager_ARequestIsMadeOrRefused()
{
	CConnectionManagerFixture fixture;
	QVERIFY(fixture.Init());

	const QString code = fixture.manager->GetConnectionCode(TenantId(1));
	fixture.manager->TakeEvents();

	// By the code; the message is a text, not a part of the query
	const QString message = QStringLiteral("It's 100%1 'us' %2; --");
	QString error;
	const QByteArray requestId = fixture.manager->CreateConnectionRequest(TenantId(9), code, message, &error);
	QVERIFY2(!requestId.isEmpty(), qPrintable(error));
	QCOMPARE(fixture.manager->TakeEvents(), QStringList({imtauth::TenantEvent::s_connectionRequestCreated + QStringLiteral(":0")}));

	imtauth::TenantConnectionRequest request;
	QVERIFY(fixture.manager->GetConnectionRequest(requestId, request));
	QCOMPARE(request.requestId, requestId);
	QCOMPARE(request.sourceTenantId, TenantId(9));
	QCOMPARE(request.targetTenantId, TenantId(1));
	QCOMPARE(request.connectionCode, code);
	QCOMPARE(request.message, message);
	QCOMPARE(request.status, imtauth::TenantConnectionRequest::S_PENDING);
	QVERIFY(QDateTime::fromString(request.createdAt, Qt::ISODateWithMs).isValid());
	QVERIFY(request.respondedAt.isEmpty());

	// One pending request of two organizations, whoever asks
	QVERIFY(fixture.manager->CreateConnectionRequest(TenantId(9), code, QString(), &error).isEmpty());
	QVERIFY(error.contains(QStringLiteral("already pending")));
	error.clear();
	QVERIFY(fixture.manager->CreateConnectionRequest(TenantId(1), fixture.manager->GetConnectionCode(TenantId(9)), QString(), &error).isEmpty());
	QVERIFY(error.contains(QStringLiteral("already pending")));

	// Partners already, whoever is the first of the connection
	error.clear();
	QVERIFY(fixture.manager->CreateConnectionRequest(TenantId(2), code, QString(), &error).isEmpty());
	QVERIFY(error.contains(QStringLiteral("already connected")));
	error.clear();
	QVERIFY(fixture.manager->CreateConnectionRequest(TenantId(3), code, QString(), &error).isEmpty());
	QVERIFY(error.contains(QStringLiteral("already connected")));

	// The own code, a wrong one, none, and a source that does not exist
	QVERIFY(fixture.manager->CreateConnectionRequest(TenantId(1), code).isEmpty());
	QVERIFY(fixture.manager->CreateConnectionRequest(TenantId(5), QStringLiteral("WRONG")).isEmpty());
	QVERIFY(fixture.manager->CreateConnectionRequest(TenantId(5), QString()).isEmpty());
	QVERIFY(fixture.manager->CreateConnectionRequest(TenantId(99), code).isEmpty());

	// By the ID only to an organization of the directory
	const QByteArray listedId = fixture.manager->CreateConnectionRequestToTenant(TenantId(1), TenantId(10), QString(), &error);
	QVERIFY2(!listedId.isEmpty(), qPrintable(error));
	QVERIFY(fixture.manager->GetConnectionRequest(listedId, request));
	QVERIFY(request.connectionCode.isEmpty());
	error.clear();
	QVERIFY(fixture.manager->CreateConnectionRequestToTenant(TenantId(1), TenantId(5), QString(), &error).isEmpty());
	QVERIFY(error.contains(QStringLiteral("not listed")));
	error.clear();
	QVERIFY(fixture.manager->CreateConnectionRequestToTenant(TenantId(1), TenantId(99), QString(), &error).isEmpty());
	QVERIFY(error.contains(QStringLiteral("Target organization not found")));
	QVERIFY(fixture.manager->CreateConnectionRequestToTenant(TenantId(10), TenantId(10)).isEmpty());

	// The code is switched off
	fixture.manager->SetAllowConnectionsByCode(TenantId(1), false);
	error.clear();
	QVERIFY(fixture.manager->CreateConnectionRequest(TenantId(5), code, QString(), &error).isEmpty());
	QVERIFY(error.contains(QStringLiteral("does not accept")));

	// Only the two requests were made: 7 are of the seed
	QCOMPARE(SelectStrings(QStringLiteral(R"(SELECT COUNT(*) FROM "TenantConnectionRequests")")), QStringList({QStringLiteral("9")}));
}


void CContractSqlTest::testConnectionManager_AnotherServerAsksAtTheSameTime()
{
	CConnectionManagerFixture fixture;
	QVERIFY(fixture.Init());

	const QString code = fixture.manager->GetConnectionCode(TenantId(1));
	fixture.manager->TakeEvents();

	// Alpha asks India on another server after India was found to have no request here
	bool isOtherStored = false;
	s_enginePtr->beforeInsert = [&isOtherStored](){
		isOtherStored = InsertConnectionRequest(20, 1, 9, imtauth::TenantConnectionRequest::S_PENDING, QString(), 20);
	};
	QString error;
	QVERIFY(fixture.manager->CreateConnectionRequest(TenantId(9), code, QString(), &error).isEmpty());
	s_enginePtr->beforeInsert = nullptr;

	QVERIFY(isOtherStored);
	QVERIFY2(error.contains(QStringLiteral("already pending")), qPrintable(error));
	QCOMPARE(fixture.manager->TakeEvents(), QStringList());
	QCOMPARE(fixture.manager->GetConnectionRequestIds(TenantId(9)), QByteArrayList({SeededRequestId(20)}));

	// An answered request does not stand in the way of the next one
	QVERIFY(fixture.manager->RejectConnectionRequest(SeededRequestId(20), TenantId(9)));
	QVERIFY2(!fixture.manager->CreateConnectionRequest(TenantId(9), code, QString(), &error).isEmpty(), qPrintable(error));
}


void CContractSqlTest::testConnectionManager_PendingDuplicatesOfAnOlderDatabase()
{
	typedef imtauth::TenantConnectionRequest Request;

	CConnectionManagerFixture fixture;
	QVERIFY(fixture.Init());

	// Before the index two servers could store requests of the same organizations, in either direction
	QVERIFY(Exec(QStringLiteral(R"(DROP INDEX "UqTenantConnectionRequestsPending")")));
	QVERIFY(InsertConnectionRequest(20, 1, 8, Request::S_PENDING, QString(), 20));
	QVERIFY(InsertConnectionRequest(21, 8, 1, Request::S_PENDING, QString(), 21));
	QVERIFY(InsertConnectionRequest(22, 8, 1, Request::S_REJECTED, QString(), 0));

	// The first use of the manager brings the tables up to date: the oldest pending request stays
	QCOMPARE(fixture.Status(SeededRequestId(1)), int(Request::S_PENDING));
	QCOMPARE(fixture.Status(SeededRequestId(20)), int(Request::S_CANCELED));
	QCOMPARE(fixture.Status(SeededRequestId(21)), int(Request::S_CANCELED));
	QCOMPARE(fixture.Status(SeededRequestId(22)), int(Request::S_REJECTED));
	QCOMPARE(fixture.Status(SeededRequestId(2)), int(Request::S_PENDING));

	imtauth::TenantConnectionRequest request;
	QVERIFY(fixture.manager->GetConnectionRequest(SeededRequestId(20), request));
	QVERIFY2(QDateTime::fromString(request.respondedAt, Qt::ISODateWithMs).isValid(), qPrintable(request.respondedAt));

	QVERIFY(!InsertConnectionRequest(23, 1, 8, Request::S_PENDING, QString(), 23));
}


void CContractSqlTest::testConnectionManager_ARequestIsAnsweredOnceByTheRightSide()
{
	CConnectionManagerFixture fixture;
	QVERIFY(fixture.Init());

	// Hotel (8) asks Alpha: Hotel and a stranger do not approve or reject, Alpha does not cancel
	const QByteArray requestId = SeededRequestId(1);
	QVERIFY(fixture.manager->ApproveConnectionRequest(requestId, TenantId(8)).isEmpty());
	QVERIFY(fixture.manager->ApproveConnectionRequest(requestId, TenantId(2)).isEmpty());
	QVERIFY(fixture.manager->ApproveConnectionRequest(requestId, QByteArray()).isEmpty());
	QVERIFY(!fixture.manager->RejectConnectionRequest(requestId, TenantId(8)));
	QVERIFY(!fixture.manager->CancelConnectionRequest(requestId, TenantId(1)));
	QCOMPARE(fixture.Status(requestId), int(imtauth::TenantConnectionRequest::S_PENDING));
	QVERIFY(!fixture.manager->AreConnected(TenantId(1), TenantId(8)));
	QCOMPARE(fixture.manager->TakeEvents(), QStringList());

	const QByteArray connectionId = fixture.manager->ApproveConnectionRequest(requestId, TenantId(1));
	QVERIFY(!connectionId.isEmpty());
	QCOMPARE(fixture.manager->TakeEvents(), QStringList({imtauth::TenantEvent::s_connectionRequestStatusChanged + QStringLiteral(":1")}));
	QCOMPARE(fixture.Status(requestId), int(imtauth::TenantConnectionRequest::S_APPROVED));
	QVERIFY(fixture.manager->AreConnected(TenantId(1), TenantId(8)));
	QVERIFY(fixture.manager->AreConnected(TenantId(8), TenantId(1)));

	imtauth::TenantConnectionRequest request;
	QVERIFY(fixture.manager->GetConnectionRequest(requestId, request));
	QVERIFY(QDateTime::fromString(request.respondedAt, Qt::ISODateWithMs).isValid());

	// An answered request keeps its answer
	QVERIFY(fixture.manager->ApproveConnectionRequest(requestId, TenantId(1)).isEmpty());
	QVERIFY(!fixture.manager->RejectConnectionRequest(requestId, TenantId(1)));
	QVERIFY(!fixture.manager->CancelConnectionRequest(requestId, TenantId(8)));
	QCOMPARE(fixture.Status(requestId), int(imtauth::TenantConnectionRequest::S_APPROVED));
	QCOMPARE(fixture.manager->TakeEvents(), QStringList());

	// Rejected by the organization asked, cancelled by the asking one: nobody is connected
	QVERIFY(fixture.manager->RejectConnectionRequest(SeededRequestId(2), TenantId(1)));
	QCOMPARE(fixture.Status(SeededRequestId(2)), int(imtauth::TenantConnectionRequest::S_REJECTED));
	QVERIFY(!fixture.manager->AreConnected(TenantId(1), TenantId(7)));
	QVERIFY(fixture.manager->CancelConnectionRequest(SeededRequestId(4), TenantId(1)));
	QCOMPARE(fixture.Status(SeededRequestId(4)), int(imtauth::TenantConnectionRequest::S_CANCELED));
	QVERIFY(!fixture.manager->AreConnected(TenantId(1), TenantId(4)));
	QCOMPARE(fixture.manager->TakeEvents(), QStringList({
				imtauth::TenantEvent::s_connectionRequestStatusChanged + QStringLiteral(":2"),
				imtauth::TenantEvent::s_connectionRequestStatusChanged + QStringLiteral(":3")}));
}


void CContractSqlTest::testConnectionManager_AnotherAnswerComesDuringTheApproval()
{
	CConnectionManagerFixture fixture;
	QVERIFY(fixture.Init());

	// Another server cancels the request after it was read here and before it is approved
	const QByteArray requestId = SeededRequestId(1);
	int answerCount = 0;
	s_enginePtr->beforeTransaction = [&answerCount, &requestId](){
		if (Exec(QStringLiteral(R"(UPDATE "TenantConnectionRequests" SET "Status" = 3 WHERE "Id" = '%1')").arg(QString::fromUtf8(requestId)))){
			++answerCount;
		}
	};
	QVERIFY(fixture.manager->ApproveConnectionRequest(requestId, TenantId(1)).isEmpty());
	s_enginePtr->beforeTransaction = nullptr;

	QCOMPARE(answerCount, 1);
	QCOMPARE(fixture.Status(requestId), int(imtauth::TenantConnectionRequest::S_CANCELED));
	QVERIFY(!fixture.manager->AreConnected(TenantId(1), TenantId(8)));
	QCOMPARE(fixture.manager->TakeEvents(), QStringList());

	// The connection cannot be written: the request stays pending
	QVERIFY(Exec(QStringLiteral(R"(ALTER TABLE "TenantConnections" RENAME TO "HiddenConnections")")));
	QVERIFY(fixture.manager->ApproveConnectionRequest(SeededRequestId(2), TenantId(1)).isEmpty());
	QVERIFY(Exec(QStringLiteral(R"(ALTER TABLE "HiddenConnections" RENAME TO "TenantConnections")")));
	QCOMPARE(fixture.Status(SeededRequestId(2)), int(imtauth::TenantConnectionRequest::S_PENDING));
	QCOMPARE(fixture.manager->TakeEvents(), QStringList());

	QVERIFY(!fixture.manager->ApproveConnectionRequest(SeededRequestId(2), TenantId(1)).isEmpty());
}


void CContractSqlTest::testConnectionManager_TheConnectionsOfAnOrganization()
{
	CConnectionManagerFixture fixture;
	QVERIFY(fixture.Init());

	// The active ones of both sides, the oldest first
	QCOMPARE(fixture.manager->GetConnectionIds(TenantId(1)), QByteArrayList({SeededConnectionId(1), SeededConnectionId(2), SeededConnectionId(3)}));
	QCOMPARE(SortedIds(fixture.manager->GetConnectedTenantIds(TenantId(1))), QByteArrayList({TenantId(2), TenantId(3), TenantId(11)}));
	QCOMPARE(fixture.manager->GetConnectedTenantIds(TenantId(3)), QByteArrayList({TenantId(1)}));
	QCOMPARE(fixture.manager->GetConnectionRequestIds(TenantId(3)), QByteArrayList({SeededRequestId(7)}));
	QCOMPARE(fixture.manager->GetConnectionRequestIds(TenantId(1)).size(), 6);
	QVERIFY(!fixture.manager->AreConnected(TenantId(1), TenantId(9)));
	QVERIFY(!fixture.manager->AreConnected(TenantId(1), TenantId(5)));

	imtauth::TenantConnection connection;
	QVERIFY(fixture.manager->GetConnection(SeededConnectionId(2), connection));
	QCOMPARE(connection.connectionId, SeededConnectionId(2));
	QCOMPARE(connection.tenantAId, TenantId(3));
	QCOMPARE(connection.tenantBId, TenantId(1));
	QCOMPARE(connection.status, imtauth::TenantConnection::S_ACTIVE);
	QCOMPARE(connection.createdAt, AddressBookTime(11));

	// Removed by a side of it, once
	QVERIFY(!fixture.manager->RemoveConnection(SeededConnectionId(2), TenantId(2)));
	QVERIFY(fixture.manager->AreConnected(TenantId(1), TenantId(3)));
	QCOMPARE(fixture.manager->TakeEvents(), QStringList());
	QVERIFY(fixture.manager->RemoveConnection(SeededConnectionId(2), TenantId(1)));
	QVERIFY(!fixture.manager->AreConnected(TenantId(1), TenantId(3)));
	QVERIFY(!fixture.manager->RemoveConnection(SeededConnectionId(2), TenantId(1)));
	QCOMPARE(fixture.manager->TakeEvents(), QStringList({imtauth::TenantEvent::s_connectionRemoved}));

	// Connected again: the same connection whichever side comes first, and an active one is kept
	QCOMPARE(fixture.manager->EnsureConnection(TenantId(1), TenantId(3)), SeededConnectionId(2));
	QVERIFY(fixture.manager->AreConnected(TenantId(3), TenantId(1)));
	QCOMPARE(fixture.manager->EnsureConnection(TenantId(3), TenantId(1)), SeededConnectionId(2));
	const QByteArray newId = fixture.manager->EnsureConnection(TenantId(12), TenantId(7));
	QVERIFY(!newId.isEmpty());
	QCOMPARE(fixture.manager->EnsureConnection(TenantId(7), TenantId(12)), newId);
	QVERIFY(fixture.manager->EnsureConnection(TenantId(7), TenantId(7)).isEmpty());
	QCOMPARE(SelectStrings(QStringLiteral(R"(SELECT COUNT(*) FROM "TenantConnections")")), QStringList({QStringLiteral("7")}));

	// What is no ID matches nothing
	QVERIFY(fixture.manager->GetConnectionIds("not-a-tenant").isEmpty());
	QVERIFY(fixture.manager->GetConnectionIds(QByteArray()).isEmpty());
	QVERIFY(fixture.manager->GetConnectedTenantIds("not-a-tenant").isEmpty());
	QVERIFY(fixture.manager->GetConnectionRequestIds("not-a-tenant").isEmpty());
	QVERIFY(!fixture.manager->GetConnection("not-a-connection", connection));
	imtauth::TenantConnectionRequest request;
	QVERIFY(!fixture.manager->GetConnectionRequest(QByteArray(), request));
	QVERIFY(!fixture.manager->AreConnected("not-a-tenant", TenantId(1)));
	QVERIFY(fixture.manager->EnsureConnection("not-a-tenant", TenantId(1)).isEmpty());
}


namespace
{


typedef icomp::TSimSharedComponentPtr<imtauthdb::CContractAudienceComp> AudiencePtr;


// The number of the test user with the ID
QString UserNumber(const QByteArray& userId)
{
	return QString::number(userId.mid(userId.lastIndexOf('-') + 1).toInt());
}


QStringList UserNumbers(const QByteArrayList& userIds)
{
	QStringList retVal;
	for (const QByteArray& userId : userIds){
		retVal << UserNumber(userId);
	}

	return retVal;
}


QByteArrayList UserIds(std::initializer_list<int> numbers)
{
	QByteArrayList retVal;
	for (int number : numbers){
		retVal << UserId(number);
	}

	return retVal;
}


/**
	The people of SeedMembers with what the lists need: logins and e-mails, the users Alpha created (Fedor and Kira, 13)
	and the table of the answers. Olga's login is "olga", Boris' "boris"; Fedor's e-mail is fedor@example.org, Eva and Kira
	share shared@example.org.
*/
bool SeedAudience(MemberProviderPtr& provider, AudiencePtr& audience)
{
	const bool isPostgres = s_enginePtr->GetDatabaseDriverId() == QByteArrayLiteral("QPSQL");
	auto setKeys = [](int userNumber, const QByteArray& login, const QString& mail){
		return Exec(QStringLiteral(R"(UPDATE "Users" SET "LoginKey" = %1, "MailKey" = %2 WHERE "DocumentId" = '%3')")
					.arg(
								imtdb::SqlLiteral(imtauth::UserIdentifiers::CreateIdentifierKey(login)),
								imtdb::SqlLiteral(imtauth::UserIdentifiers::CreateMailKey(mail)),
								QString::fromUtf8(UserId(userNumber))));
	};
	auto createdBy = [](int tenantNumber, int userNumber){
		return Exec(QStringLiteral(R"(INSERT INTO "TenantEntityBindings" ("Id", "TenantId", "EntityType", "EntityId", "CreatedAt") VALUES ('b%1-%2', '%3', 'CreatedUsers', '%4', '2026-01-01'))")
					.arg(QString::number(tenantNumber), QString::number(userNumber), QString::fromUtf8(TenantId(tenantNumber)), QString::fromUtf8(UserId(userNumber))));
	};

	const bool isSeeded = SeedMembers(provider)
				&& InsertUser(13, QStringLiteral("Kira"))
				&& Exec(QStringLiteral(R"(ALTER TABLE "Users" ADD COLUMN "LoginKey" TEXT)"))
				&& Exec(QStringLiteral(R"(ALTER TABLE "Users" ADD COLUMN "MailKey" TEXT)"))
				&& setKeys(1, "olga", QString())
				&& setKeys(3, "boris", QString())
				&& setKeys(5, "fedor", QStringLiteral("fedor@example.org"))
				&& setKeys(7, "eva", QStringLiteral("shared@example.org"))
				&& setKeys(13, "kira", QStringLiteral("Shared@Example.org"))
				&& createdBy(1, 5)
				&& createdBy(1, 13)
				&& createdBy(2, 3)
				&& Exec(QStringLiteral(R"(DROP TABLE IF EXISTS "ContractMemberAcceptances")"))
				&& Exec(QStringLiteral(
							R"(CREATE TABLE "ContractMemberAcceptances" ("Id" TEXT PRIMARY KEY, "ContractId" TEXT NOT NULL, "UserId" TEXT NOT NULL, )"
							R"("IsAccepted" INTEGER NOT NULL DEFAULT 0, "AnsweredAt" %1, "Data" TEXT))")
							.arg(isPostgres ? QStringLiteral("TIMESTAMP") : QStringLiteral("TEXT")));
	if (!isSeeded){
		return false;
	}

	audience->SetRef("DatabaseEngine", s_fixturePtr->engine);
	audience->InitComponent();

	return true;
}


/**
	The answer of a user, with the reason in the document of the acceptance as the contract manager writes it.
*/
bool Answer(const QByteArray& contractId, int userNumber, bool isAccepted, const QString& comment = QString())
{
	const QString data = comment.isEmpty() ? QStringLiteral("NULL") : QStringLiteral(R"('{"Comment":"%1"}')").arg(comment);

	return Exec(QStringLiteral(R"(INSERT INTO "ContractMemberAcceptances" ("Id", "ContractId", "UserId", "IsAccepted", "AnsweredAt", "Data") VALUES ('%1.%2', '%1', '%2', %3, '2026-01-05T10:00:00', %4))")
				.arg(QString::fromUtf8(contractId), QString::fromUtf8(UserId(userNumber)), isAccepted ? QStringLiteral("1") : QStringLiteral("0"), data));
}


imtauth::ContractAudienceAddRequest AddRequest(const QByteArray& contractId, std::initializer_list<int> userNumbers)
{
	imtauth::ContractAudienceAddRequest request;
	request.contractId = contractId;
	request.tenantId = TenantId(1);
	request.addedByUserId = UserId(1);
	request.userIds = UserIds(userNumbers);

	return request;
}


/**
	What a change did: "added=<n> already=<n> removed=<n>", the users it names by their numbers, then what it did not find.
*/
QStringList Change(const imtauth::ContractAudienceChange& change)
{
	QStringList notFound;
	for (const QString& item : change.notFound){
		notFound << (item.startsWith(QStringLiteral("00000000-")) ? UserNumber(item.toUtf8()) : item);
	}

	return {
		QStringLiteral("added=%1 already=%2 removed=%3").arg(change.addedCount).arg(change.alreadyCount).arg(change.removedCount),
		QStringLiteral("users=") + UserNumbers(change.userIds).join(QLatin1Char(',')) + (change.isTruncated ? QStringLiteral("...") : QString()),
		QStringLiteral("notFound=") + notFound.join(QLatin1Char(','))};
}


/**
	A page of the list: "<name>:<answer>[:<reason>]", then "<total>/<all> accepted=<n> declined=<n>".
*/
QStringList Audience(AudiencePtr& audience, const imtauth::ContractAudienceListRequest& request)
{
	imtauth::ContractAudiencePage page;
	if (!audience->ListAudience(request, page)){
		return {QStringLiteral("<failed>")};
	}

	static const QStringList answers = {QStringLiteral("pending"), QStringLiteral("accepted"), QStringLiteral("declined")};
	QStringList retVal;
	for (const imtauth::ContractAudienceEntry& entry : page.entries){
		retVal << entry.userName + QLatin1Char(':') + answers.value(int(entry.answer)) + (entry.comment.isEmpty() ? QString() : QLatin1Char(':') + entry.comment);
	}

	retVal << QStringLiteral("%1/%2 accepted=%3 declined=%4").arg(page.totalCount).arg(page.audienceCount).arg(page.acceptedCount).arg(page.declinedCount);

	return retVal;
}


imtauth::ContractAudienceListRequest AudienceRequest(const QByteArray& contractId, const QString& text = QString(), int answer = -1, int offset = 0, int count = -1)
{
	imtauth::ContractAudienceListRequest request;
	request.contractId = contractId;
	request.text = text;
	request.answer = answer;
	request.offset = offset;
	request.count = count;

	return request;
}


} // anonymous namespace


void CContractSqlTest::testContractAudience_OnlyTheUsersOfTheOrganization()
{
	MemberProviderPtr provider;
	AudiencePtr audience;
	QVERIFY(SeedAudience(provider, audience));

	// Members and the users Alpha created; Eva of Beta, Dmitri who left, the disabled Zoe and an unknown user are none of them
	imtauth::ContractAudienceChange change;
	QVERIFY(audience->AddUsers(AddRequest("c1", {2, 5, 7, 6, 2, 8, 42}), change));
	QCOMPARE(Change(change), QStringList({QStringLiteral("added=2 already=0 removed=0"), QStringLiteral("users=2,5"), QStringLiteral("notFound=7,6,8,42")}));

	QVERIFY(audience->AddUsers(AddRequest("c1", {2, 3, 1}), change));
	QCOMPARE(Change(change), QStringList({QStringLiteral("added=2 already=1 removed=0"), QStringLiteral("users=3,1"), QStringLiteral("notFound=")}));

	// By login or e-mail, the case ignored; an e-mail of two users is nobody
	imtauth::ContractAudienceAddRequest import = AddRequest("c1", {});
	import.source = imtauth::ContractAudienceEntry::S_IMPORT;
	import.identifiers = {QStringLiteral("BORIS"), QStringLiteral(" Fedor@Example.org "), QStringLiteral("shared@example.org"), QStringLiteral("nobody"),
				QStringLiteral("Eva"), QStringLiteral("x' OR '1' = '1")};
	QVERIFY(audience->AddUsers(import, change));
	QCOMPARE(Change(change), QStringList({QStringLiteral("added=0 already=2 removed=0"), QStringLiteral("users="),
				QStringLiteral("notFound=shared@example.org,nobody,x' OR '1' = '1,Eva")}));

	// Eva of Beta exists, Nobody does not: both answers are what was asked, no ID tells the account apart
	import.identifiers = {QStringLiteral("eva"), QStringLiteral("nobody")};
	QVERIFY(audience->AddUsers(import, change));
	QCOMPARE(change.notFound, QStringList({QStringLiteral("nobody"), QStringLiteral("eva")}));

	// Every user Alpha created, in one statement: Kira is new, Fedor listed already; Boris was created by Beta
	imtauth::ContractAudienceAddRequest created = AddRequest("c1", {});
	created.source = imtauth::ContractAudienceEntry::S_CREATED_USERS;
	QVERIFY(audience->AddUsers(created, change));
	QCOMPARE(Change(change), QStringList({QStringLiteral("added=1 already=1 removed=0"), QStringLiteral("users=..."), QStringLiteral("notFound=")}));
	QVERIFY(audience->AddUsers(created, change));
	QCOMPARE(Change(change), QStringList({QStringLiteral("added=0 already=2 removed=0"), QStringLiteral("users="), QStringLiteral("notFound=")}));

	QCOMPARE(Audience(audience, AudienceRequest("c1")), QStringList({
				QStringLiteral("Anna_100%:pending"),
				QStringLiteral("Boris:pending"),
				QStringLiteral("Fedor:pending"),
				QStringLiteral("Kira:pending"),
				QStringLiteral("Olga:pending"),
				QStringLiteral("5/5 accepted=0 declined=0")}));

	// The list of another organization takes none of these users
	imtauth::ContractAudienceAddRequest gamma = AddRequest("c2", {5, 13, 1});
	gamma.tenantId = TenantId(3);
	QVERIFY(audience->AddUsers(gamma, change));
	QCOMPARE(Change(change), QStringList({QStringLiteral("added=1 already=0 removed=0"), QStringLiteral("users=1"), QStringLiteral("notFound=5,13")}));

	// An ID is a literal, not a part of the query
	QVERIFY(audience->AddUsers(AddRequest("c1') OR ('1' = '1", {2}), change));
	QCOMPARE(change.addedCount, 1);
	QCOMPARE(Audience(audience, AudienceRequest("c1")).constLast(), QStringLiteral("5/5 accepted=0 declined=0"));
}


void CContractSqlTest::testContractAudience_PagesCountsAndAnswers()
{
	MemberProviderPtr provider;
	AudiencePtr audience;
	QVERIFY(SeedAudience(provider, audience));

	imtauth::ContractAudienceChange change;
	QVERIFY(audience->AddUsers(AddRequest("c1", {1, 2, 3, 5, 13}), change));
	QCOMPARE(change.addedCount, 5);
	QVERIFY(Answer("c1", 3, true));
	QVERIFY(Answer("c1", 5, false, QStringLiteral("Not my contract")));
	QVERIFY(Answer("c2", 2, true));

	QCOMPARE(Audience(audience, AudienceRequest("c1")), QStringList({
				QStringLiteral("Anna_100%:pending"),
				QStringLiteral("Boris:accepted"),
				QStringLiteral("Fedor:declined:Not my contract"),
				QStringLiteral("Kira:pending"),
				QStringLiteral("Olga:pending"),
				QStringLiteral("5/5 accepted=1 declined=1")}));
	QCOMPARE(Audience(audience, AudienceRequest("c1", QString(), -1, 1, 2)), QStringList({
				QStringLiteral("Boris:accepted"),
				QStringLiteral("Fedor:declined:Not my contract"),
				QStringLiteral("5/5 accepted=1 declined=1")}));
	QCOMPARE(Audience(audience, AudienceRequest("c1", QString(), -1, 4, 10)), QStringList({
				QStringLiteral("Olga:pending"),
				QStringLiteral("5/5 accepted=1 declined=1")}));

	// The name ignores the case and the wildcards; the answer selects
	QCOMPARE(Audience(audience, AudienceRequest("c1", QStringLiteral("A"))), QStringList({
				QStringLiteral("Anna_100%:pending"),
				QStringLiteral("Kira:pending"),
				QStringLiteral("Olga:pending"),
				QStringLiteral("3/5 accepted=1 declined=1")}));
	QCOMPARE(Audience(audience, AudienceRequest("c1", QStringLiteral("_1"))).constFirst(), QStringLiteral("Anna_100%:pending"));
	QCOMPARE(Audience(audience, AudienceRequest("c1", QStringLiteral("%"))).size(), 2);
	QCOMPARE(Audience(audience, AudienceRequest("c1", QString(), int(imtauth::ContractAudienceEntry::A_PENDING))).constLast(),
				QStringLiteral("3/5 accepted=1 declined=1"));
	QCOMPARE(Audience(audience, AudienceRequest("c1", QString(), int(imtauth::ContractAudienceEntry::A_DECLINED))), QStringList({
				QStringLiteral("Fedor:declined:Not my contract"),
				QStringLiteral("1/5 accepted=1 declined=1")}));

	// The ones who did not answer, a page at a time by the ID
	QByteArrayList userIds;
	QVERIFY(audience->GetUnansweredUserIds("c1", true, true, QByteArray(), 2, userIds));
	QCOMPARE(UserNumbers(userIds), QStringList({QStringLiteral("1"), QStringLiteral("2")}));
	QVERIFY(audience->GetUnansweredUserIds("c1", true, true, userIds.last(), 2, userIds));
	QCOMPARE(UserNumbers(userIds), QStringList({QStringLiteral("13")}));
	QVERIFY(audience->GetUnansweredUserIds("c1", true, true, userIds.last(), 2, userIds));
	QVERIFY(userIds.isEmpty());

	// An entry that sets its own need of the acceptance overrides the contract
	QVERIFY(audience->GetUnansweredUserIds("c1", false, true, QByteArray(), 10, userIds));
	QVERIFY(userIds.isEmpty());
	QVERIFY(Exec(QStringLiteral(R"(UPDATE "ContractAudience" SET "AcceptanceRequired" = 1 WHERE "UserId" = '%1')").arg(QString::fromUtf8(UserId(1)))));
	QVERIFY(Exec(QStringLiteral(R"(UPDATE "ContractAudience" SET "AcceptanceRequired" = 0 WHERE "UserId" = '%1')").arg(QString::fromUtf8(UserId(2)))));
	QVERIFY(audience->GetUnansweredUserIds("c1", false, true, QByteArray(), 10, userIds));
	QCOMPARE(UserNumbers(userIds), QStringList({QStringLiteral("1")}));
	QVERIFY(audience->GetUnansweredUserIds("c1", true, true, QByteArray(), 10, userIds));
	QCOMPARE(UserNumbers(userIds), QStringList({QStringLiteral("1"), QStringLiteral("13")}));
	// The ones it binds without an answer are told they are included
	QVERIFY(audience->GetUnansweredUserIds("c1", false, false, QByteArray(), 10, userIds));
	QCOMPARE(UserNumbers(userIds), QStringList({QStringLiteral("2"), QStringLiteral("13")}));
	QVERIFY(audience->GetUnansweredUserIds("c1", true, false, QByteArray(), 10, userIds));
	QCOMPARE(UserNumbers(userIds), QStringList({QStringLiteral("2")}));

	// A disabled user is no longer in the list it reads
	QVERIFY(Exec(QStringLiteral(R"(UPDATE "Users" SET "State" = 'Disabled' WHERE "DocumentId" = '%1')").arg(QString::fromUtf8(UserId(13)))));
	QCOMPARE(Audience(audience, AudienceRequest("c1")).constLast(), QStringLiteral("4/4 accepted=1 declined=1"));
}


void CContractSqlTest::testContractAudience_RemovedAndAddedAgain()
{
	MemberProviderPtr provider;
	AudiencePtr audience;
	QVERIFY(SeedAudience(provider, audience));

	imtauth::ContractAudienceChange change;
	QVERIFY(audience->AddUsers(AddRequest("c1", {1, 2, 3}), change));
	imtauth::ContractAudienceAddRequest optional = AddRequest("c1", {5});
	optional.acceptanceRequired = 0;
	QVERIFY(audience->AddUsers(optional, change));

	imtauth::UserAudienceEntries entries;
	QVERIFY(audience->GetUserAudiences(UserId(5), entries));
	QCOMPARE(entries.size(), 1);
	QCOMPARE(entries[0].contractId, QByteArrayLiteral("c1"));
	QCOMPARE(entries[0].acceptanceRequired, 0);
	QVERIFY(audience->GetUserAudiences(UserId(2), entries));
	QCOMPARE(entries[0].acceptanceRequired, -1);

	QVERIFY(audience->RemoveUsers("c1", UserIds({2, 4, 2}), change));
	QCOMPARE(Change(change), QStringList({QStringLiteral("added=0 already=0 removed=1"), QStringLiteral("users=2"), QStringLiteral("notFound=")}));
	QVERIFY(audience->RemoveUsers("c1", UserIds({2}), change));
	QCOMPARE(change.removedCount, 0);

	bool isFound = true;
	int acceptanceRequired = 5;
	QVERIFY(audience->FindEntry("c1", UserId(2), isFound, acceptanceRequired));
	QVERIFY(!isFound);
	QVERIFY(audience->GetUserAudiences(UserId(2), entries));
	QVERIFY(entries.isEmpty());
	QCOMPARE(Audience(audience, AudienceRequest("c1")).constLast(), QStringLiteral("3/3 accepted=0 declined=0"));

	// The row stays as the history; the user listed again is a new entry
	QCOMPARE(SelectStrings(QStringLiteral(R"(SELECT COUNT(*) FROM "ContractAudience" WHERE "ContractId" = 'c1')")), QStringList({QStringLiteral("4")}));
	imtauth::ContractAudienceAddRequest again = AddRequest("c1", {2});
	again.acceptanceRequired = 1;
	QVERIFY(audience->AddUsers(again, change));
	QCOMPARE(Change(change), QStringList({QStringLiteral("added=1 already=0 removed=0"), QStringLiteral("users=2"), QStringLiteral("notFound=")}));
	QVERIFY(audience->FindEntry("c1", UserId(2), isFound, acceptanceRequired));
	QVERIFY(isFound);
	QCOMPARE(acceptanceRequired, 1);
	QCOMPARE(Audience(audience, AudienceRequest("c1")).constLast(), QStringLiteral("4/4 accepted=0 declined=0"));

	QByteArrayList listed;
	QVERIFY(audience->FilterAudience("c1", UserIds({1, 4, 5, 1, 13}), listed));
	QCOMPARE(UserNumbers(listed), QStringList({QStringLiteral("1"), QStringLiteral("5")}));
}


void CContractSqlTest::testContractAudience_RemovedWithItsContract()
{
	MemberProviderPtr provider;
	AudiencePtr audience;
	QVERIFY(SeedAudience(provider, audience));

	auto listedContracts = [](const QString& tableName){
		QStringList retVal;
		QSqlError sqlError;
		QSqlQuery query = s_enginePtr->ExecSqlQuery(QStringLiteral(R"(SELECT DISTINCT "ContractId" FROM "%1" ORDER BY "ContractId")").arg(tableName).toUtf8(), &sqlError);
		while (query.next()){
			retVal << query.value(0).toString();
		}

		return retVal;
	};
	const QString lists = QStringLiteral("ContractAudience");
	const QString revisionsTable = QStringLiteral("ContractAudienceRevisions");

	imtauth::ContractAudienceChange change;
	QVERIFY(audience->AddUsers(AddRequest("c1", {1, 2, 3}), change));
	QVERIFY(audience->AddUsers(AddRequest("c2", {3}), change));
	QVERIFY(audience->AddUsers(AddRequest("c3", {3}), change));
	// The history of the list goes with it
	QVERIFY(audience->RemoveUsers("c1", UserIds({2}), change));

	QVERIFY(!audience->RemoveAudience(QByteArray()));
	QVERIFY(audience->RemoveAudience("c1"));
	QCOMPARE(listedContracts(lists), QStringList({QStringLiteral("c2"), QStringLiteral("c3")}));
	QCOMPARE(listedContracts(revisionsTable), QStringList({QStringLiteral("c2"), QStringLiteral("c3")}));
	QVERIFY(audience->RemoveAudience("c1"));

	imtauth::UserAudienceEntries entries;
	QVERIFY(audience->GetUserAudiences(UserId(3), entries));
	QCOMPARE(entries.size(), 2);

	// The lists left by the drafts removed before: in SQLite the next start removes them, in PostgreSQL a migration
	QVERIFY(Exec(QStringLiteral(R"(DROP TABLE IF EXISTS "TenantContracts")")));
	QVERIFY(Exec(QStringLiteral(R"(CREATE TABLE "TenantContracts" ("Id" TEXT PRIMARY KEY))")));
	QVERIFY(Exec(QStringLiteral(R"(INSERT INTO "TenantContracts" ("Id") VALUES ('c2'))")));
	AudiencePtr restarted;
	restarted->SetRef("DatabaseEngine", s_fixturePtr->engine);
	restarted->InitComponent();
	QVERIFY(restarted->GetUserAudiences(UserId(3), entries));
	QStringList expected = {QStringLiteral("c2")};
	if (s_enginePtr->GetDatabaseDriverId() == QByteArrayLiteral("QPSQL")){
		expected << QStringLiteral("c3");
	}
	QCOMPARE(listedContracts(lists), expected);
	QCOMPARE(listedContracts(revisionsTable), expected);
	QVERIFY(Exec(QStringLiteral(R"(DROP TABLE "TenantContracts")")));
}


void CContractSqlTest::testContractAudience_FailedChangeNamesNobody_data()
{
	QTest::addColumn<bool>("isRemoval");
	QTest::addColumn<QByteArray>("failingStatement");

	QTest::newRow("adding, failed read") << false << QByteArray("SELECT");
	QTest::newRow("adding, failed write") << false << QByteArray("INSERT");
	QTest::newRow("removal, failed read") << true << QByteArray("SELECT");
	QTest::newRow("removal, failed write") << true << QByteArray("UPDATE");
}


void CContractSqlTest::testContractAudience_FailedChangeNamesNobody()
{
	QFETCH(bool, isRemoval);
	QFETCH(QByteArray, failingStatement);

	MemberProviderPtr provider;
	AudiencePtr audience;
	QVERIFY(SeedAudience(provider, audience));

	imtauth::ContractAudienceChange change;
	if (isRemoval){
		QVERIFY(audience->AddUsers(AddRequest("c1", {1, 2, 3}), change));
	}

	const QStringList listBefore = Audience(audience, AudienceRequest("c1"));

	// The first portion of 500 users changes the list, the second one, with the user 3, fails
	imtauth::ContractAudienceAddRequest request = AddRequest("c1", {1, 2});
	for (int i = 0; i < 498; ++i){
		request.userIds << UserId(1000 + i);
	}
	request.userIds << UserId(3);

	s_enginePtr->SetFailingQuery(failingStatement, UserId(3));
	const bool isChanged = isRemoval ? audience->RemoveUsers("c1", request.userIds, change) : audience->AddUsers(request, change);
	s_enginePtr->SetFailingQuery(QByteArray(), QByteArray());

	QVERIFY(!isChanged);
	QCOMPARE(Change(change), QStringList({QStringLiteral("added=0 already=0 removed=0"), QStringLiteral("users="), QStringLiteral("notFound=")}));
	QCOMPARE(Audience(audience, AudienceRequest("c1")), listBefore);

	// The same change without the failure passes
	QVERIFY(isRemoval ? audience->RemoveUsers("c1", request.userIds, change) : audience->AddUsers(request, change));
	QCOMPARE(isRemoval ? change.removedCount : change.addedCount, 3);
}


void CContractSqlTest::testContractAudience_BoundUsersAndRevisions()
{
	MemberProviderPtr provider;
	AudiencePtr audience;
	QVERIFY(SeedAudience(provider, audience));

	// Never changed: no revision yet
	QHash<QByteArray, qint64> revisions;
	QVERIFY(audience->GetAudienceRevisions({"c1", "c9"}, revisions));
	QCOMPARE(revisions.value("c1", -1), qint64(0));
	QCOMPARE(revisions.value("c9", -1), qint64(0));

	imtauth::ContractAudienceChange change;
	QVERIFY(audience->AddUsers(AddRequest("c1", {1, 2, 3, 5}), change));
	imtauth::ContractAudienceAddRequest optional = AddRequest("c1", {13});
	optional.acceptanceRequired = 0;
	QVERIFY(audience->AddUsers(optional, change));
	QVERIFY(Answer("c1", 3, true));
	QVERIFY(Answer("c1", 5, false));

	QVERIFY(audience->GetAudienceRevisions({"c1"}, revisions));
	const qint64 addedRevision = revisions.value("c1");
	QVERIFY(addedRevision >= 2);

	auto sortedNumbers = [](const QByteArrayList& userIds){
		QStringList retVal = UserNumbers(userIds);
		retVal.sort();

		return retVal;
	};

	// Bound: the accepted ones, and the ones that need not answer and did not refuse; user 4 is not listed
	QByteArrayList bound;
	QVERIFY(audience->FilterBoundAudience("c1", true, UserIds({1, 2, 3, 5, 13, 4, 3}), bound));
	QCOMPARE(sortedNumbers(bound), QStringList({QStringLiteral("13"), QStringLiteral("3")}));
	QVERIFY(audience->FilterBoundAudience("c1", false, UserIds({1, 2, 3, 5, 13, 4}), bound));
	QCOMPARE(sortedNumbers(bound), QStringList({QStringLiteral("1"), QStringLiteral("13"), QStringLiteral("2"), QStringLiteral("3")}));

	// Users already listed change nothing; an answer touches the list
	QVERIFY(audience->AddUsers(AddRequest("c1", {1}), change));
	QVERIFY(audience->GetAudienceRevisions({"c1"}, revisions));
	QCOMPARE(revisions.value("c1"), addedRevision);
	QVERIFY(audience->TouchAudience("c1"));
	QVERIFY(audience->GetAudienceRevisions({"c1"}, revisions));
	QCOMPARE(revisions.value("c1"), addedRevision + 1);

	// Taken out of the list: no longer bound, and the revision grows; nobody taken out changes nothing
	QVERIFY(audience->RemoveUsers("c1", UserIds({3}), change));
	QVERIFY(audience->FilterBoundAudience("c1", true, UserIds({3, 13}), bound));
	QCOMPARE(UserNumbers(bound), QStringList({QStringLiteral("13")}));
	QVERIFY(audience->GetAudienceRevisions({"c1"}, revisions));
	QCOMPARE(revisions.value("c1"), addedRevision + 2);
	QVERIFY(audience->RemoveUsers("c1", UserIds({3}), change));
	QVERIFY(audience->GetAudienceRevisions({"c1"}, revisions));
	QCOMPARE(revisions.value("c1"), addedRevision + 2);

	// Another contract has its own users; an ID is a literal, not a part of the query
	QVERIFY(audience->FilterBoundAudience("c2", false, UserIds({1, 2}), bound));
	QVERIFY(bound.isEmpty());
	QVERIFY(audience->FilterBoundAudience("c1') OR ('1' = '1", false, UserIds({1, 2}), bound));
	QVERIFY(bound.isEmpty());
	QVERIFY(audience->FilterBoundAudience("c1", false, QByteArrayList(), bound));
	QVERIFY(bound.isEmpty());
}


void CContractSqlTest::testContractAudience_CandidatesAndTheUsersOfAContract()
{
	MemberProviderPtr provider;
	AudiencePtr audience;
	QVERIFY(SeedAudience(provider, audience));

	imtauth::ContractAudienceChange change;
	QVERIFY(audience->AddUsers(AddRequest("c1", {1, 2, 5}), change));

	auto candidates = [&audience](const QString& text, int offset, int count){
		imtauth::ContractAudienceCandidateRequest request;
		request.tenantId = TenantId(1);
		request.contractId = "c1";
		request.text = text;
		request.offset = offset;
		request.count = count;

		imtauth::ContractAudienceCandidatePage page;
		if (!audience->ListCandidates(request, page)){
			return QStringList({QStringLiteral("<failed>")});
		}

		QStringList retVal;
		for (const imtauth::ContractAudienceCandidate& candidate : page.candidates){
			const QString name = candidate.userName.startsWith(QStringLiteral("00000000-")) ? UserNumber(candidate.userName.toUtf8()) : candidate.userName;
			retVal << name + (candidate.isMember ? QStringLiteral(" member") : QStringLiteral(" created"));
		}

		retVal << QString::number(page.totalCount);

		return retVal;
	};

	// The members and the users Alpha created, without the listed ones; the disabled Zoe and Dmitri, who left, are none
	QCOMPARE(candidates(QString(), 0, 20), QStringList({
				QStringLiteral("4 member"),
				QStringLiteral("Boris member"),
				QStringLiteral("Ivan member"),
				QStringLiteral("Kira created"),
				QStringLiteral("4")}));
	QCOMPARE(candidates(QString(), 1, 2), QStringList({QStringLiteral("Boris member"), QStringLiteral("Ivan member"), QStringLiteral("4")}));
	QCOMPARE(candidates(QStringLiteral("KI"), 0, 20), QStringList({QStringLiteral("Kira created"), QStringLiteral("1")}));
	QCOMPARE(candidates(QStringLiteral("'"), 0, 20), QStringList({QStringLiteral("0")}));

	// A created user who is also a member is a member
	QVERIFY(InsertMembership(1, 13, true));
	QCOMPARE(candidates(QStringLiteral("Kira"), 0, 20), QStringList({QStringLiteral("Kira member"), QStringLiteral("1")}));
}


void CContractSqlTest::testListFilter_ContractsAddressingTheUser()
{
	// The list of the delegate is made with the contracts
	QCOMPARE(SelectStrings(QStringLiteral(R"(SELECT COUNT(*) FROM "ContractAudience")")), QStringList({QStringLiteral("0")}));

	auto withAudience = [](imtauth::CIdentifiableContractInfo& contract, const QByteArray& contractId, const QByteArray& tenantId, bool isSigned){
		FillInternalContract(contract, contractId, tenantId, "G1", isSigned);
		imtauth::IContractInfo::Parties parties = contract.GetParties();
		parties[1] = MakeParty(imtauth::GetAudiencePartyId(contractId), imtauth::IContractInfo::PK_AUDIENCE, isSigned);
		contract.SetParties(parties);
	};

	imtauth::CIdentifiableContractInfo first;
	withAudience(first, "a1", "X", true);
	imtauth::CIdentifiableContractInfo pending;
	withAudience(pending, "a2", "X", false);
	imtauth::CIdentifiableContractInfo removed;
	withAudience(removed, "a3", "X", true);
	imtauth::CIdentifiableContractInfo other;
	withAudience(other, "a4", "Y", true);
	imtauth::CIdentifiableContractInfo group;
	FillInternalContract(group, "g1", "X", "G1", true);
	for (const imtauth::CIdentifiableContractInfo* contractPtr : {&first, &pending, &removed, &other, &group}){
		QVERIFY(Insert(*contractPtr));
	}

	QVERIFY(imtauth::IsInternalContract(first));
	for (const char* contractId : {"a1", "a2", "a3", "a4"}){
		QVERIFY(Exec(QStringLiteral(R"(INSERT INTO "ContractAudience" ("ContractId", "UserId", "Source", "RemovedAt") VALUES ('%1', 'u1', 0, %2))")
					.arg(QString::fromUtf8(contractId), QByteArray(contractId) == "a3" ? QStringLiteral("'2026-01-02T00:00:00'") : QStringLiteral("NULL"))));
	}

	// The concluded contracts of the organization that address the user now, with the ones of its groups
	QCOMPARE(SelectIds(CFilter().List("X", false).Set("ListAudienceUserId", QStringLiteral("u1"))), QStringList({"a1"}));
	QCOMPARE(SelectIds(CFilter().List("X", false, "G1").Set("ListAudienceUserId", QStringLiteral("u1"))), QStringList({"a1", "g1"}));
	QCOMPARE(SelectIds(CFilter().List("Y", false).Set("ListAudienceUserId", QStringLiteral("u1"))), QStringList({"a4"}));
	QCOMPARE(SelectIds(CFilter().List("X", false).Set("ListAudienceUserId", QStringLiteral("u2"))), QStringList());
	QCOMPARE(SelectIds(CFilter().List("X", false).Set("ListAudienceUserId", QStringLiteral("u1' OR '1' = '1"))), QStringList());

	// The party of the list is in the index of the parties, never as an organization
	QCOMPARE(SelectStrings(QStringLiteral(R"(SELECT "TenantId" FROM "TenantContractParties" WHERE "ContractId" = 'a1')")),
				QStringList({QStringLiteral("X"), QStringLiteral("audience:a1")}));
}


void CContractSqlTest::testAudienceFilter_TheConcludedContractsWithAList()
{
	auto withAudience = [](imtauth::CIdentifiableContractInfo& contract, const QByteArray& contractId, const QByteArray& tenantId, bool isSigned){
		FillInternalContract(contract, contractId, tenantId, "G1", isSigned);
		imtauth::IContractInfo::Parties parties = contract.GetParties();
		parties[1] = MakeParty(imtauth::GetAudiencePartyId(contractId), imtauth::IContractInfo::PK_AUDIENCE, isSigned);
		contract.SetParties(parties);
	};

	const QDateTime now = QDateTime::currentDateTimeUtc();
	imtauth::CIdentifiableContractInfo concluded;
	withAudience(concluded, "a1", "X", true);
	concluded.SetPersonalAcceptanceRequired(false);
	imtauth::CIdentifiableContractInfo pending;
	withAudience(pending, "a2", "X", false);
	imtauth::CIdentifiableContractInfo other;
	withAudience(other, "a3", "Y", true);
	imtauth::CIdentifiableContractInfo ended;
	withAudience(ended, "a4", "X", true);
	ended.SetValidUntil(now.addDays(-1));
	imtauth::CIdentifiableContractInfo endsLater;
	withAudience(endsLater, "a5", "X", true);
	endsLater.SetValidUntil(now.addDays(1));
	imtauth::CIdentifiableContractInfo otherProduct;
	withAudience(otherProduct, "a6", "X", true);
	otherProduct.SetProductId(s_otherProductId);
	imtauth::CIdentifiableContractInfo group;
	FillInternalContract(group, "g1", "X", "G1", true);
	for (const imtauth::CIdentifiableContractInfo* contractPtr : {&concluded, &pending, &other, &ended, &endsLater, &otherProduct, &group}){
		QVERIFY(Insert(*contractPtr));
	}

	// The schedule is saved with the state: a5 is in force and ends tomorrow
	QCOMPARE(SelectStrings(QStringLiteral(R"(SELECT "State" || ':' || "EndState" FROM "TenantContracts" WHERE "Id" = 'a5' AND "EndsAt" IS NOT NULL AND "StartsAt" IS NOT NULL)")),
				QStringList({QStringLiteral("%1:%2").arg(int(imtauth::CS_ACTIVE)).arg(int(imtauth::CS_EXPIRED))}));
	QCOMPARE(SelectStrings(QStringLiteral(R"(SELECT "PersonalAcceptanceRequired" FROM "TenantContracts" WHERE "Id" = 'a1')")), QStringList({QStringLiteral("0")}));

	// Only the concluded contracts of the organization with a list, of the product
	QCOMPARE(SelectIds(CFilter().Set("AudienceTenantId", QStringLiteral("X")).Set("ProductId", QString::fromUtf8(s_productId))), QStringList({"a1", "a5"}));
	QCOMPARE(SelectIds(CFilter().Set("AudienceTenantId", QStringLiteral("Y"))), QStringList({"a3"}));
	QCOMPARE(SelectIds(CFilter().Set("AudienceTenantId", QStringLiteral("X' OR '1' = '1"))), QStringList());

	// The time ends a contract without a save: its schedule, not its stored state, tells it
	QVERIFY(Exec(QStringLiteral(R"(UPDATE "TenantContracts" SET "EndsAt" = '%1' WHERE "Id" = 'a5')").arg(now.addDays(-1).toString(Qt::ISODateWithMs))));
	QCOMPARE(SelectIds(CFilter().Set("AudienceTenantId", QStringLiteral("X")).Set("ProductId", QString::fromUtf8(s_productId))), QStringList({"a1"}));
}


void CContractSqlTest::testOfferingUsersFilter_OnlyTheContractsThatCanConcernThem()
{
	auto insertList = [this](const QByteArray& contractId, bool isAcceptanceRequired){
		imtauth::CIdentifiableContractInfo contract;
		FillInternalContract(contract, contractId, "X", "G1", true);
		imtauth::IContractInfo::Parties parties = contract.GetParties();
		parties[1] = MakeParty(imtauth::GetAudiencePartyId(contractId), imtauth::IContractInfo::PK_AUDIENCE, true);
		contract.SetParties(parties);
		contract.SetPersonalAcceptanceRequired(isAcceptanceRequired);

		return Insert(contract);
	};
	auto addUser = [this](const QString& contractId, const QString& userId, const QString& removedAt){
		return Exec(QStringLiteral(R"(INSERT INTO "ContractAudience" ("ContractId", "UserId", "Source", "RemovedAt") VALUES ('%1', '%2', 0, %3))").arg(contractId, userId, removedAt));
	};

	QVERIFY(insertList("l1", false));
	QVERIFY(insertList("l2", false));
	QVERIFY(insertList("l3", false));
	QVERIFY(insertList("l4", true));
	QVERIFY(addUser(QStringLiteral("l1"), QStringLiteral("u1"), QStringLiteral("NULL")));
	QVERIFY(addUser(QStringLiteral("l2"), QStringLiteral("u2"), QStringLiteral("NULL")));
	QVERIFY(addUser(QStringLiteral("l3"), QStringLiteral("u1"), QStringLiteral("'2026-01-01T00:00:00'")));

	// A group contract asking for the acceptance may have any user, one that asks for nothing offers nothing
	imtauth::CIdentifiableContractInfo asking;
	FillInternalContract(asking, "g1", "X", "G1", true);
	imtauth::CIdentifiableContractInfo silent;
	FillInternalContract(silent, "g2", "X", "G1", true);
	silent.SetPersonalAcceptanceRequired(false);
	QVERIFY(Insert(asking));
	QVERIFY(Insert(silent));

	const QString offering = QStringLiteral("1");
	QCOMPARE(SelectIds(CFilter().Set("OfferingOnly", offering)), QStringList({"g1", "l1", "l2", "l3", "l4"}));
	QCOMPARE(SelectIds(CFilter().Set("OfferingOnly", offering).Set("OfferingUserIds", QStringLiteral("u1"))), QStringList({"g1", "l1", "l4"}));
	QCOMPARE(SelectIds(CFilter().Set("OfferingOnly", offering).Set("OfferingUserIds", QStringLiteral("u1,u2"))), QStringList({"g1", "l1", "l2", "l4"}));
	QCOMPARE(SelectIds(CFilter().Set("OfferingOnly", offering).Set("OfferingUserIds", QStringLiteral("new"))), QStringList({"g1", "l4"}));
	QCOMPARE(SelectIds(CFilter().Set("OfferingOnly", offering).Set("OfferingUserIds", QStringLiteral("u' OR '1' = '1"))), QStringList({"g1", "l4"}));
}


void CContractSqlTest::testEndedOffersFilter_TheEndedContractsAskingTheUsers()
{
	const QDateTime now = QDateTime::currentDateTimeUtc();
	imtauth::CIdentifiableContractInfo ended;
	FillInternalContract(ended, "e1", "X", "G1", true);
	ended.SetValidUntil(now.addDays(-1));
	imtauth::CIdentifiableContractInfo endsLater;
	FillInternalContract(endsLater, "e2", "X", "G1", true);
	endsLater.SetValidUntil(now.addDays(1));
	imtauth::CIdentifiableContractInfo endedWithoutAcceptance;
	FillInternalContract(endedWithoutAcceptance, "e3", "X", "G1", true);
	endedWithoutAcceptance.SetValidUntil(now.addDays(-1));
	endedWithoutAcceptance.SetPersonalAcceptanceRequired(false);
	imtauth::CIdentifiableContractInfo draft;
	FillInternalContract(draft, "e4", "X", "G1", false);
	draft.SetValidUntil(now.addDays(-1));
	for (const imtauth::CIdentifiableContractInfo* contractPtr : {&ended, &endsLater, &endedWithoutAcceptance, &draft}){
		QVERIFY(Insert(*contractPtr));
	}

	QCOMPARE(SelectIds(CFilter().Set("EndedOffersOnly", QStringLiteral("1"))), QStringList({"e1"}));

	// The time ends a contract without a save: its schedule, not its stored state, tells it
	QVERIFY(Exec(QStringLiteral(R"(UPDATE "TenantContracts" SET "EndsAt" = '%1' WHERE "Id" = 'e2')").arg(now.addDays(-1).toString(Qt::ISODateWithMs))));
	QCOMPARE(SelectIds(CFilter().Set("EndedOffersOnly", QStringLiteral("1"))), QStringList({"e1", "e2"}));
}


void CContractSqlTest::testLastNumber_ReadFromTheIndex()
{
	imtauth::CIdentifiableContractInfo first;
	FillInternalContract(first, "n1", "X", "G1", true);
	first.SetNumber(QStringLiteral("C-2026-9"));
	imtauth::CIdentifiableContractInfo second;
	FillInternalContract(second, "n2", "X", "G1", true);
	second.SetNumber(QStringLiteral("C-2026-10"));
	imtauth::CIdentifiableContractInfo other;
	FillInternalContract(other, "n3", "Y", "G1", true);
	other.SetNumber(QStringLiteral("C-2026-11"));
	for (const imtauth::CIdentifiableContractInfo* contractPtr : {&first, &second, &other}){
		QVERIFY(Insert(*contractPtr));
	}

	// A longer number is a later one; the organization has its own numbers
	QCOMPARE(SelectIds(CFilter().Set("InitiatorTenantIds", QStringLiteral("X")).Set("LastNumberPrefix", QStringLiteral("C-2026-"))), QStringList({"n2"}));

	// The last number is read from the end of the index of the organization, not from every contract
	const bool isPostgres = s_enginePtr->GetDatabaseDriverId() == QByteArrayLiteral("QPSQL");
	const QString lastNumber = QStringLiteral(
				R"(SELECT last."Id" FROM "TenantContracts" last WHERE last."InitiatorTenantId" = 'X' AND substr(last."Number", 1, 7) = 'C-2026-' )"
				R"(ORDER BY LENGTH(last."Number") DESC, last."Number" DESC LIMIT 1)");
	if (isPostgres){
		QVERIFY(Exec(QStringLiteral("SET enable_seqscan = off")));
	}
	// The plan of SQLite has its text in the column "detail"
	QSqlError sqlError;
	QSqlQuery planQuery = s_enginePtr->ExecSqlQuery(((isPostgres ? QStringLiteral("EXPLAIN ") : QStringLiteral("EXPLAIN QUERY PLAN ")) + lastNumber).toUtf8(), &sqlError);
	QVERIFY2(sqlError.type() == QSqlError::NoError, qPrintable(sqlError.text()));
	QString plan;
	while (planQuery.next()){
		plan += planQuery.value(isPostgres ? 0 : 3).toString() + QLatin1Char('\n');
	}
	if (isPostgres){
		QVERIFY(Exec(QStringLiteral("SET enable_seqscan = on")));
	}
	QVERIFY2(plan.contains(QStringLiteral("IdxTenantContractsInitiatorNumber")), qPrintable(plan));
	QVERIFY2(!plan.contains(QStringLiteral("TEMP B-TREE")), qPrintable(plan));
}

typedef icomp::TSimSharedComponentPtr<imtauthdb::CUserContractProviderComp> UserContractProviderPtr;


imtauth::UserContractListRequest UserContractsRequest(int userNumber, const QByteArrayList& groupIds, int answer = -1, int offset = 0, int count = 50)
{
	imtauth::UserContractListRequest request;
	request.userId = UserId(userNumber);
	request.groupIds = groupIds;
	request.productId = s_productId;
	request.answer = answer;
	request.offset = offset;
	request.count = count;

	return request;
}


/**
	The contracts of a page as "<id>:<organization>:<list|group>:<answer>", then "<total>/<unanswered>".
*/
QStringList UserContracts(UserContractProviderPtr& provider, const imtauth::UserContractListRequest& request)
{
	imtauth::UserContractPage page;
	if (!provider->ListUserContracts(request, page)){
		return {QStringLiteral("error")};
	}

	static const QStringList answers = {QStringLiteral("pending"), QStringLiteral("accepted"), QStringLiteral("declined")};
	QStringList retVal;
	for (const imtauth::UserContract& contract : std::as_const(page.contracts)){
		retVal.append(QStringLiteral("%1:%2:%3:%4").arg(
					QString::fromUtf8(contract.contractId),
					contract.initiatorName,
					contract.isInAudience ? QStringLiteral("list") : QStringLiteral("group"),
					answers.value(int(contract.answer))));
		if (contract.answer != imtauth::ContractAudienceEntry::A_PENDING && !contract.answeredAt.isValid()){
			retVal.append(QStringLiteral("no time of the answer"));
		}
	}

	retVal.append(QStringLiteral("%1/%2").arg(page.totalCount).arg(page.unansweredCount));

	return retVal;
}


/**
	The contracts of SeedAudience's people: Boris (3), a member of Alpha, is in the groups G1 of Alpha and G2 of Beta, where
	Fedor (5) is the owner without a membership; Dmitri (6) left Alpha.
	- u1, u4, u11 in force without an answer of Boris (u4 of Beta, whose member he is not; u11 binds G1 too);
	- u2 binds G1, Boris accepted it; u3 addresses him, he declined it; u5 addresses him and expired;
	- u6 is being negotiated, u7 removed him from its list, u8 binds G2 of Beta, u9 is of another product.
*/
bool SeedUserContracts(MemberProviderPtr& members, AudiencePtr& audience)
{
	if (!SeedAudience(members, audience)){
		return false;
	}

	auto contract = [](const QString& id, int tenantNumber, imtauth::ContractState state, const QString& updatedAt, const QByteArrayList& groupIds = {}, const QByteArray& productId = s_productId){
		QByteArrayList parties = {TenantId(tenantNumber)};
		parties.append(groupIds);

		return InsertContractRow(id, productId, state, parties)
					&& Exec(QStringLiteral(R"(UPDATE "TenantContracts" SET "UpdatedAt" = '%1', "Name" = 'Contract %2', "PersonalAcceptanceRequired" = 1 WHERE "Id" = '%2')")
								.arg(updatedAt, id));
	};
	auto listed = [](const QString& contractId, int userNumber, bool isRemoved = false){
		return Exec(QStringLiteral(R"(INSERT INTO "ContractAudience" ("ContractId", "UserId", "Source", "RemovedAt") VALUES ('%1', '%2', 0, %3))")
					.arg(contractId, QString::fromUtf8(UserId(userNumber)), isRemoved ? QStringLiteral("'2026-01-02T00:00:00'") : QStringLiteral("NULL")));
	};

	return contract(QStringLiteral("u1"), 1, imtauth::CS_SIGNED, QStringLiteral("2026-01-10T00:00:00")) && listed(QStringLiteral("u1"), 3)
				&& contract(QStringLiteral("u2"), 1, imtauth::CS_ACTIVE, QStringLiteral("2026-01-11T00:00:00"), {"G1"}) && Answer("u2", 3, true)
				&& contract(QStringLiteral("u3"), 1, imtauth::CS_ACTIVE, QStringLiteral("2026-01-12T00:00:00")) && listed(QStringLiteral("u3"), 3) && Answer("u3", 3, false)
				&& Exec(QStringLiteral(R"(UPDATE "TenantContracts" SET "Name" = 'Terms_100%', "Number" = 'N-7' WHERE "Id" = 'u3')"))
				&& contract(QStringLiteral("u4"), 2, imtauth::CS_SIGNED, QStringLiteral("2026-01-09T00:00:00")) && listed(QStringLiteral("u4"), 3)
				&& contract(QStringLiteral("u5"), 1, imtauth::CS_EXPIRED, QStringLiteral("2026-01-13T00:00:00")) && listed(QStringLiteral("u5"), 3)
				&& contract(QStringLiteral("u6"), 1, imtauth::CS_NEGOTIATION, QStringLiteral("2026-01-14T00:00:00")) && listed(QStringLiteral("u6"), 3)
				&& contract(QStringLiteral("u7"), 1, imtauth::CS_SIGNED, QStringLiteral("2026-01-15T00:00:00")) && listed(QStringLiteral("u7"), 3, true)
				&& contract(QStringLiteral("u8"), 2, imtauth::CS_SIGNED, QStringLiteral("2026-01-16T00:00:00"), {"G2"})
				&& contract(QStringLiteral("u9"), 1, imtauth::CS_SIGNED, QStringLiteral("2026-01-17T00:00:00"), {}, s_otherProductId) && listed(QStringLiteral("u9"), 3)
				&& contract(QStringLiteral("u11"), 1, imtauth::CS_SIGNED, QStringLiteral("2026-01-08T00:00:00"), {"G1"}) && listed(QStringLiteral("u11"), 3);
}


void CContractSqlTest::testUserContracts_FromEveryOrganization()
{
	MemberProviderPtr members;
	AudiencePtr audience;
	QVERIFY(SeedUserContracts(members, audience));

	UserContractProviderPtr provider;
	provider->SetRef("DatabaseEngine", s_fixturePtr->engine);
	provider->InitComponent();

	const QByteArrayList borisGroups = {"G1", "G2"};

	// The ones in force he did not answer first, then the most recently changed; a contract of his list and his group once
	QCOMPARE(UserContracts(provider, UserContractsRequest(3, borisGroups)), QStringList({
				QStringLiteral("u1:Alpha:list:pending"),
				QStringLiteral("u4:Beta:list:pending"),
				QStringLiteral("u11:Alpha:list:pending"),
				QStringLiteral("u5:Alpha:list:pending"),
				QStringLiteral("u3:Alpha:list:declined"),
				QStringLiteral("u2:Alpha:group:accepted"),
				QStringLiteral("6/3")}));

	// The portions, the count alone
	QCOMPARE(UserContracts(provider, UserContractsRequest(3, borisGroups, -1, 2, 2)), QStringList({
				QStringLiteral("u11:Alpha:list:pending"),
				QStringLiteral("u5:Alpha:list:pending"),
				QStringLiteral("6/3")}));
	QCOMPARE(UserContracts(provider, UserContractsRequest(3, borisGroups, -1, 5, -1)), QStringList({
				QStringLiteral("u2:Alpha:group:accepted"),
				QStringLiteral("6/3")}));
	QCOMPARE(UserContracts(provider, UserContractsRequest(3, borisGroups, -1, 0, 0)), QStringList({QStringLiteral("6/3")}));

	// The answers select; the count of the ones to answer stays
	QCOMPARE(UserContracts(provider, UserContractsRequest(3, borisGroups, int(imtauth::ContractAudienceEntry::A_PENDING))), QStringList({
				QStringLiteral("u1:Alpha:list:pending"),
				QStringLiteral("u4:Beta:list:pending"),
				QStringLiteral("u11:Alpha:list:pending"),
				QStringLiteral("3/3")}));
	QCOMPARE(UserContracts(provider, UserContractsRequest(3, borisGroups, int(imtauth::ContractAudienceEntry::A_ACCEPTED))), QStringList({
				QStringLiteral("u2:Alpha:group:accepted"),
				QStringLiteral("1/3")}));
	QCOMPARE(UserContracts(provider, UserContractsRequest(3, borisGroups, int(imtauth::ContractAudienceEntry::A_DECLINED))), QStringList({
				QStringLiteral("u3:Alpha:list:declined"),
				QStringLiteral("1/3")}));

	// The text: the organization, the name and the number, the case and the wildcards ignored
	imtauth::UserContractListRequest search = UserContractsRequest(3, borisGroups);
	search.text = QStringLiteral("bETA");
	QCOMPARE(UserContracts(provider, search), QStringList({QStringLiteral("u4:Beta:list:pending"), QStringLiteral("1/3")}));
	search.text = QStringLiteral("_1");
	QCOMPARE(UserContracts(provider, search), QStringList({QStringLiteral("u3:Alpha:list:declined"), QStringLiteral("1/3")}));
	search.text = QStringLiteral("n-7");
	QCOMPARE(UserContracts(provider, search), QStringList({QStringLiteral("u3:Alpha:list:declined"), QStringLiteral("1/3")}));
	search.text = QStringLiteral("%");
	QCOMPARE(UserContracts(provider, search), QStringList({QStringLiteral("u3:Alpha:list:declined"), QStringLiteral("1/3")}));
	search.text = QStringLiteral("x' OR '1' = '1");
	QCOMPARE(UserContracts(provider, search), QStringList({QStringLiteral("0/3")}));

	// One contract: whether it is his
	imtauth::UserContractListRequest one = UserContractsRequest(3, borisGroups);
	one.contractId = "u2";
	QCOMPARE(UserContracts(provider, one), QStringList({QStringLiteral("u2:Alpha:group:accepted"), QStringLiteral("1/0")}));
	for (const char* contractId : {"u6", "u7", "u8", "u9", "unknown"}){
		one.contractId = contractId;
		QCOMPARE(UserContracts(provider, one), QStringList({QStringLiteral("0/0")}));
	}

	// Another product
	imtauth::UserContractListRequest otherProduct = UserContractsRequest(3, borisGroups);
	otherProduct.productId = s_otherProductId;
	QCOMPARE(UserContracts(provider, otherProduct), QStringList({QStringLiteral("u9:Alpha:list:pending"), QStringLiteral("1/1")}));

	// The group of an organization binds its owner without a membership, not a user who left it
	QCOMPARE(UserContracts(provider, UserContractsRequest(5, {"G2"})), QStringList({QStringLiteral("u8:Beta:group:pending"), QStringLiteral("1/1")}));
	QCOMPARE(UserContracts(provider, UserContractsRequest(6, {"G1"})), QStringList({QStringLiteral("0/0")}));
	QCOMPARE(UserContracts(provider, UserContractsRequest(3, {})).constLast(), QStringLiteral("5/3"));

	// Nobody, a user who is no UUID, a group that is no group
	QCOMPARE(UserContracts(provider, UserContractsRequest(12, borisGroups)), QStringList({QStringLiteral("0/0")}));
	imtauth::UserContractListRequest strange = UserContractsRequest(3, {"G1' OR '1' = '1"});
	strange.userId = "x' OR '1' = '1";
	QCOMPARE(UserContracts(provider, strange), QStringList({QStringLiteral("0/0")}));
	strange.userId.clear();
	QCOMPARE(UserContracts(provider, strange), QStringList({QStringLiteral("0/0")}));
}


void CContractSqlTest::testUserContracts_OnlyAskedAnswersAndTheStateOfNow()
{
	MemberProviderPtr members;
	AudiencePtr audience;
	QVERIFY(SeedAudience(members, audience));

	auto contract = [](const QString& id, imtauth::ContractState state, bool isAcceptanceRequired, int day, const QByteArrayList& groupIds = {}){
		QByteArrayList parties = {TenantId(1)};
		parties.append(groupIds);

		return InsertContractRow(id, s_productId, state, parties)
					&& Exec(QStringLiteral(R"(UPDATE "TenantContracts" SET "UpdatedAt" = '2026-01-%1T00:00:00', "Name" = 'Contract %2', "PersonalAcceptanceRequired" = %3 WHERE "Id" = '%2')")
								.arg(day, 2, 10, QLatin1Char('0'))
								.arg(id)
								.arg(isAcceptanceRequired ? 1 : 0));
	};
	auto listed = [](const QString& contractId, const QString& acceptanceRequired){
		return Exec(QStringLiteral(R"(INSERT INTO "ContractAudience" ("ContractId", "UserId", "Source", "AcceptanceRequired") VALUES ('%1', '%2', 0, %3))")
					.arg(contractId, QString::fromUtf8(UserId(3)), acceptanceRequired));
	};

	// Boris is in the group G1 of Alpha
	const QDateTime now = QDateTime::currentDateTimeUtc();
	QVERIFY(contract(QStringLiteral("a1"), imtauth::CS_ACTIVE, false, 1, {"G1"}));
	QVERIFY(contract(QStringLiteral("a2"), imtauth::CS_ACTIVE, true, 2, {"G1"}));
	QVERIFY(contract(QStringLiteral("a3"), imtauth::CS_ACTIVE, false, 3) && listed(QStringLiteral("a3"), QStringLiteral("1")));
	QVERIFY(contract(QStringLiteral("a4"), imtauth::CS_ACTIVE, true, 4) && listed(QStringLiteral("a4"), QStringLiteral("0")));
	QVERIFY(contract(QStringLiteral("a5"), imtauth::CS_SIGNED, true, 5) && listed(QStringLiteral("a5"), QStringLiteral("NULL")));
	QVERIFY(SetSchedule(QStringLiteral("a5"), s_start, now.addDays(-1), imtauth::CS_EXPIRED));
	QVERIFY(contract(QStringLiteral("a6"), imtauth::CS_ACTIVE, true, 6) && listed(QStringLiteral("a6"), QStringLiteral("NULL")));
	QVERIFY(SetSchedule(QStringLiteral("a6"), s_start, now.addDays(30), imtauth::CS_EXPIRED));

	UserContractProviderPtr provider;
	provider->SetRef("DatabaseEngine", s_fixturePtr->engine);
	provider->InitComponent();

	// Only a contract that asks for the answer waits for it: a1 binds the group without, a4 lets its entry go without;
	// a3 asks its entry, a5 ended by its date since it was saved
	QCOMPARE(UserContracts(provider, UserContractsRequest(3, {"G1"})), QStringList({
				QStringLiteral("a6:Alpha:list:pending"),
				QStringLiteral("a3:Alpha:list:pending"),
				QStringLiteral("a2:Alpha:group:pending"),
				QStringLiteral("a5:Alpha:list:pending"),
				QStringLiteral("a4:Alpha:list:pending"),
				QStringLiteral("a1:Alpha:group:pending"),
				QStringLiteral("6/3")}));
	QCOMPARE(UserContracts(provider, UserContractsRequest(3, {"G1"}, int(imtauth::ContractAudienceEntry::A_PENDING))), QStringList({
				QStringLiteral("a6:Alpha:list:pending"),
				QStringLiteral("a3:Alpha:list:pending"),
				QStringLiteral("a2:Alpha:group:pending"),
				QStringLiteral("3/3")}));

	// The answer the user gives clears it
	QVERIFY(Answer("a2", 3, true));
	QCOMPARE(UserContracts(provider, UserContractsRequest(3, {"G1"}, -1, 0, 0)), QStringList({QStringLiteral("6/2")}));
}

namespace
{


typedef icomp::TSimSharedComponentPtr<imtauthdb::CUserTenantConnectionsComp> ConnectionsPtr;


void InitConnections(ConnectionsPtr& connections)
{
	connections->SetRef("DatabaseEngine", s_fixturePtr->engine);
	connections->InitComponent();
}


QString NameOrNumber(const QString& name)
{
	return name.startsWith(QStringLiteral("00000000-")) ? UserNumber(name.toUtf8()) : name;
}


/**
	The connections in their order: "<name of the other side>:<channel>", then the total count.
*/
QStringList Connections(ConnectionsPtr& connections, const QByteArray& tenantId, const QByteArray& userId, const QString& text = QString(), int offset = 0, int count = -1)
{
	imtauth::UserConnectionListRequest request;
	request.tenantId = tenantId;
	request.userId = userId;
	request.text = text;
	request.offset = offset;
	request.count = count;

	imtauth::UserConnectionPage page;
	if (!connections->ListConnections(request, page)){
		return {QStringLiteral("<failed>")};
	}

	static const QStringList channels = {
		QStringLiteral("code"), QStringLiteral("directory"), QStringLiteral("invitation"), QStringLiteral("contract"), QStringLiteral("creation")};
	QStringList retVal;
	for (const imtauth::UserConnection& connection : page.connections){
		retVal << NameOrNumber(tenantId.isEmpty() ? connection.tenantName : connection.userName) + QLatin1Char(':') + channels.value(int(connection.channel));
	}

	retVal << QString::number(page.totalCount);

	return retVal;
}


/**
	The requests in their order: "<name of the other side>:<asks|invites>:<status>:<message>", then the total count.
*/
QStringList Requests(ConnectionsPtr& connections, const QByteArray& tenantId, const QByteArray& userId, int status = 0, const QString& text = QString(), int count = -1)
{
	imtauth::UserConnectionRequestListRequest request;
	request.tenantId = tenantId;
	request.userId = userId;
	request.status = status;
	request.text = text;
	request.count = count;

	imtauth::UserConnectionRequestPage page;
	if (!connections->ListRequests(request, page)){
		return {QStringLiteral("<failed>")};
	}

	static const QStringList statuses = {QStringLiteral("pending"), QStringLiteral("approved"), QStringLiteral("rejected"), QStringLiteral("canceled")};
	QStringList retVal;
	for (const imtauth::UserConnectionRequest& item : page.requests){
		retVal << QStringLiteral("%1:%2:%3:%4").arg(
					NameOrNumber(tenantId.isEmpty() ? item.tenantName : item.userName),
					item.direction == imtauth::UserConnectionRequest::D_USER_ASKS ? QStringLiteral("asks") : QStringLiteral("invites"),
					statuses.value(int(item.status)),
					item.message);
	}

	retVal << QString::number(page.totalCount);

	return retVal;
}


imtauth::UserConnectionRequest ConnectionRequest(
			int tenantNumber,
			int userNumber,
			imtauth::UserConnectionRequest::Direction direction,
			const QString& identifier = QString(),
			const QString& message = QString())
{
	imtauth::UserConnectionRequest retVal;
	retVal.tenantId = TenantId(tenantNumber);
	retVal.userId = userNumber > 0 ? UserId(userNumber) : QByteArray();
	retVal.identifier = identifier;
	retVal.direction = direction;
	retVal.channel = direction == imtauth::UserConnectionRequest::D_USER_ASKS ? imtauth::UserConnection::C_CODE : imtauth::UserConnection::C_INVITATION;
	retVal.message = message;
	retVal.createdByUserId = userNumber > 0 ? UserId(userNumber) : UserId(1);

	return retVal;
}


bool SetRequestTime(const QByteArray& requestId, const QString& createdAt)
{
	return Exec(QStringLiteral(R"(UPDATE "UserTenantConnectionRequests" SET "CreatedAt" = '%1' WHERE "Id" = '%2')")
				.arg(createdAt, QString::fromUtf8(requestId)));
}


} // anonymous namespace


void CContractSqlTest::testUserConnections_RequestsInBothDirections()
{
	MemberProviderPtr provider;
	AudiencePtr audience;
	QVERIFY(SeedAudience(provider, audience));

	ConnectionsPtr connections;
	InitConnections(connections);

	// Eva of Beta asks Alpha; a pending request is one in either direction, also when Alpha invites her
	imtauth::UserConnectionRequest eva = ConnectionRequest(1, 7, imtauth::UserConnectionRequest::D_USER_ASKS, QString(), QStringLiteral("Hello %1 '"));
	bool isDuplicate = true;
	QVERIFY(connections->AddRequest(eva, isDuplicate));
	QVERIFY(!isDuplicate);
	QVERIFY(!eva.requestId.isEmpty());
	QCOMPARE(int(eva.status), int(imtauth::UserConnectionRequest::S_PENDING));

	imtauth::UserConnectionRequest again = ConnectionRequest(1, 7, imtauth::UserConnectionRequest::D_USER_ASKS);
	QVERIFY(connections->AddRequest(again, isDuplicate));
	QVERIFY(isDuplicate);
	imtauth::UserConnectionRequest invitedEva = ConnectionRequest(1, 7, imtauth::UserConnectionRequest::D_ORGANIZATION_INVITES, QStringLiteral("eva"));
	QVERIFY(connections->AddRequest(invitedEva, isDuplicate));
	QVERIFY(isDuplicate);

	// Alpha invites by identifiers no single user has: each once while pending, whatever its case
	imtauth::UserConnectionRequest nobody = ConnectionRequest(1, 0, imtauth::UserConnectionRequest::D_ORGANIZATION_INVITES, QStringLiteral("nobody@example.org"));
	QVERIFY(connections->AddRequest(nobody, isDuplicate));
	QVERIFY(!isDuplicate);
	imtauth::UserConnectionRequest nobodyAgain = ConnectionRequest(1, 0, imtauth::UserConnectionRequest::D_ORGANIZATION_INVITES, QStringLiteral(" NOBODY@example.org "));
	QVERIFY(connections->AddRequest(nobodyAgain, isDuplicate));
	QVERIFY(isDuplicate);
	imtauth::UserConnectionRequest shared = ConnectionRequest(1, 0, imtauth::UserConnectionRequest::D_ORGANIZATION_INVITES, QStringLiteral("shared@example.org"));
	QVERIFY(connections->AddRequest(shared, isDuplicate));
	QVERIFY(!isDuplicate);
	imtauth::UserConnectionRequest empty = ConnectionRequest(1, 0, imtauth::UserConnectionRequest::D_ORGANIZATION_INVITES, QStringLiteral("  "));
	QVERIFY(!connections->AddRequest(empty, isDuplicate));

	QVERIFY(SetRequestTime(eva.requestId, QStringLiteral("2026-01-03T10:00:00")));
	QVERIFY(SetRequestTime(nobody.requestId, QStringLiteral("2026-01-02T10:00:00")));
	QVERIFY(SetRequestTime(shared.requestId, QStringLiteral("2026-01-01T10:00:00")));

	int count = -1;
	QVERIFY(connections->CountPendingRequests(TenantId(1), QByteArray(), imtauth::UserConnectionRequest::D_ORGANIZATION_INVITES, count));
	QCOMPARE(count, 2);
	QVERIFY(connections->CountPendingRequests(QByteArray(), UserId(7), imtauth::UserConnectionRequest::D_USER_ASKS, count));
	QCOMPARE(count, 1);
	QVERIFY(!connections->CountPendingRequests(TenantId(1), UserId(7), imtauth::UserConnectionRequest::D_USER_ASKS, count));

	// The organization sees an invitation by its identifier, the newest first; the message is kept as it was written
	QCOMPARE(Requests(connections, TenantId(1), QByteArray()), QStringList({
				QStringLiteral("Eva:asks:pending:Hello %1 '"),
				QStringLiteral("nobody@example.org:invites:pending:"),
				QStringLiteral("shared@example.org:invites:pending:"),
				QStringLiteral("3")}));
	QCOMPARE(Requests(connections, TenantId(1), QByteArray(), 0, QStringLiteral("EXAMPLE")), QStringList({
				QStringLiteral("nobody@example.org:invites:pending:"),
				QStringLiteral("shared@example.org:invites:pending:"),
				QStringLiteral("2")}));
	QCOMPARE(Requests(connections, TenantId(1), QByteArray(), 0, QStringLiteral("%")), QStringList({QStringLiteral("0")}));
	QCOMPARE(Requests(connections, TenantId(1), QByteArray(), 0, QString(), 0), QStringList({QStringLiteral("3")}));
	QCOMPARE(Requests(connections, QByteArray(), UserId(7)), QStringList({QStringLiteral("Alpha:asks:pending:Hello %1 '"), QStringLiteral("1")}));
	QCOMPARE(Requests(connections, TenantId(1), UserId(7)), QStringList({QStringLiteral("<failed>")}));

	imtauth::UserConnectionRequest read;
	bool isFound = false;
	QVERIFY(connections->GetRequest(eva.requestId, read, isFound));
	QVERIFY(isFound);
	QCOMPARE(read.tenantName, QStringLiteral("Alpha"));
	QCOMPARE(read.userName, QStringLiteral("Eva"));
	QCOMPARE(read.message, QStringLiteral("Hello %1 '"));
	QVERIFY(connections->GetRequest("missing", read, isFound));
	QVERIFY(!isFound);

	// Approved once, it connects Eva to Alpha by the channel of the request
	bool isClosed = false;
	QVERIFY(connections->CloseRequest(eva.requestId, imtauth::UserConnectionRequest::S_APPROVED, UserId(1), isClosed));
	QVERIFY(isClosed);
	QVERIFY(connections->CloseRequest(eva.requestId, imtauth::UserConnectionRequest::S_REJECTED, UserId(1), isClosed));
	QVERIFY(!isClosed);
	QVERIFY(connections->GetRequest(eva.requestId, read, isFound));
	QCOMPARE(int(read.status), int(imtauth::UserConnectionRequest::S_APPROVED));
	QCOMPARE(read.respondedByUserId, UserId(1));
	QVERIFY(read.respondedAt.isValid());

	bool isConnected = false;
	imtauth::UserConnection::Channel channel = imtauth::UserConnection::C_CREATION;
	QVERIFY(connections->FindConnection(TenantId(1), UserId(7), isConnected, channel));
	QVERIFY(isConnected);
	QCOMPARE(int(channel), int(imtauth::UserConnection::C_CODE));

	// An invitation no user has is never approved, only canceled
	QVERIFY(connections->CloseRequest(nobody.requestId, imtauth::UserConnectionRequest::S_APPROVED, UserId(1), isClosed));
	QVERIFY(!isClosed);
	QVERIFY(connections->CloseRequest(nobody.requestId, imtauth::UserConnectionRequest::S_CANCELED, UserId(1), isClosed));
	QVERIFY(isClosed);
	QVERIFY(!connections->CloseRequest(shared.requestId, imtauth::UserConnectionRequest::S_PENDING, UserId(1), isClosed));

	QCOMPARE(Requests(connections, TenantId(1), QByteArray()), QStringList({QStringLiteral("shared@example.org:invites:pending:"), QStringLiteral("1")}));
	QCOMPARE(Requests(connections, TenantId(1), QByteArray(), -1), QStringList({
				QStringLiteral("Eva:asks:approved:Hello %1 '"),
				QStringLiteral("nobody@example.org:invites:canceled:"),
				QStringLiteral("shared@example.org:invites:pending:"),
				QStringLiteral("3")}));

	// After an answer the pair may ask again
	imtauth::UserConnectionRequest nobodyLater = ConnectionRequest(1, 0, imtauth::UserConnectionRequest::D_ORGANIZATION_INVITES, QStringLiteral("nobody@example.org"));
	QVERIFY(connections->AddRequest(nobodyLater, isDuplicate));
	QVERIFY(!isDuplicate);
}


void CContractSqlTest::testUserConnections_AnInvitationFindsItsUserLater()
{
	MemberProviderPtr provider;
	AudiencePtr audience;
	QVERIFY(SeedAudience(provider, audience));

	ConnectionsPtr connections;
	InitConnections(connections);

	// Alpha invites people who have no account yet, and an e-mail two users share
	bool isDuplicate = true;
	imtauth::UserConnectionRequest byMail = ConnectionRequest(1, 0, imtauth::UserConnectionRequest::D_ORGANIZATION_INVITES, QStringLiteral(" Lena@Example.org "));
	QVERIFY(connections->AddRequest(byMail, isDuplicate));
	imtauth::UserConnectionRequest byLogin = ConnectionRequest(1, 0, imtauth::UserConnectionRequest::D_ORGANIZATION_INVITES, QStringLiteral("MARK"));
	QVERIFY(connections->AddRequest(byLogin, isDuplicate));
	imtauth::UserConnectionRequest shared = ConnectionRequest(1, 0, imtauth::UserConnectionRequest::D_ORGANIZATION_INVITES, QStringLiteral("shared@example.org"));
	QVERIFY(connections->AddRequest(shared, isDuplicate));

	// Lena and Mark sign up later: each finds the invitation of the identifier the user has
	auto signUp = [](int number, const QString& name, const QString& login, const QString& mail){
		return InsertUser(number, name)
					&& Exec(QStringLiteral(R"(UPDATE "Users" SET "LoginKey" = '%1', "MailKey" = %2 WHERE "DocumentId" = '%3')")
								.arg(login, mail.isEmpty() ? QStringLiteral("NULL") : QStringLiteral("'%1'").arg(mail), QString::fromUtf8(UserId(number))));
	};
	QVERIFY(signUp(14, QStringLiteral("Lena"), QStringLiteral("lena"), QStringLiteral("lena@example.org")));
	QVERIFY(signUp(15, QStringLiteral("Mark"), QStringLiteral("mark"), QString()));

	int count = -1;
	QVERIFY(connections->CountPendingRequests(QByteArray(), UserId(14), imtauth::UserConnectionRequest::D_ORGANIZATION_INVITES, count));
	QCOMPARE(count, 1);
	QCOMPARE(Requests(connections, QByteArray(), UserId(15)), QStringList({QStringLiteral("Alpha:invites:pending:"), QStringLiteral("1")}));

	// An e-mail of two users stays nobody's
	QVERIFY(connections->CountPendingRequests(QByteArray(), UserId(7), imtauth::UserConnectionRequest::D_ORGANIZATION_INVITES, count));
	QCOMPARE(count, 0);
	QCOMPARE(Requests(connections, QByteArray(), UserId(13)), QStringList({QStringLiteral("0")}));

	// The organization still sees the identifier it invited by; Lena accepts and is connected
	QCOMPARE(Requests(connections, TenantId(1), QByteArray()).constLast(), QStringLiteral("3"));
	bool isClosed = false;
	QVERIFY(connections->CloseRequest(byMail.requestId, imtauth::UserConnectionRequest::S_APPROVED, UserId(14), isClosed));
	QVERIFY(isClosed);
	bool isConnected = false;
	imtauth::UserConnection::Channel channel = imtauth::UserConnection::C_CREATION;
	QVERIFY(connections->FindConnection(TenantId(1), UserId(14), isConnected, channel));
	QVERIFY(isConnected);
	QCOMPARE(int(channel), int(imtauth::UserConnection::C_INVITATION));
}


void CContractSqlTest::testUserConnections_ConnectionsOfBothSides()
{
	MemberProviderPtr provider;
	AudiencePtr audience;
	QVERIFY(SeedAudience(provider, audience));

	ConnectionsPtr connections;
	InitConnections(connections);

	// Alpha created Fedor and Kira: connected for ever without a stored connection
	bool isNew = true;
	QVERIFY(connections->Connect(TenantId(1), UserId(13), imtauth::UserConnection::C_CONTRACT, UserId(13), isNew));
	QVERIFY(!isNew);
	QVERIFY(connections->Connect(TenantId(1), UserId(7), imtauth::UserConnection::C_INVITATION, UserId(7), isNew));
	QVERIFY(isNew);
	QVERIFY(connections->Connect(TenantId(1), UserId(7), imtauth::UserConnection::C_CONTRACT, UserId(7), isNew));
	QVERIFY(!isNew);
	QVERIFY(connections->Connect(TenantId(3), UserId(7), imtauth::UserConnection::C_CONTRACT, UserId(7), isNew));
	QVERIFY(isNew);
	QVERIFY(!connections->Connect(TenantId(3), UserId(5), imtauth::UserConnection::C_CREATION, UserId(5), isNew));
	QVERIFY(!connections->Connect(QByteArray(), UserId(5), imtauth::UserConnection::C_CODE, UserId(5), isNew));

	// The organization lists its users by name, the user its organizations by name; the disabled and the unknown are none
	QVERIFY(connections->Connect(TenantId(1), UserId(8), imtauth::UserConnection::C_CODE, UserId(8), isNew));
	QVERIFY(connections->Connect(TenantId(1), UserId(99), imtauth::UserConnection::C_CODE, UserId(99), isNew));
	QCOMPARE(Connections(connections, TenantId(1), QByteArray()), QStringList({
				QStringLiteral("Eva:invitation"),
				QStringLiteral("Fedor:creation"),
				QStringLiteral("Kira:creation"),
				QStringLiteral("3")}));
	QCOMPARE(Connections(connections, TenantId(1), QByteArray(), QString(), 1, 1), QStringList({QStringLiteral("Fedor:creation"), QStringLiteral("3")}));
	QCOMPARE(Connections(connections, TenantId(1), QByteArray(), QStringLiteral("KI")), QStringList({QStringLiteral("Kira:creation"), QStringLiteral("1")}));
	QCOMPARE(Connections(connections, TenantId(1), QByteArray(), QStringLiteral("_")), QStringList({QStringLiteral("0")}));

	// A text like a place marker of the statement is a text
	QVERIFY(Exec(QStringLiteral(R"(UPDATE "Users" SET "Name" = 'Kira %5' WHERE "Name" = 'Kira')")));
	QCOMPARE(Connections(connections, TenantId(1), QByteArray(), QStringLiteral("%5")), QStringList({QStringLiteral("Kira %5:creation"), QStringLiteral("1")}));
	QVERIFY(Exec(QStringLiteral(R"(UPDATE "Users" SET "Name" = 'Kira' WHERE "Name" = 'Kira %5')")));
	QCOMPARE(Connections(connections, TenantId(1), QByteArray(), QString(), 0, 0), QStringList({QStringLiteral("3")}));
	QCOMPARE(Connections(connections, QByteArray(), UserId(7)), QStringList({
				QStringLiteral("Alpha:invitation"),
				QStringLiteral("Gamma:contract"),
				QStringLiteral("2")}));
	QCOMPARE(Connections(connections, QByteArray(), UserId(3)), QStringList({QStringLiteral("Beta:creation"), QStringLiteral("1")}));
	QCOMPARE(Connections(connections, QByteArray(), UserId(4)), QStringList({QStringLiteral("0")}));
	QCOMPARE(Connections(connections, TenantId(1), UserId(7)), QStringList({QStringLiteral("<failed>")}));

	// The connection to the creator stays; a stored one is removed
	bool isConnected = false;
	imtauth::UserConnection::Channel channel = imtauth::UserConnection::C_CODE;
	bool isRemoved = true;
	QVERIFY(connections->Disconnect(TenantId(1), UserId(13), isRemoved));
	QVERIFY(!isRemoved);
	QVERIFY(connections->FindConnection(TenantId(1), UserId(13), isConnected, channel));
	QVERIFY(isConnected);
	QCOMPARE(int(channel), int(imtauth::UserConnection::C_CREATION));
	QVERIFY(connections->Disconnect(TenantId(1), UserId(7), isRemoved));
	QVERIFY(isRemoved);
	QVERIFY(connections->FindConnection(TenantId(1), UserId(7), isConnected, channel));
	QVERIFY(!isConnected);
	QVERIFY(connections->FindConnection(TenantId(1), QByteArray(), isConnected, channel));
	QVERIFY(!isConnected);

	// The users by their login, or by an e-mail only one of them has
	QByteArray userId;
	QVERIFY(connections->FindUser(QStringLiteral("kira"), userId));
	QCOMPARE(userId, UserId(13));
	QVERIFY(connections->FindUser(QStringLiteral(" fedor@example.org "), userId));
	QCOMPARE(userId, UserId(5));
	QVERIFY(connections->FindUser(QStringLiteral("shared@example.org"), userId));
	QVERIFY(userId.isEmpty());
	QVERIFY(connections->FindUser(QStringLiteral("nobody' OR '1'='1"), userId));
	QVERIFY(userId.isEmpty());
	QVERIFY(connections->FindUser(QString(), userId));
	QVERIFY(userId.isEmpty());
}


void CContractSqlTest::testContractAudience_ConnectedUsersMayBeAdded()
{
	MemberProviderPtr provider;
	AudiencePtr audience;
	QVERIFY(SeedAudience(provider, audience));

	ConnectionsPtr connections;
	InitConnections(connections);

	// Eva of Beta is no user of Alpha until she is connected to it
	imtauth::ContractAudienceChange change;
	QVERIFY(audience->AddUsers(AddRequest("c1", {7}), change));
	QCOMPARE(Change(change), QStringList({QStringLiteral("added=0 already=0 removed=0"), QStringLiteral("users="), QStringLiteral("notFound=7")}));

	bool isNew = false;
	QVERIFY(connections->Connect(TenantId(1), UserId(7), imtauth::UserConnection::C_CODE, UserId(7), isNew));

	imtauth::ContractAudienceCandidateRequest request;
	request.tenantId = TenantId(1);
	request.contractId = "c1";
	request.text = QStringLiteral("eva");
	request.count = 20;
	imtauth::ContractAudienceCandidatePage page;
	QVERIFY(audience->ListCandidates(request, page));
	QCOMPARE(page.totalCount, 1);
	QCOMPARE(page.candidates.first().userName, QStringLiteral("Eva"));
	QVERIFY(!page.candidates.first().isMember);

	QVERIFY(audience->AddUsers(AddRequest("c1", {7}), change));
	QCOMPARE(Change(change), QStringList({QStringLiteral("added=1 already=0 removed=0"), QStringLiteral("users=7"), QStringLiteral("notFound=")}));
}

namespace
{


typedef icomp::TSimSharedComponentPtr<imtauthdb::CUserContractProposalsComp> ProposalsPtr;


imtauth::UserContractProposal Proposal(int tenantNumber, int userNumber, const QString& name, const QByteArray& productId = QByteArrayLiteral("P"))
{
	imtauth::UserContractProposal retVal;
	retVal.productId = productId;
	retVal.tenantId = TenantId(tenantNumber);
	retVal.userId = UserId(userNumber);
	retVal.name = name;
	retVal.terms = QStringLiteral("Terms of ") + name;
	retVal.message = QStringLiteral("Please");

	return retVal;
}


/**
	The proposals in their order: "<name>:<name of the other side>:<status>", then the total count.
*/
QStringList Proposals(
			ProposalsPtr& proposals,
			const QByteArray& tenantId,
			const QByteArray& userId,
			const QByteArray& productId = QByteArray(),
			bool isPendingOnly = false,
			const QString& text = QString(),
			int offset = 0,
			int count = -1)
{
	imtauth::UserContractProposalListRequest request;
	request.tenantId = tenantId;
	request.userId = userId;
	request.productId = productId;
	request.isPendingOnly = isPendingOnly;
	request.text = text;
	request.offset = offset;
	request.count = count;

	imtauth::UserContractProposalPage page;
	if (!proposals->ListProposals(request, page)){
		return {QStringLiteral("<failed>")};
	}

	static const QStringList statuses = {QStringLiteral("pending"), QStringLiteral("accepted"), QStringLiteral("declined"), QStringLiteral("withdrawn")};
	QStringList retVal;
	for (const imtauth::UserContractProposal& proposal : page.proposals){
		// A list carries no terms
		retVal << QStringLiteral("%1:%2:%3%4").arg(
					proposal.name,
					tenantId.isEmpty() ? proposal.tenantName : proposal.userName,
					statuses.value(int(proposal.status)),
					proposal.terms.isEmpty() ? QString() : QStringLiteral(":with terms"));
	}

	retVal << QString::number(page.totalCount);

	return retVal;
}


bool SetProposalTime(const QByteArray& proposalId, const QString& createdAt)
{
	return Exec(QStringLiteral(R"(UPDATE "UserContractProposals" SET "CreatedAt" = '%1' WHERE "Id" = '%2')")
				.arg(createdAt, QString::fromUtf8(proposalId)));
}


} // anonymous namespace


void CContractSqlTest::testContractProposals_StoredListedAndClosed()
{
	MemberProviderPtr provider;
	QVERIFY(SeedMembers(provider));

	ProposalsPtr proposals;
	proposals->SetRef("DatabaseEngine", s_fixturePtr->engine);
	proposals->InitComponent();

	// Eva proposes to Alpha and to Beta, Boris to Alpha in another product
	imtauth::UserContractProposal supply = Proposal(1, 7, QStringLiteral("Supply 100% 'fast'"));
	QVERIFY(proposals->AddProposal(supply));
	QVERIFY(!supply.proposalId.isEmpty());
	QCOMPARE(int(supply.status), int(imtauth::UserContractProposal::S_PENDING));
	QVERIFY(supply.createdAt.isValid());
	imtauth::UserContractProposal rent = Proposal(2, 7, QStringLiteral("Rent"));
	QVERIFY(proposals->AddProposal(rent));
	imtauth::UserContractProposal cleaning = Proposal(1, 3, QStringLiteral("Cleaning"), QByteArrayLiteral("Q"));
	QVERIFY(proposals->AddProposal(cleaning));

	// A proposal names its organization, its user and itself
	imtauth::UserContractProposal nameless = Proposal(1, 7, QStringLiteral("  "));
	QVERIFY(!proposals->AddProposal(nameless));
	imtauth::UserContractProposal toNobody = Proposal(1, 7, QStringLiteral("Lost"));
	toNobody.tenantId.clear();
	QVERIFY(!proposals->AddProposal(toNobody));

	QVERIFY(SetProposalTime(supply.proposalId, QStringLiteral("2026-01-03T10:00:00")));
	QVERIFY(SetProposalTime(rent.proposalId, QStringLiteral("2026-01-02T10:00:00")));
	QVERIFY(SetProposalTime(cleaning.proposalId, QStringLiteral("2026-01-01T10:00:00")));

	int count = -1;
	QVERIFY(proposals->CountPendingProposals(UserId(7), count));
	QCOMPARE(count, 2);
	QVERIFY(proposals->CountPendingProposals(UserId(9), count));
	QCOMPARE(count, 0);
	QVERIFY(!proposals->CountPendingProposals(QByteArray(), count));

	// The organization sees its proposals, the newest first, of every product or of one
	QCOMPARE(Proposals(proposals, TenantId(1), QByteArray()), QStringList({
				QStringLiteral("Supply 100% 'fast':Eva:pending"),
				QStringLiteral("Cleaning:Boris:pending"),
				QStringLiteral("2")}));
	QCOMPARE(Proposals(proposals, TenantId(1), QByteArray(), "P"), QStringList({QStringLiteral("Supply 100% 'fast':Eva:pending"), QStringLiteral("1")}));
	QCOMPARE(Proposals(proposals, TenantId(3), QByteArray()), QStringList({QStringLiteral("0")}));

	// The user sees its own ones with the organizations
	QCOMPARE(Proposals(proposals, QByteArray(), UserId(7)), QStringList({
				QStringLiteral("Supply 100% 'fast':Alpha:pending"),
				QStringLiteral("Rent:Beta:pending"),
				QStringLiteral("2")}));
	QCOMPARE(Proposals(proposals, TenantId(1), UserId(7)), QStringList({QStringLiteral("<failed>")}));
	QCOMPARE(Proposals(proposals, QByteArray(), QByteArray()), QStringList({QStringLiteral("<failed>")}));

	// The text finds the name of the proposal or of the other side, its wildcards and quotes as text
	QCOMPARE(Proposals(proposals, TenantId(1), QByteArray(), QByteArray(), false, QStringLiteral("BORIS")), QStringList({QStringLiteral("Cleaning:Boris:pending"), QStringLiteral("1")}));
	QCOMPARE(Proposals(proposals, TenantId(1), QByteArray(), QByteArray(), false, QStringLiteral("100%")), QStringList({QStringLiteral("Supply 100% 'fast':Eva:pending"), QStringLiteral("1")}));
	QCOMPARE(Proposals(proposals, TenantId(1), QByteArray(), QByteArray(), false, QStringLiteral("'fast'")), QStringList({QStringLiteral("Supply 100% 'fast':Eva:pending"), QStringLiteral("1")}));
	QCOMPARE(Proposals(proposals, TenantId(1), QByteArray(), QByteArray(), false, QStringLiteral("_")), QStringList({QStringLiteral("0")}));
	QCOMPARE(Proposals(proposals, QByteArray(), UserId(7), QByteArray(), false, QStringLiteral("bet")), QStringList({QStringLiteral("Rent:Beta:pending"), QStringLiteral("1")}));

	// A portion, and the count only
	QCOMPARE(Proposals(proposals, TenantId(1), QByteArray(), QByteArray(), false, QString(), 1, 1), QStringList({QStringLiteral("Cleaning:Boris:pending"), QStringLiteral("2")}));
	QCOMPARE(Proposals(proposals, TenantId(1), QByteArray(), QByteArray(), false, QString(), 0, 0), QStringList({QStringLiteral("2")}));

	// One proposal comes with its terms
	imtauth::UserContractProposal read;
	bool isFound = false;
	QVERIFY(proposals->GetProposal(supply.proposalId, read, isFound));
	QVERIFY(isFound);
	QCOMPARE(read.name, QStringLiteral("Supply 100% 'fast'"));
	QCOMPARE(read.terms, QStringLiteral("Terms of Supply 100% 'fast'"));
	QCOMPARE(read.message, QStringLiteral("Please"));
	QCOMPARE(read.productId, QByteArrayLiteral("P"));
	QCOMPARE(read.tenantName, QStringLiteral("Alpha"));
	QCOMPARE(read.userName, QStringLiteral("Eva"));
	QVERIFY(proposals->GetProposal("missing", read, isFound));
	QVERIFY(!isFound);
	QVERIFY(proposals->GetProposal(QByteArray(), read, isFound));
	QVERIFY(!isFound);

	// Closed once: accepted with its draft, the second answer changes nothing
	bool isClosed = false;
	QVERIFY(proposals->CloseProposal(supply.proposalId, imtauth::UserContractProposal::S_ACCEPTED, "contract-1", QString(), UserId(1), isClosed));
	QVERIFY(isClosed);
	QVERIFY(proposals->CloseProposal(supply.proposalId, imtauth::UserContractProposal::S_DECLINED, QByteArray(), QStringLiteral("No"), UserId(1), isClosed));
	QVERIFY(!isClosed);
	QVERIFY(proposals->GetProposal(supply.proposalId, read, isFound));
	QCOMPARE(int(read.status), int(imtauth::UserContractProposal::S_ACCEPTED));
	QCOMPARE(read.contractId, QByteArrayLiteral("contract-1"));
	QVERIFY(read.reason.isEmpty());
	QCOMPARE(read.respondedByUserId, UserId(1));
	QVERIFY(read.respondedAt.isValid());

	// Declined with its reason, kept as written
	QVERIFY(proposals->CloseProposal(cleaning.proposalId, imtauth::UserContractProposal::S_DECLINED, QByteArray(), QStringLiteral("Not %1 now '"), UserId(1), isClosed));
	QVERIFY(isClosed);
	QVERIFY(proposals->GetProposal(cleaning.proposalId, read, isFound));
	QCOMPARE(read.reason, QStringLiteral("Not %1 now '"));
	QVERIFY(read.contractId.isEmpty());
	QVERIFY(!proposals->CloseProposal(rent.proposalId, imtauth::UserContractProposal::S_PENDING, QByteArray(), QString(), UserId(7), isClosed));
	QVERIFY(!proposals->CloseProposal(QByteArray(), imtauth::UserContractProposal::S_WITHDRAWN, QByteArray(), QString(), UserId(7), isClosed));

	// The pending ones come first, the answered ones stay listed
	QVERIFY(proposals->CountPendingProposals(UserId(7), count));
	QCOMPARE(count, 1);
	QCOMPARE(Proposals(proposals, QByteArray(), UserId(7)), QStringList({
				QStringLiteral("Rent:Beta:pending"),
				QStringLiteral("Supply 100% 'fast':Alpha:accepted"),
				QStringLiteral("2")}));
	QCOMPARE(Proposals(proposals, QByteArray(), UserId(7), QByteArray(), true), QStringList({QStringLiteral("Rent:Beta:pending"), QStringLiteral("1")}));
	QCOMPARE(Proposals(proposals, TenantId(1), QByteArray(), QByteArray(), true), QStringList({QStringLiteral("0")}));

	// Taken back by the user
	QVERIFY(proposals->CloseProposal(rent.proposalId, imtauth::UserContractProposal::S_WITHDRAWN, QByteArray(), QString(), UserId(7), isClosed));
	QVERIFY(isClosed);
	QCOMPARE(Proposals(proposals, QByteArray(), UserId(7)), QStringList({
				QStringLiteral("Supply 100% 'fast':Alpha:accepted"),
				QStringLiteral("Rent:Beta:withdrawn"),
				QStringLiteral("2")}));
}

namespace
{


typedef icomp::TSimSharedComponentPtr<imtauthdb::CContractGroupMembersComp> GroupMembersPtr;


/**
	The groups of the users of SeedAudience in the documents of their users. G2 is below G1, G3 apart:
	Olga (1) is in G1, Anna_100% (2) in G2, Boris (3) in G3 and his older version in G1, the nameless 4 in G1 and G3;
	of the users in G1 Zoe (8) is disabled, Dmitri (6) left Alpha, Eva (7) is a member of Beta and Kira (13) of no organization.
*/
bool SeedGroupMembers(GroupMembersPtr& members)
{
	MemberProviderPtr provider;
	AudiencePtr audience;
	if (!SeedAudience(provider, audience)){
		return false;
	}

	const bool isPostgres = s_enginePtr->GetDatabaseDriverId() == QByteArrayLiteral("QPSQL");
	auto setGroups = [](int userNumber, const QString& groups){
		return Exec(QStringLiteral(R"(UPDATE "Users" SET "Document" = '{"Groups":[%1]}' WHERE "DocumentId" = '%2' AND "State" <> 'InActive')")
					.arg(groups, QString::fromUtf8(UserId(userNumber))));
	};

	const bool isSeeded = Exec(QStringLiteral(R"(ALTER TABLE "Users" ADD COLUMN "Document" %1)").arg(isPostgres ? QStringLiteral("JSONB") : QStringLiteral("TEXT")))
				&& Exec(QStringLiteral(R"(UPDATE "Users" SET "Document" = '{"Groups":[]}')"))
				&& setGroups(1, QStringLiteral(R"("G1")"))
				&& setGroups(2, QStringLiteral(R"("G2")"))
				&& setGroups(3, QStringLiteral(R"("G3")"))
				&& Exec(QStringLiteral(R"(UPDATE "Users" SET "Document" = '{"Groups":["G1"]}' WHERE "Id" = '3-old')"))
				&& setGroups(4, QStringLiteral(R"("G1","G3")"))
				&& setGroups(6, QStringLiteral(R"("G1")"))
				&& setGroups(7, QStringLiteral(R"("G1")"))
				&& setGroups(8, QStringLiteral(R"("G1")"))
				&& setGroups(13, QStringLiteral(R"("G1")"));
	if (!isSeeded){
		return false;
	}

	members->SetRef("DatabaseEngine", s_fixturePtr->engine);
	members->InitComponent();

	return true;
}


imtauth::ContractGroupMemberScope GroupScope(const QByteArray& contractId, const QByteArrayList& groupIds = {"G1", "G2"})
{
	imtauth::ContractGroupMemberScope retVal;
	retVal.contractId = contractId;
	retVal.tenantId = TenantId(1);
	retVal.groupIds = groupIds;

	return retVal;
}


QString GroupMemberName(const imtauth::ContractGroupMemberEntry& entry)
{
	return entry.userId == UserId(4) ? QStringLiteral("4") : entry.userName;
}


QStringList GroupMembers(GroupMembersPtr& members, const imtauth::ContractGroupMemberListRequest& request)
{
	imtauth::ContractGroupMemberPage page;
	if (!members->ListMembers(request, page)){
		return {QStringLiteral("error")};
	}

	static const QStringList answers = {QStringLiteral("pending"), QStringLiteral("accepted"), QStringLiteral("declined")};
	QStringList retVal;
	for (const imtauth::ContractGroupMemberEntry& entry : std::as_const(page.entries)){
		QString row = GroupMemberName(entry) + QLatin1Char(':') + answers.value(int(entry.answer));
		if (!entry.comment.isEmpty()){
			row += QLatin1Char(':') + entry.comment;
		}

		retVal << row;
	}

	retVal << QStringLiteral("%1/%2 accepted=%3 declined=%4").arg(page.totalCount).arg(page.memberCount).arg(page.acceptedCount).arg(page.declinedCount);

	return retVal;
}


imtauth::ContractGroupMemberListRequest GroupMemberRequest(const QByteArray& contractId, const QString& text = QString(), int answer = -1, int offset = 0, int count = 50)
{
	imtauth::ContractGroupMemberListRequest retVal;
	retVal.scope = GroupScope(contractId);
	retVal.text = text;
	retVal.answer = answer;
	retVal.offset = offset;
	retVal.count = count;

	return retVal;
}


} // anonymous namespace


void CContractSqlTest::testGroupMembers_PagesCountsAndAnswers()
{
	GroupMembersPtr members;
	QVERIFY(SeedGroupMembers(members));
	QVERIFY(Answer("k1", 1, true));
	QVERIFY(Answer("k1", 2, false, QStringLiteral("Not my contract")));
	QVERIFY(Answer("k2", 4, true));

	// The active members of Alpha in the groups, by name: the nameless one by its ID, which sorts first
	QCOMPARE(GroupMembers(members, GroupMemberRequest("k1")), QStringList({
				QStringLiteral("4:pending"),
				QStringLiteral("Anna_100%:declined:Not my contract"),
				QStringLiteral("Olga:accepted"),
				QStringLiteral("3/3 accepted=1 declined=1")}));
	QCOMPARE(GroupMembers(members, GroupMemberRequest("k1", QString(), -1, 1, 1)), QStringList({
				QStringLiteral("Anna_100%:declined:Not my contract"),
				QStringLiteral("3/3 accepted=1 declined=1")}));
	QCOMPARE(GroupMembers(members, GroupMemberRequest("k1", QString(), -1, 3, 10)), QStringList({QStringLiteral("3/3 accepted=1 declined=1")}));
	QCOMPARE(GroupMembers(members, GroupMemberRequest("k1", QString(), -1, 0, 0)), QStringList({QStringLiteral("3/3 accepted=1 declined=1")}));

	// The name ignores the case and the wildcards; the answer selects
	QCOMPARE(GroupMembers(members, GroupMemberRequest("k1", QStringLiteral("OL"))), QStringList({QStringLiteral("Olga:accepted"), QStringLiteral("1/3 accepted=1 declined=1")}));
	QCOMPARE(GroupMembers(members, GroupMemberRequest("k1", QStringLiteral("%"))), QStringList({
				QStringLiteral("Anna_100%:declined:Not my contract"),
				QStringLiteral("1/3 accepted=1 declined=1")}));
	QCOMPARE(GroupMembers(members, GroupMemberRequest("k1", QStringLiteral("x' OR '1' = '1"))), QStringList({QStringLiteral("0/3 accepted=1 declined=1")}));
	QCOMPARE(GroupMembers(members, GroupMemberRequest("k1", QString(), int(imtauth::ContractGroupMemberEntry::A_PENDING))), QStringList({
				QStringLiteral("4:pending"),
				QStringLiteral("1/3 accepted=1 declined=1")}));
	QCOMPARE(GroupMembers(members, GroupMemberRequest("k1", QString(), int(imtauth::ContractGroupMemberEntry::A_DECLINED) + 1)), QStringList({QStringLiteral("0/3 accepted=1 declined=1")}));

	// The answers of another contract are not these
	QCOMPARE(GroupMembers(members, GroupMemberRequest("k2")).constLast(), QStringLiteral("3/3 accepted=1 declined=0"));

	// Every user with the groups it is put in
	imtauth::ContractGroupMemberEntries entries;
	QVERIFY(members->GetMembers(GroupScope("k1"), entries));
	QCOMPARE(entries.size(), 3);
	QCOMPARE(entries[0].groupIds, QByteArrayList({"G1", "G3"}));
	QCOMPARE(entries[1].groupIds, QByteArrayList({"G2"}));
	QCOMPARE(entries[1].answer, imtauth::ContractGroupMemberEntry::A_DECLINED);
	QVERIFY(members->GetMembers(GroupScope("k1", {"G3"}), entries));
	QCOMPARE(entries.size(), 2);
	QCOMPARE(GroupMemberName(entries[0]), QStringLiteral("4"));
	QCOMPARE(GroupMemberName(entries[1]), QStringLiteral("Boris"));
	QVERIFY(members->GetMembers(GroupScope("k1", {}), entries));
	QVERIFY(entries.isEmpty());

	// Only the users asked about; an ID is a literal, not a part of the query
	QByteArrayList memberIds;
	QVERIFY(members->FilterMembers(GroupScope("k1"), {UserId(1), UserId(3), UserId(6), UserId(7), UserId(8), UserId(13), UserId(1), "x' OR '1' = '1"}, memberIds));
	QCOMPARE(UserNumbers(memberIds), QStringList({QStringLiteral("1")}));
	QVERIFY(members->FilterMembers(GroupScope("k1"), {}, memberIds));
	QVERIFY(memberIds.isEmpty());

	// The ones who did not answer, a portion at a time by the ID
	QByteArrayList userIds;
	QVERIFY(members->GetUnansweredMemberIds(GroupScope("k2"), QByteArray(), 1, userIds));
	QCOMPARE(UserNumbers(userIds), QStringList({QStringLiteral("1")}));
	QVERIFY(members->GetUnansweredMemberIds(GroupScope("k2"), userIds.constLast(), 1, userIds));
	QCOMPARE(UserNumbers(userIds), QStringList({QStringLiteral("2")}));
	QVERIFY(members->GetUnansweredMemberIds(GroupScope("k2"), userIds.constLast(), 1, userIds));
	QVERIFY(userIds.isEmpty());
	QVERIFY(members->GetUnansweredMemberIds(GroupScope("k1"), QByteArray(), 10, userIds));
	QCOMPARE(UserNumbers(userIds), QStringList({QStringLiteral("4")}));

	// A user who leaves the organization is no longer a user of its groups
	QVERIFY(Exec(QStringLiteral(R"(UPDATE "TenantMemberships" SET "IsActive" = FALSE WHERE "UserId" = '%1')").arg(QString::fromUtf8(UserId(1)))));
	QCOMPARE(GroupMembers(members, GroupMemberRequest("k1")).constLast(), QStringLiteral("2/2 accepted=0 declined=1"));
}


void CContractSqlTest::testGroupMembers_QueriesDoNotGrowWithTheUsers()
{
	GroupMembersPtr members;
	QVERIFY(SeedGroupMembers(members));

	// Many users in the groups, half of them answered
	auto addUsers = [](int first, int count){
		QStringList users;
		QStringList memberships;
		QStringList answers;
		for (int number = first; number < first + count; ++number){
			const QString userId = QString::fromUtf8(UserId(number));
			users << QStringLiteral(R"(('%1-Active', '%2', 'User %1', 'Active', '{"Groups":["G2"]}'))").arg(number).arg(userId);
			memberships << QStringLiteral(R"(('%1', '%2', TRUE, ''))").arg(userId, QString::fromUtf8(TenantId(1)));
			if (number % 2 == 0){
				answers << QStringLiteral(R"(('k1.%1', 'k1', '%1', 1, '2026-01-05T10:00:00', NULL))").arg(userId);
			}
		}

		return Exec(QStringLiteral(R"(INSERT INTO "Users" ("Id", "DocumentId", "Name", "State", "Document") VALUES )") + users.join(QStringLiteral(", ")))
					&& Exec(QStringLiteral(R"(INSERT INTO "TenantMemberships" ("UserId", "TenantId", "IsActive", "OrgPermissions") VALUES )") + memberships.join(QStringLiteral(", ")))
					&& Exec(QStringLiteral(R"(INSERT INTO "ContractMemberAcceptances" ("Id", "ContractId", "UserId", "IsAccepted", "AnsweredAt", "Data") VALUES )") + answers.join(QStringLiteral(", ")));
	};

	auto queriesOfAPage = [&members](int& memberCount){
		imtauth::ContractGroupMemberPage page;
		s_enginePtr->ResetQueryCount();
		const bool isRead = members->ListMembers(GroupMemberRequest("k1"), page);
		memberCount = page.memberCount;

		return isRead && page.entries.size() == 50 ? s_enginePtr->GetQueryCount() : -1;
	};

	QVERIFY(addUsers(100, 200));
	int memberCount = 0;
	const int fewQueries = queriesOfAPage(memberCount);
	QCOMPARE(memberCount, 203);
	QVERIFY(fewQueries > 0);

	QVERIFY(addUsers(300, 2000));
	QCOMPARE(queriesOfAPage(memberCount), fewQueries);
	QCOMPARE(memberCount, 2203);

	// The users asked about are looked up a portion of hundreds at a time
	QByteArrayList askedIds;
	for (int number = 100; number < 1300; ++number){
		askedIds << UserId(number);
	}

	QByteArrayList memberIds;
	s_enginePtr->ResetQueryCount();
	QVERIFY(members->FilterMembers(GroupScope("k1"), askedIds, memberIds));
	QCOMPARE(memberIds.size(), 1200);
	QCOMPARE(s_enginePtr->GetQueryCount(), 3);

	// The ones who did not answer, a portion at a time
	QByteArrayList userIds;
	s_enginePtr->ResetQueryCount();
	QVERIFY(members->GetUnansweredMemberIds(GroupScope("k1"), QByteArray(), 1000, userIds));
	QCOMPARE(userIds.size(), 1000);
	QCOMPARE(s_enginePtr->GetQueryCount(), 1);
}


namespace
{

typedef icomp::TSimSharedComponentPtr<imtauthdb::CContractEventDbDelegateComp> EventDelegatePtr;
typedef icomp::TSimSharedComponentPtr<imtauthdb::CContractJournalComp> JournalPtr;


// The delegate and the journal as the composition ContractEventSqlRepository configures them
void ConfigureJournal(
			EventDelegatePtr& delegate,
			JournalPtr& journal,
			icomp::TSimComponentsFactory<imtauth::CContractEventInfoComp>& eventFactory)
{
	delegate->SetRef("DatabaseEngine", s_fixturePtr->engine);
	delegate->SetFactory("EventFactory", &eventFactory);
	delegate->SetIdAttr("TableName", "TenantContractEvents");
	delegate->SetIdAttr("ObjectIdColumn", "Id");
	delegate->SetIdAttr("CreateTableScriptPath", "CreateContractEventsTable.sql");
	delegate->SetBoolAttr("AutoCreateTable", true);
	delegate->InitComponent();

	journal->SetRef("DatabaseEngine", s_fixturePtr->engine);
	journal->SetFactory("EventFactory", &eventFactory);
	journal->SetIdAttr("TableName", "TenantContractEvents");
	journal->InitComponent();
}


bool InsertEvent(
			EventDelegatePtr& delegate,
			const QByteArray& eventId,
			const QByteArray& contractId,
			imtauth::IContractEventInfo::EventType type,
			const QByteArray& tenantId,
			int minute,
			bool isPrivate = false,
			const QByteArray& peerTenantId = QByteArray(),
			const QByteArray& subjectId = QByteArray())
{
	// As the manager stores them: with the identifier
	imtauth::CIdentifiableContractEventInfo event;
	event.SetEventId(eventId);
	event.SetContractId(contractId);
	event.SetEventType(type);
	event.SetTenantId(tenantId);
	event.SetTime(s_start.addSecs(60 * minute));
	event.SetPrivate(isPrivate);
	event.SetPeerTenantId(peerTenantId);
	event.SetSubjectId(subjectId);

	const imtdb::ISqlDatabaseObjectDelegate::NewObjectQuery query = delegate->CreateNewObjectQuery(
				QByteArrayLiteral("ContractEvent"), eventId, QString(), QString(), &event, nullptr);

	return !query.query.isEmpty() && Exec(QString::fromUtf8(query.query));
}


QStringList EventIds(const imtauth::ContractEventPage& page)
{
	QStringList retVal;
	for (const imtauth::IContractEventInfoSharedPtr& eventPtr : page.events){
		retVal << QString::fromUtf8(eventPtr->GetEventId());
	}

	return retVal;
}


} // namespace


/**
	A journal stored before the columns of the privacy gets them filled once; a page is cut in the database, the newest
	first, with the private records of the reader and of the records about it only.
*/
void CContractSqlTest::testJournal_PagesPrivacyKindsAndAnOlderDatabase()
{
	using EventType = imtauth::IContractEventInfo;
	icomp::TSimComponentsFactory<imtauth::CContractEventInfoComp> eventFactory;
	QVERIFY(Exec(QStringLiteral(R"(DROP TABLE IF EXISTS "TenantContractEvents")")));

	{
		EventDelegatePtr delegate;
		JournalPtr journal;
		ConfigureJournal(delegate, journal, eventFactory);

		// 120 common records of c1 and the private ones, the newest
		for (int index = 0; index < 120; ++index){
			QVERIFY(InsertEvent(delegate, QByteArray("e") + QByteArray::number(index).rightJustified(3, '0'), "c1", EventType::ET_UPDATED, "A", index));
		}

		QVERIFY(InsertEvent(delegate, "pA", "c1", EventType::ET_PRIVATE_INFO_CHANGED, "A", 200, true));
		QVERIFY(InsertEvent(delegate, "pBA", "c1", EventType::ET_DOCUMENTS_SHARED, "B", 201, true, "A"));
		QVERIFY(InsertEvent(delegate, "pB", "c1", EventType::ET_REMINDER_SENT, "B", 202, true, QByteArray(), "k1"));
		QVERIFY(InsertEvent(delegate, "other", "c2", EventType::ET_UPDATED, "A", 300));
	}

	// The table of the version before the columns
	QVERIFY(Exec(QStringLiteral(
				R"(CREATE TABLE "TenantContractEventsOld" AS SELECT "Id", "ContractId", "TenantId", "Type", "Time", "Data" FROM "TenantContractEvents")")));
	QVERIFY(Exec(QStringLiteral(R"(DROP TABLE "TenantContractEvents")")));
	QVERIFY(Exec(QStringLiteral(R"(ALTER TABLE "TenantContractEventsOld" RENAME TO "TenantContractEvents")")));

	// The records are filled a page at a time, one statement for each page
	EventDelegatePtr delegate;
	JournalPtr journal;
	s_enginePtr->ResetQueryCount();
	ConfigureJournal(delegate, journal, eventFactory);
	QVERIFY2(s_enginePtr->GetQueryCount() < 20, qPrintable(QString::number(s_enginePtr->GetQueryCount())));
	QCOMPARE(SelectStrings(QStringLiteral(R"(SELECT "Id" FROM "TenantContractEvents" WHERE "IsPrivate" = 1)")), QStringList({"pA", "pB", "pBA"}));
	QCOMPARE(SelectStrings(QStringLiteral(R"(SELECT "Id" || ':' || "PeerTenantId" || ':' || "SubjectId" FROM "TenantContractEvents" WHERE "Id" LIKE 'p%')")),
				QStringList({"pA::", "pB::k1", "pBA:A:"}));

	// A record stored after the columns writes them
	QVERIFY(InsertEvent(delegate, "pC", "c1", EventType::ET_PRIVATE_INFO_CHANGED, "C", 203, true));
	QCOMPARE(SelectStrings(QStringLiteral(R"(SELECT "Id" FROM "TenantContractEvents" WHERE "IsPrivate" = 1)")), QStringList({"pA", "pB", "pBA", "pC"}));

	imtauth::ContractEventListRequest request;
	request.contractId = "c1";
	request.tenantId = "A";
	imtauth::ContractEventPage page;
	s_enginePtr->ResetQueryCount();
	QVERIFY(journal->ListEvents(request, page));
	QCOMPARE(s_enginePtr->GetQueryCount(), 2);
	QCOMPARE(page.totalCount, 122);
	QCOMPARE(page.events.size(), 50);
	QCOMPARE(EventIds(page).mid(0, 3), QStringList({"pBA", "pA", "e119"}));

	request.offset = 100;
	QVERIFY(journal->ListEvents(request, page));
	QCOMPARE(page.events.size(), 22);
	QCOMPARE(EventIds(page).last(), QStringLiteral("e000"));

	// The other parties see the common records and their own
	request.offset = 0;
	request.count = 3;
	request.tenantId = "B";
	QVERIFY(journal->ListEvents(request, page));
	QCOMPARE(page.totalCount, 122);
	QCOMPARE(EventIds(page), QStringList({"pB", "pBA", "e119"}));
	request.tenantId = "D";
	QVERIFY(journal->ListEvents(request, page));
	QCOMPARE(page.totalCount, 120);

	// A private record without an organization is not seen by a reader without one
	QVERIFY(InsertEvent(delegate, "pNone", "c1", EventType::ET_PRIVATE_INFO_CHANGED, QByteArray(), 204, true));
	request.tenantId.clear();
	QVERIFY(journal->ListEvents(request, page));
	QCOMPARE(page.totalCount, 120);
	QVERIFY(Exec(QStringLiteral(R"(DELETE FROM "TenantContractEvents" WHERE "Id" = 'pNone')")));

	// The kinds
	request.tenantId = "A";
	request.count = 50;
	request.eventTypes = {int(EventType::ET_PRIVATE_INFO_CHANGED), int(EventType::ET_DOCUMENTS_SHARED)};
	QVERIFY(journal->ListEvents(request, page));
	QCOMPARE(EventIds(page), QStringList({"pBA", "pA"}));
	request.offset = 5;
	s_enginePtr->ResetQueryCount();
	QVERIFY(journal->ListEvents(request, page));
	QCOMPARE(page.totalCount, 2);
	QVERIFY(page.events.isEmpty());
	QCOMPARE(s_enginePtr->GetQueryCount(), 1);

	// A record without the privacy is private: a database written by an older server after the columns were added
	QVERIFY(Exec(QStringLiteral(R"(UPDATE "TenantContractEvents" SET "IsPrivate" = NULL WHERE "Id" = 'e000')")));
	request = imtauth::ContractEventListRequest();
	request.contractId = "c1";
	request.tenantId = "D";
	QVERIFY(journal->ListEvents(request, page));
	QCOMPARE(page.totalCount, 119);

	// The next start leaves the columns
	EventDelegatePtr restarted;
	JournalPtr restartedJournal;
	ConfigureJournal(restarted, restartedJournal, eventFactory);
	QCOMPARE(SelectStrings(QStringLiteral(R"(SELECT "Id" FROM "TenantContractEvents" WHERE "IsPrivate" IS NULL)")), QStringList({"e000"}));

	// The reminder looks for its record in one query
	bool isFound = false;
	s_enginePtr->ResetQueryCount();
	QVERIFY(journal->FindEvent("c1", "B", EventType::ET_REMINDER_SENT, "k1", isFound));
	QVERIFY(isFound);
	QCOMPARE(s_enginePtr->GetQueryCount(), 1);
	QVERIFY(journal->FindEvent("c1", "B", EventType::ET_REMINDER_SENT, "k2", isFound));
	QVERIFY(!isFound);
	QVERIFY(journal->FindEvent("c1", "A", EventType::ET_REMINDER_SENT, "k1", isFound));
	QVERIFY(!isFound);
	QVERIFY(journal->FindEvent("c2", "B", EventType::ET_REMINDER_SENT, "k1", isFound));
	QVERIFY(!isFound);
}

/**
	The contracts of a listing are read by their IDs in portions, one query each, as the contract manager reads them.
*/
void CContractSqlTest::testContracts_ReadByTheirIdsInPortions()
{
	QByteArrayList ids;
	for (int index = 0; index < 450; ++index){
		const QByteArray contractId = QByteArray("c") + QByteArray::number(index).rightJustified(4, '0');
		imtauth::CIdentifiableContractInfo contract;
		FillContract(contract, contractId, {"A", "B"});
		QVERIFY(Insert(contract));
		ids.append(contractId);
	}

	// A removed contract is not found, an ID like a pattern matches nothing more
	ids.append("missing");
	ids.append("c%");

	QByteArrayList readIds;
	const auto visit = [&readIds](const QByteArray& id, const imtbase::IObjectCollection::DataPtr& dataPtr){
		const auto* contractPtr = dynamic_cast<const imtauth::IContractInfo*>(dataPtr.GetPtr());
		if (contractPtr == nullptr || contractPtr->GetContractId() != id){
			return false;
		}

		readIds.append(id);

		return true;
	};

	s_enginePtr->ResetQueryCount();
	QVERIFY(imtauth::CollectionSelection::ReadObjectsByIds(*s_collectionPtr, ids.mid(0, 200), 200, visit));
	const int portionQueryCount = s_enginePtr->GetQueryCount();
	QCOMPARE(readIds.size(), 200);
	QVERIFY(portionQueryCount <= 2);

	readIds.clear();
	s_enginePtr->ResetQueryCount();
	QVERIFY(imtauth::CollectionSelection::ReadObjectsByIds(*s_collectionPtr, ids, 200, visit));
	QCOMPARE(s_enginePtr->GetQueryCount(), 3 * portionQueryCount);
	QCOMPARE(readIds.size(), 450);
	std::sort(readIds.begin(), readIds.end());
	QCOMPARE(readIds, ids.mid(0, 450));
}


/**
	Whether two organizations share a concluded contract is selected in the database by both parties, the product and the
	state, as the contract manager asks when an organization is added to a contract.
*/
void CContractSqlTest::testCommonContract_SelectedByBothPartiesAndTheState()
{
	const auto conclude = [](imtauth::IContractInfo& contract){
		imtauth::IContractInfo::Parties parties = contract.GetParties();
		for (imtauth::IContractInfo::Party& party : parties){
			party.state = imtauth::IContractInfo::PS_SIGNED;
		}

		contract.SetParties(parties);
		contract.SetSignedAt(s_start);
	};

	imtauth::CIdentifiableContractInfo common, negotiated, other, otherProduct, many;
	FillContract(common, "common", {"A", "B"});
	conclude(common);
	FillContract(negotiated, "negotiated", {"A", "B"});
	FillContract(other, "other", {"A", "C"});
	conclude(other);
	FillContract(otherProduct, "otherProduct", {"B", "A"}, true, s_otherProductId);
	conclude(otherProduct);
	FillContract(many, "many", {"C", "B", "A"});
	conclude(many);
	for (const imtauth::IContractInfo* contractPtr : {static_cast<imtauth::IContractInfo*>(&common), static_cast<imtauth::IContractInfo*>(&negotiated),
				static_cast<imtauth::IContractInfo*>(&other), static_cast<imtauth::IContractInfo*>(&otherProduct), static_cast<imtauth::IContractInfo*>(&many)}){
		QVERIFY(Insert(*contractPtr));
	}

	const QString concluded = QStringLiteral("%1,%2").arg(int(imtauth::CS_SIGNED)).arg(int(imtauth::CS_ACTIVE));
	const auto select = [&concluded](const QByteArray& tenantId, const QByteArray& otherTenantId, const QByteArray& productId){
		return SelectIds(CFilter()
					.Set("PartyTenantId", QString::fromUtf8(tenantId))
					.Set("PartyTenantIds", QString::fromUtf8(otherTenantId))
					.Set("ProductId", QString::fromUtf8(productId))
					.Set("ContractStates", concluded));
	};

	QCOMPARE(select("A", "B", s_productId), QStringList({"common", "many"}));
	QCOMPARE(select("B", "A", s_otherProductId), QStringList({"otherProduct"}));
	QCOMPARE(select("A", "C", s_productId), QStringList({"many", "other"}));
	QCOMPARE(select("B", "D", s_productId), QStringList());
}


/**
	The reminder reads the contracts that can end or renew a portion at a time, by their IDs after a cursor, as
	CContractManagerComp::GetContractsEndingWithin selects them.
*/
void CContractSqlTest::testEndingContracts_PortionsAfterACursor()
{
	QStringList expected;
	for (int index = 0; index < 450; ++index){
		const QByteArray contractId = QByteArray("r") + QByteArray::number(index).rightJustified(4, '0');
		imtauth::CIdentifiableContractInfo contract;
		FillContract(contract, contractId, {"A", "B"});
		imtauth::IContractInfo::Parties parties = contract.GetParties();
		for (imtauth::IContractInfo::Party& party : parties){
			party.state = imtauth::IContractInfo::PS_SIGNED;
		}

		contract.SetParties(parties);
		contract.SetSignedAt(s_start);
		contract.SetAutoRenew(true);
		contract.SetTermDays(365);
		contract.SetRenewalPeriodDays(365);
		QVERIFY(Insert(contract));
		expected << QString::fromUtf8(contractId);
	}

	// A draft does not end
	imtauth::CIdentifiableContractInfo draft;
	FillContract(draft, "draft", {"A", "B"}, false);
	QVERIFY(Insert(draft));

	const QString concluded = QStringLiteral("%1,%2").arg(int(imtauth::CS_SIGNED)).arg(int(imtauth::CS_ACTIVE));
	QStringList read;
	QByteArray cursor;
	int portionCount = 0;
	do{
		const QStringList portion = SelectIds(CFilter().Set("EndingWithinDays", QStringLiteral("90")).Set("ContractStates", concluded).After(cursor), 0, 200, false);
		QVERIFY(portion.size() <= 200);
		QVERIFY(!portion.contains(QStringLiteral("<error>")));
		read += portion;
		cursor = portion.size() == 200 ? portion.last().toUtf8() : QByteArray();
		++portionCount;
	} while (!cursor.isEmpty() && portionCount < 10);

	QCOMPARE(portionCount, 3);
	QCOMPARE(read, expected);
}


/**
	The contracts announced when only the time changes them, as CContractManagerComp::AnnounceTimeChanges selects them.
*/
void CContractSqlTest::testTimeChanges_StartsEndsAndAllocations()
{
	const QDateTime from = s_start.addDays(10);
	const QDateTime to = from.addSecs(15);
	auto insert = [&](const QByteArray& contractId, const QDateTime& start, const QDateTime& end, const QDateTime& allocationEnd){
		imtauth::CIdentifiableContractInfo contract;
		FillContract(contract, contractId, {"A", "B"});
		imtauth::IContractInfo::Parties parties = contract.GetParties();
		for (imtauth::IContractInfo::Party& party : parties){
			party.state = imtauth::IContractInfo::PS_SIGNED;
		}

		contract.SetParties(parties);
		contract.SetSignedAt(s_start);
		contract.SetEffectiveFrom(start);
		contract.SetValidUntil(end);
		imtauth::IContractInfo::Allocation allocation = MakeAllocation(contractId + "-a", "A", "B");
		allocation.validUntil = allocationEnd;
		contract.SetAllocations({allocation});

		return Insert(contract);
	};

	const QDateTime later = s_start.addDays(100);
	QVERIFY(insert("allocation", s_start, later, from.addSecs(5)));
	QVERIFY(insert("ends", s_start, to, QDateTime()));
	QVERIFY(insert("endedBefore", s_start, from, QDateTime()));
	QVERIFY(insert("endsAfter", s_start, to.addMSecs(1), QDateTime()));
	QVERIFY(insert("starts", from.addMSecs(1), later, QDateTime()));
	QVERIFY(insert("unchanged", s_start, later, later));

	QStringList selected = SelectIds(CFilter().Set("TimeChangesWithin", from.toString(Qt::ISODateWithMs) + QLatin1Char('/') + to.toString(Qt::ISODateWithMs)), 0, -1, false);
	selected.sort();
	QCOMPARE(selected, QStringList({"allocation", "ends", "starts"}));
}


void CContractSqlTest::testFrameworkIds_SelectTheContractsUnderIt()
{
	auto insert = [&](const QByteArray& contractId, imtauth::IContractInfo::ReferenceType type, const QByteArray& referencedId){
		imtauth::CIdentifiableContractInfo contract;
		FillContract(contract, contractId, {"A", "B"});
		imtauth::IContractInfo::Reference reference;
		reference.contractId = referencedId;
		reference.type = type;
		contract.SetReferences({reference});

		return Insert(contract);
	};

	QVERIFY(insert("childA", imtauth::IContractInfo::RT_FRAMEWORK, "frameworkA"));
	QVERIFY(insert("childB", imtauth::IContractInfo::RT_FRAMEWORK, "frameworkB"));
	QVERIFY(insert("childC", imtauth::IContractInfo::RT_FRAMEWORK, "frameworkC"));
	QVERIFY(insert("related", imtauth::IContractInfo::RT_RELATED, "frameworkA"));

	QStringList selected = SelectIds(CFilter().Set("FrameworkIds", QStringLiteral("frameworkA,frameworkB")), 0, -1, false);
	selected.sort();
	QCOMPARE(selected, QStringList({"childA", "childB"}));
	QCOMPARE(SelectIds(CFilter().Set("FrameworkIds", QString()), 0, -1, false), QStringList());

	// The ends of a framework contract that the contracts under it do not have yet
	QCOMPARE(SelectIds(CFilter().Set("PendingEndsOnly", QStringLiteral("1")), 0, -1, false), QStringList());
	imtauth::CIdentifiableContractInfo waiting;
	FillContract(waiting, "waiting", {"A", "B"});
	waiting.SetPendingEndTenantIds({"A"});
	QVERIFY(Insert(waiting));
	QCOMPARE(SelectIds(CFilter().Set("PendingEndsOnly", QStringLiteral("1")), 0, -1, false), QStringList({"waiting"}));
}


void CContractSqlTest::testBindings_FoundForManyEntitiesAtOnce()
{
	MemberProviderPtr provider;
	QVERIFY(SeedMembers(provider));
	auto insert = [](int id, const QByteArray& tenantId, int tenantType, const QByteArray& entityType, const QByteArray& entityId){
		return Exec(QStringLiteral(R"(INSERT INTO "TenantEntityBindings" ("Id", "TenantId", "TenantType", "EntityType", "EntityId", "CreatedAt") VALUES ('b%1', '%2', %3, '%4', '%5', '2026-01-01'))")
					.arg(QString::number(id), QString::fromUtf8(tenantId), QString::number(tenantType), QString::fromUtf8(entityType), QString::fromUtf8(entityId)));
	};
	QVERIFY(insert(1, TenantId(1), int(imtbase::TT_ORGANIZATION), "Roles", UserId(1)));
	QVERIFY(insert(2, TenantId(2), int(imtbase::TT_ORGANIZATION), "Roles", UserId(2)));
	QVERIFY(insert(3, UserId(9), int(imtbase::TT_USER), "Roles", UserId(3)));
	QVERIFY(insert(4, TenantId(1), int(imtbase::TT_ORGANIZATION), "UserGroups", UserId(4)));

	icomp::TSimComponentsFactory<imtauth::CTenantEntityBindingComp> bindingFactory;
	icomp::TSimSharedComponentPtr<imtauthdb::CTenantEntityBindingDbDelegateComp> delegate;
	delegate->SetRef("DatabaseEngine", s_fixturePtr->engine);
	delegate->SetFactory("BindingFactory", &bindingFactory);
	delegate->SetIdAttr("TableName", "TenantEntityBindings");
	delegate->SetIdAttr("ObjectIdColumn", "Id");
	delegate->InitComponent();
	icomp::TSimSharedComponentPtr<CTestSqlCollectionComp> collection;
	collection->SetRef("DatabaseEngine", s_fixturePtr->engine);
	collection->SetRef("ObjectDelegate", delegate);
	collection->InitComponent();
	icomp::TSimSharedComponentPtr<imtauth::CTenantEntityBindingManagerComp> manager;
	manager->SetRef("BindingsCollection", collection);
	manager->InitComponent();

	// More entities than one query takes
	QByteArrayList entityIds = {QByteArray(), UserId(1), UserId(1), UserId(2), UserId(3), UserId(4)};
	for (int i = 0; i < 600; ++i){
		entityIds.insert(3, QUuid::createUuid().toByteArray(QUuid::WithoutBraces));
	}

	QSet<QByteArray> boundIds;
	QVERIFY(manager->FindBoundEntityIds(TenantId(1), "Roles", entityIds, boundIds));
	QCOMPARE(boundIds, QSet<QByteArray>({UserId(1)}));

	// Any organization: a binding to a user is none
	QVERIFY(manager->FindBoundEntityIds(QByteArray(), "Roles", entityIds, boundIds));
	QCOMPARE(boundIds, QSet<QByteArray>({UserId(1), UserId(2)}));
	QVERIFY(manager->FindBoundEntityIds(TenantId(3), "Roles", entityIds, boundIds));
	QVERIFY(boundIds.isEmpty());

	// The same as one by one
	for (const QByteArray& entityId : {UserId(1), UserId(2), UserId(3), UserId(4)}){
		QCOMPARE(manager->HasBinding(TenantId(1), "Roles", entityId), entityId == UserId(1));
	}

	QVERIFY(Exec(QStringLiteral(R"(DROP TABLE "TenantEntityBindings")")));
	QVERIFY(!manager->FindBoundEntityIds(TenantId(1), "Roles", entityIds, boundIds));
	QVERIFY(boundIds.isEmpty());
}


void CContractSqlTest::testTagUsages_CountedForAllTagsAtOnce()
{
	MemberProviderPtr provider;
	QVERIFY(SeedMembers(provider));
	QVERIFY(Exec(QStringLiteral(R"(DROP TABLE IF EXISTS "TagAssignments")")));
	QVERIFY(Exec(QStringLiteral(R"(CREATE TABLE "TagAssignments" ("Id" TEXT PRIMARY KEY, "TagId" TEXT NOT NULL, "EntityType" TEXT NOT NULL, "EntityId" TEXT NOT NULL))")));
	const QList<QStringList> assignments = {{"t1", "e1"}, {"t1", "e2"}, {"t1", "e3"}, {"t2", "e3"}, {"t4", "e1"}};
	for (const QStringList& assignment : assignments){
		QVERIFY(Exec(QStringLiteral(R"(INSERT INTO "TagAssignments" VALUES ('%1%2', '%1', 'Orders', '%2'))").arg(assignment[0], assignment[1])));
	}
	for (const QString& entityId : {QStringLiteral("e1"), QStringLiteral("e2")}){
		QVERIFY(Exec(QStringLiteral(R"(INSERT INTO "TenantEntityBindings" ("Id", "TenantId", "EntityType", "EntityId", "CreatedAt") VALUES ('%1', '%2', 'Orders', '%1', '2026-01-01'))")
					.arg(entityId, QString::fromUtf8(TenantId(1)))));
	}

	icomp::TSimSharedComponentPtr<imttagdb::CTagAssignmentDbDelegateComp> counter;
	counter->SetRef("DatabaseEngine", s_fixturePtr->engine);
	counter->SetIdAttr("TableName", "TagAssignments");
	counter->InitComponent();

	QMap<QByteArray, int> counts;
	QVERIFY(counter->CountTagUsages({"t1", "t2", "t3"}, QByteArray(), counts));
	QCOMPARE(counts, (QMap<QByteArray, int>({{"t1", 3}, {"t2", 1}})));
	QVERIFY(counter->CountTagUsages({"t1", "t2", "t3"}, TenantId(1), counts));
	QCOMPARE(counts, (QMap<QByteArray, int>({{"t1", 2}})));
	QVERIFY(counter->CountTagUsages({}, TenantId(1), counts));
	QVERIFY(counts.isEmpty());

	QVERIFY(Exec(QStringLiteral(R"(DROP TABLE "TagAssignments")")));
	QVERIFY(!counter->CountTagUsages({"t1"}, QByteArray(), counts));
}


/**
	A record with one date, as the contracts, the parties and the journal store theirs.
*/
class CDateRecord: virtual public iser::ISerializable
{
public:
	virtual bool Serialize(iser::IArchive& archive) override
	{
		iser::CArchiveTag whenTag("When", "When", iser::CArchiveTag::TT_LEAF);
		bool retVal = archive.BeginTag(whenTag);
		retVal = retVal && iser::CPrimitiveTypesSerializer::SerializeDateTime(archive, when);
		retVal = retVal && archive.EndTag(whenTag);

		return retVal;
	}

	QDateTime when;
};


QDateTime ReadDate(const QByteArray& json, bool& isRead)
{
	CDateRecord record;
	// A value read before must not stay
	record.when = QDateTime(QDate(2000, 1, 1), QTime(1, 1), QTimeZone::UTC);
	iser::CJsonMemReadArchive archive(json, false);
	isRead = record.Serialize(archive);

	return record.when;
}


/**
	An empty date is read without parsing (Acf CPrimitiveTypesSerializer): the result is the date the parsing gave.
	Written dates are read back unchanged, in the ISO form and in the old one.
*/
void CContractSqlTest::testDates_EmptyReadAsBeforeAndValuesUnchanged()
{
	// The parsing of an empty string by the old format, as Acf did it
	const QDateTime parsed = QDateTime::fromString(QString(), QStringLiteral("yyyy-MM-dd hh-mm-ss zzz"));
	bool isRead = false;
	const QDateTime empty = ReadDate(R"({"When":""})", isRead);
	QVERIFY(isRead);
	QCOMPARE(empty.isNull(), parsed.isNull());
	QCOMPARE(empty.isValid(), parsed.isValid());
	QCOMPARE(empty.timeSpec(), parsed.timeSpec());
	QVERIFY(empty == parsed);
	QVERIFY(!empty.isValid());

	// Every empty date of a contract stays empty, the written ones keep their values
	imtauth::CIdentifiableContractInfo contract;
	FillContract(contract, "dates", {"A", "B"});
	const QDateTime submittedAt = contract.GetSubmittedAt();
	QVERIFY(submittedAt.isValid());
	iser::CJsonMemWriteArchive writeArchive(nullptr, false);
	QVERIFY(contract.Serialize(writeArchive));
	imtauth::CIdentifiableContractInfo readContract;
	readContract.SetSignedAt(QDateTime::currentDateTimeUtc());
	iser::CJsonMemReadArchive readArchive(writeArchive.GetData(), false);
	QVERIFY(readContract.Serialize(readArchive));
	QCOMPARE(readContract.GetSubmittedAt(), submittedAt);
	QVERIFY(!readContract.GetSignedAt().isValid());
	QVERIFY(!readContract.GetValidUntil().isValid());
	QVERIFY(readContract.GetParties().count() == 2 && !readContract.GetParties().first().stateChangedAt.isValid());

	// The ISO form and the old form
	const QDateTime iso = ReadDate(R"({"When":"2026-03-04T05:06:07.089Z"})", isRead);
	QVERIFY(isRead);
	QCOMPARE(iso, QDateTime(QDate(2026, 3, 4), QTime(5, 6, 7, 89), QTimeZone::UTC));
	const QDateTime old = ReadDate(R"({"When":"2026-03-04 05-06-07 089"})", isRead);
	QVERIFY(isRead);
	QCOMPARE(old, QDateTime::fromString(QStringLiteral("2026-03-04 05-06-07 089"), QStringLiteral("yyyy-MM-dd hh-mm-ss zzz")));
	QVERIFY(old.isValid());
}


/**
	Before and after on a large base: the old way of reading next to the new one, the time and the queries of each.
	Run with CONTRACT_BENCH=1; the numbers go to the log.
*/
void CContractSqlTest::testBenchmark_LargeData()
{
	if (qEnvironmentVariableIsEmpty("CONTRACT_BENCH")){
		QSKIP("CONTRACT_BENCH is not set");
	}

	QElapsedTimer timer;
	const auto report = [&timer](const char* what, const char* way, int queries){
		qInfo("BENCH %-34s %-6s %7lld ms %7d queries", what, way, timer.elapsed(), queries);
	};

	// --- 10 000 users in a group of an internal contract, half of them answered ---
	constexpr int s_userCount = 10000;
	GroupMembersPtr members;
	QVERIFY(SeedGroupMembers(members));
	QVERIFY(s_enginePtr->BeginTransaction());
	for (int first = 100; first < 100 + s_userCount; first += 500){
		QStringList users;
		QStringList memberships;
		QStringList answers;
		for (int number = first; number < first + 500; ++number){
			const QString userId = QString::fromUtf8(UserId(number));
			users << QStringLiteral(R"(('%1-Active', '%2', 'User %1', 'Active', '{"Groups":["G2"]}'))").arg(number).arg(userId);
			memberships << QStringLiteral(R"(('%1', '%2', TRUE, ''))").arg(userId, QString::fromUtf8(TenantId(1)));
			if (number % 2 == 0){
				answers << QStringLiteral(R"(('k1.%1', 'k1', '%1', 1, '2026-01-05T10:00:00', NULL))").arg(userId);
			}
		}

		QVERIFY(Exec(QStringLiteral(R"(INSERT INTO "Users" ("Id", "DocumentId", "Name", "State", "Document") VALUES )") + users.join(QStringLiteral(", "))));
		QVERIFY(Exec(QStringLiteral(R"(INSERT INTO "TenantMemberships" ("UserId", "TenantId", "IsActive", "OrgPermissions") VALUES )") + memberships.join(QStringLiteral(", "))));
		QVERIFY(Exec(QStringLiteral(R"(INSERT INTO "ContractMemberAcceptances" ("Id", "ContractId", "UserId", "IsAccepted", "AnsweredAt", "Data") VALUES )") + answers.join(QStringLiteral(", "))));
	}
	QVERIFY(s_enginePtr->FinishTransaction());
	QVERIFY(Exec(QStringLiteral(R"(CREATE INDEX IF NOT EXISTS "IdxBenchMemberships" ON "TenantMemberships" ("UserId", "TenantId"))")));
	QVERIFY(Exec(QStringLiteral(R"(CREATE INDEX IF NOT EXISTS "IdxBenchUsers" ON "Users" ("DocumentId"))")));

	// Before: the users of the groups, then for each one its membership, its groups and its answer
	QByteArrayList allUserIds;
	for (int number = 100; number < 100 + s_userCount; ++number){
		allUserIds << UserId(number);
	}

	s_enginePtr->ResetQueryCount();
	timer.start();
	int answered = 0;
	for (const QByteArray& userId : std::as_const(allUserIds)){
		const QString id = QString::fromUtf8(userId);
		SelectStrings(QStringLiteral(R"(SELECT "IsActive" FROM "TenantMemberships" WHERE "UserId" = '%1' AND "TenantId" = '%2')").arg(id, QString::fromUtf8(TenantId(1))), false);
		SelectStrings(QStringLiteral(R"(SELECT "Document" FROM "Users" WHERE "DocumentId" = '%1' AND "State" = 'Active')").arg(id), false);
		answered += SelectStrings(QStringLiteral(R"(SELECT "IsAccepted" FROM "ContractMemberAcceptances" WHERE "Id" = 'k1.%1')").arg(id), false).size();
	}
	report("group members: page of 50", "before", s_enginePtr->GetQueryCount());
	QCOMPARE(answered, s_userCount / 2);

	imtauth::ContractGroupMemberPage page;
	s_enginePtr->ResetQueryCount();
	timer.start();
	QVERIFY(members->ListMembers(GroupMemberRequest("k1"), page));
	report("group members: page of 50", "after", s_enginePtr->GetQueryCount());
	QCOMPARE(page.memberCount, s_userCount + 3);

	QByteArrayList memberIds;
	s_enginePtr->ResetQueryCount();
	timer.start();
	QVERIFY(members->FilterMembers(GroupScope("k1"), allUserIds, memberIds));
	report("group members: 10k subscribers", "after", s_enginePtr->GetQueryCount());
	QCOMPARE(memberIds.size(), s_userCount);

	// --- A journal of 50 000 records ---
	constexpr int s_eventCount = 50000;
	icomp::TSimComponentsFactory<imtauth::CContractEventInfoComp> eventFactory;
	QVERIFY(Exec(QStringLiteral(R"(DROP TABLE IF EXISTS "TenantContractEvents")")));
	EventDelegatePtr eventDelegate;
	JournalPtr journal;
	ConfigureJournal(eventDelegate, journal, eventFactory);
	QVERIFY(s_enginePtr->BeginTransaction());
	for (int index = 0; index < s_eventCount; ++index){
		QVERIFY(InsertEvent(eventDelegate, QByteArray("e") + QByteArray::number(index).rightJustified(6, '0'), "big",
					index % 2 == 0 ? imtauth::IContractEventInfo::ET_TERMS_ACCEPTED : imtauth::IContractEventInfo::ET_TERMS_DECLINED, "A", index));
	}
	QVERIFY(InsertEvent(eventDelegate, "reminder", "big", imtauth::IContractEventInfo::ET_REMINDER_SENT, "A", s_eventCount, true, QByteArray(), "end:1"));
	QVERIFY(s_enginePtr->FinishTransaction());

	icomp::TSimSharedComponentPtr<CTestSqlCollectionComp> eventCollection;
	eventCollection->SetRef("DatabaseEngine", s_fixturePtr->engine);
	eventCollection->SetRef("ObjectDelegate", eventDelegate);
	eventCollection->InitComponent();

	// Before: every record of the contract, sorted in memory, for a page and for the reminder
	s_enginePtr->ResetQueryCount();
	timer.start();
	QList<QDateTime> times;
	QVERIFY(imtauth::CollectionSelection::ReadObjects(*eventCollection, imtauth::CollectionSelection::ColumnEquals("ContractId", "big"),
				[&times](const QByteArray&, const imtbase::IObjectCollection::DataPtr& dataPtr){
		const auto* eventPtr = dynamic_cast<const imtauth::IContractEventInfo*>(dataPtr.GetPtr());
		if (eventPtr != nullptr){
			times.append(eventPtr->GetTime());
		}

		return eventPtr != nullptr;
	}, {QByteArrayLiteral("ContractId")}));
	std::sort(times.begin(), times.end());
	report("journal: page of 50 / reminder", "before", s_enginePtr->GetQueryCount());
	QCOMPARE(times.size(), s_eventCount + 1);

	imtauth::ContractEventListRequest eventRequest;
	eventRequest.contractId = "big";
	eventRequest.tenantId = "A";
	imtauth::ContractEventPage eventPage;
	s_enginePtr->ResetQueryCount();
	timer.start();
	QVERIFY(journal->ListEvents(eventRequest, eventPage));
	report("journal: page of 50", "after", s_enginePtr->GetQueryCount());
	QCOMPARE(eventPage.totalCount, s_eventCount + 1);

	bool isFound = false;
	s_enginePtr->ResetQueryCount();
	timer.start();
	QVERIFY(journal->FindEvent("big", "A", imtauth::IContractEventInfo::ET_REMINDER_SENT, "end:1", isFound));
	report("journal: reminder lookup", "after", s_enginePtr->GetQueryCount());
	QVERIFY(isFound);

	// --- 5 000 contracts of an organization ---
	constexpr int s_contractCount = 5000;
	QByteArrayList contractIds;
	QVERIFY(s_enginePtr->BeginTransaction());
	for (int index = 0; index < s_contractCount; ++index){
		const QByteArray contractId = QByteArray("c") + QByteArray::number(index).rightJustified(5, '0');
		imtauth::CIdentifiableContractInfo contract;
		FillContract(contract, contractId, {"A", "B"});
		const QByteArray query = s_delegatePtr->CreateNewObjectQuery("Contract", contractId, QString(), QString(), &contract, nullptr).query;
		for (const QString& statement : imtdb::SplitSqlStatements(QString::fromUtf8(query))){
			if (!statement.trimmed().isEmpty()){
				QVERIFY(Exec(QString(statement).replace('\b', ';')));
			}
		}

		contractIds << contractId;
	}
	QVERIFY(s_enginePtr->FinishTransaction());

	// Before: a contract at a time
	s_enginePtr->ResetQueryCount();
	timer.start();
	int readCount = 0;
	for (const QByteArray& contractId : std::as_const(contractIds)){
		imtbase::IObjectCollection::DataPtr dataPtr;
		readCount += s_collectionPtr->GetObjectData(contractId, dataPtr) ? 1 : 0;
	}
	report("contracts of a party: 5k", "before", s_enginePtr->GetQueryCount());
	QCOMPARE(readCount, s_contractCount);

	readCount = 0;
	s_enginePtr->ResetQueryCount();
	timer.start();
	QVERIFY(imtauth::CollectionSelection::ReadObjectsByIds(*s_collectionPtr, contractIds, 200,
				[&readCount](const QByteArray&, const imtbase::IObjectCollection::DataPtr&){
		++readCount;

		return true;
	}));
	report("contracts of a party: 5k", "after", s_enginePtr->GetQueryCount());
	QCOMPARE(readCount, s_contractCount);

	// Where the time goes: the same portions read from the table without making objects, then the documents parsed only
	QByteArrayList documents;
	s_enginePtr->ResetQueryCount();
	timer.start();
	for (int index = 0; index < contractIds.count(); index += 200){
		QStringList literals;
		for (const QByteArray& contractId : contractIds.mid(index, 200)){
			literals << QStringLiteral("'%1'").arg(QString::fromUtf8(contractId));
		}
		QSqlQuery selectQuery = s_enginePtr->ExecSqlQuery(
					QStringLiteral(R"(SELECT "Data" FROM "TenantContracts" WHERE "Id" IN (%1))").arg(literals.join(',')).toUtf8());
		while (selectQuery.next()){
			documents << selectQuery.value(0).toString().toUtf8();
		}
	}
	report("contracts of a party: 5k", "sql", s_enginePtr->GetQueryCount());
	QCOMPARE(documents.count(), s_contractCount);

	timer.start();
	readCount = 0;
	for (const QByteArray& document : std::as_const(documents)){
		imtauth::CIdentifiableContractInfo contract;
		iser::CJsonMemReadArchive archive(document, false);
		readCount += contract.Serialize(archive) ? 1 : 0;
	}
	report("contracts of a party: 5k", "parse", 0);
	QCOMPARE(readCount, s_contractCount);
}



namespace
{


// A delegate that makes its table if it is missing and upgrades an existing one
template <class Delegate>
void InitTableDelegate(icomp::TSimSharedComponentPtr<Delegate>& delegate, const QByteArray& tableName, const QByteArray& scriptPath)
{
	delegate->SetRef("DatabaseEngine", s_fixturePtr->engine);
	delegate->SetIdAttr("TableName", tableName);
	delegate->SetIdAttr("ObjectIdColumn", "Id");
	delegate->SetIdAttr("CreateTableScriptPath", scriptPath);
	delegate->SetBoolAttr("AutoCreateTable", true);
	delegate->InitComponent();
}


bool HasTableColumn(const QString& tableName, const QString& columnName)
{
	bool retVal = false;

	return imtdb::HasColumn(*s_enginePtr, tableName, columnName, retVal) && retVal;
}


} // anonymous namespace


void CContractSqlTest::testOldTables_MembersKeepTheRightsOfTheirRoles()
{
	QVERIFY(Exec(QStringLiteral(R"(DROP TABLE IF EXISTS "TenantMemberships")")));
	QVERIFY(Exec(QStringLiteral(R"(CREATE TABLE "TenantMemberships" ("Id" TEXT PRIMARY KEY, "UserId" TEXT NOT NULL, "TenantId" TEXT NOT NULL, )"
				R"("Role" TEXT NOT NULL, "IsActive" BOOLEAN NOT NULL DEFAULT TRUE, "JoinedAt" TIMESTAMP, "UpdatedAt" TIMESTAMP))")));
	QVERIFY(Exec(QStringLiteral(R"(CREATE INDEX "IX_TenantMemberships_Role" ON "TenantMemberships" ("Role"))")));
	QVERIFY(Exec(QStringLiteral(R"(INSERT INTO "TenantMemberships" ("Id", "UserId", "TenantId", "Role") VALUES ('m1', 'u1', 'T', 'Admin'), ('m2', 'u2', 'T', 'Member'))")));

	// The second start finds nothing to do
	for (int start = 0; start < 2; ++start){
		icomp::TSimSharedComponentPtr<imtauthdb::CTenantMembershipDbDelegateComp> delegate;
		InitTableDelegate(delegate, "TenantMemberships", "CreateTenantMembershipsTable.sql");

		QVERIFY(!HasTableColumn(QStringLiteral(R"("TenantMemberships")"), QStringLiteral("Role")));
		QCOMPARE(SelectStrings(QStringLiteral(R"(SELECT "Id" FROM "TenantMemberships" WHERE "OrgPermissions" LIKE '%/Members/Edit/Invite|%')")), QStringList({"m1"}));
		QCOMPARE(SelectStrings(QStringLiteral(R"(SELECT "Id" FROM "TenantMemberships" WHERE "OrgPermissions" = '')")), QStringList({"m2"}));
	}

	// A new member has no role to name
	QVERIFY(Exec(QStringLiteral(R"(INSERT INTO "TenantMemberships" ("Id", "UserId", "TenantId") VALUES ('m3', 'u3', 'T'))")));
	QVERIFY(Exec(QStringLiteral(R"(DROP TABLE "TenantMemberships")")));
}


void CContractSqlTest::testOldTables_InvitationsLoseTheirRole()
{
	QVERIFY(Exec(QStringLiteral(R"(DROP TABLE IF EXISTS "TenantInvitations")")));
	QVERIFY(Exec(QStringLiteral(R"(CREATE TABLE "TenantInvitations" ("Id" TEXT PRIMARY KEY, "UserId" TEXT NOT NULL, "Role" TEXT NOT NULL))")));
	QVERIFY(Exec(QStringLiteral(R"(INSERT INTO "TenantInvitations" VALUES ('i1', 'u1', 'Member'))")));

	icomp::TSimSharedComponentPtr<imtauthdb::CTenantInvitationDbDelegateComp> delegate;
	InitTableDelegate(delegate, "TenantInvitations", "CreateTenantInvitationsTable.sql");

	QVERIFY(Exec(QStringLiteral(R"(INSERT INTO "TenantInvitations" ("Id", "UserId") VALUES ('i2', 'u2'))")));
	QCOMPARE(SelectStrings(QStringLiteral(R"(SELECT "Id" FROM "TenantInvitations")")), QStringList({"i1", "i2"}));
	QVERIFY(Exec(QStringLiteral(R"(DROP TABLE "TenantInvitations")")));
}


void CContractSqlTest::testOldTables_OrganizationsGetTheirColumns()
{
	QVERIFY(Exec(QStringLiteral(R"(DROP TABLE IF EXISTS "Tenants")")));
	QVERIFY(Exec(QStringLiteral(R"(CREATE TABLE "Tenants" ("Id" TEXT PRIMARY KEY, "Name" TEXT NOT NULL, "OwnerId" TEXT NOT NULL DEFAULT ''))")));
	QVERIFY(Exec(QStringLiteral(R"(INSERT INTO "Tenants" VALUES ('T', 'Old', 'u1'))")));

	icomp::TSimSharedComponentPtr<imtauthdb::CTenantDbDelegateComp> delegate;
	InitTableDelegate(delegate, "Tenants", "CreateTenantsTable.sql");

	QCOMPARE(SelectStrings(QStringLiteral(R"(SELECT "Name" FROM "Tenants" WHERE "CreatorId" = '' AND "ParentTenantId" IS NULL AND "CreatorTenantId" IS NULL)")), QStringList({"Old"}));
	QVERIFY(Exec(QStringLiteral(R"(DROP TABLE "Tenants")")));
	QVERIFY(Exec(QStringLiteral(R"(DROP TABLE IF EXISTS "Tenants_ReservedIds")")));
}


void CContractSqlTest::testOldTables_OAuthRecordsGetTheIndexedColumns()
{
	QVERIFY(Exec(QStringLiteral(R"(DROP TABLE IF EXISTS "OAuthGrants")")));
	QVERIFY(Exec(QStringLiteral(R"(CREATE TABLE "OAuthGrants" ("Id" TEXT PRIMARY KEY, "ClientId" TEXT NOT NULL DEFAULT '', "UserId" TEXT NOT NULL DEFAULT '', )"
				R"("ProductId" TEXT NOT NULL DEFAULT '', "ExpiresAt" TEXT NOT NULL DEFAULT '', "Revoked" INTEGER NOT NULL DEFAULT 0, "Data" TEXT))")));
	QVERIFY(Exec(QStringLiteral(R"(INSERT INTO "OAuthGrants" ("Id", "UserId") VALUES ('g1', 'u1'))")));

	icomp::TSimSharedComponentPtr<imtauthdb::COAuthRecordDbDelegateComp> delegate;
	delegate->InsertMultiAttr("IndexedFields", QByteArray("userId"));
	delegate->InsertMultiAttr("IndexedFields", QByteArray("tenantId"));
	InitTableDelegate(delegate, "OAuthGrants", "CreateOAuthGrantsTable.sql");

	QCOMPARE(SelectStrings(QStringLiteral(R"(SELECT "Id" FROM "OAuthGrants" WHERE "TenantId" = '' AND "UserId" = 'u1')")), QStringList({"g1"}));
	QVERIFY(Exec(QStringLiteral(R"(DROP INDEX "IX_OAuthGrants_TenantId")")));
	QVERIFY(Exec(QStringLiteral(R"(DROP TABLE "OAuthGrants")")));
}


void CContractSqlTest::testOldTables_BindingsWithUuids()
{
	QFETCH_GLOBAL(QString, driverId);
	if (driverId != QStringLiteral("QPSQL")){
		QSKIP("Only the tables of PostgreSQL held UUIDs");
	}

	const QString organizationId = QStringLiteral("83ddb3d4-95f1-4972-8a7a-16c84999dba3");
	QVERIFY(Exec(QStringLiteral(R"(DROP TABLE IF EXISTS "TenantEntityBindings")")));
	QVERIFY(Exec(QStringLiteral(R"(CREATE TABLE "BindingOwners" ("Id" UUID PRIMARY KEY))")));
	QVERIFY(Exec(QStringLiteral(R"(INSERT INTO "BindingOwners" VALUES ('%1'))").arg(organizationId)));
	QVERIFY(Exec(QStringLiteral(R"(CREATE TABLE "TenantEntityBindings" ("Id" UUID PRIMARY KEY DEFAULT gen_random_uuid(), "TenantId" UUID NOT NULL, )"
				R"("EntityType" TEXT NOT NULL, "EntityId" UUID NOT NULL, "CreatedAt" TIMESTAMP, "CreatedByUserId" UUID, )"
				R"(CONSTRAINT "FK_TenantEntityBindings_TenantId" FOREIGN KEY ("TenantId") REFERENCES "BindingOwners" ("Id")))")));
	QVERIFY(Exec(QStringLiteral(R"(INSERT INTO "TenantEntityBindings" ("TenantId", "EntityType", "EntityId") VALUES ('%1', 'Orders', '%1'))").arg(organizationId)));

	QVERIFY(imtdb::UpgradeTenantBindingTable(*s_enginePtr, QStringLiteral(R"("TenantEntityBindings")")));
	QVERIFY(imtdb::UpgradeTenantBindingTable(*s_enginePtr, QStringLiteral(R"("TenantEntityBindings")")));

	QVERIFY(Exec(QStringLiteral(R"(INSERT INTO "TenantEntityBindings" ("Id", "TenantId", "EntityType", "EntityId") VALUES ('b2', 'T', 'Orders', 'text'))")));
	QCOMPARE(SelectStrings(QStringLiteral(R"(SELECT "TenantId" FROM "TenantEntityBindings" WHERE "TenantType" = 0 AND "EntityId" = 'text'::text OR "EntityId" = '%1'::text)").arg(organizationId)), QStringList({organizationId, "T"}));
	QVERIFY(Exec(QStringLiteral(R"(DROP TABLE "TenantEntityBindings")")));
	QVERIFY(Exec(QStringLiteral(R"(DROP TABLE "BindingOwners")")));
}


I_ADD_TEST(CContractSqlTest);


