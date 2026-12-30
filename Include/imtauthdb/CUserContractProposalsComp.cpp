// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauthdb/CUserContractProposalsComp.h>


// Qt includes
#include <QtCore/QUuid>
#include <QtSql/QSqlError>
#include <QtSql/QSqlQuery>
#include <QtSql/QSqlRecord>

// ImtCore includes
#include <imtdb/imtdb.h>


namespace imtauthdb
{


namespace
{


imtauth::UserContractProposal ReadProposal(const QSqlRecord& record)
{
	imtauth::UserContractProposal retVal;
	retVal.proposalId = imtdb::VariantToByteArray(record.value(QStringLiteral("Id")));
	retVal.productId = imtdb::VariantToByteArray(record.value(QStringLiteral("ProductId")));
	retVal.tenantId = imtdb::VariantToByteArray(record.value(QStringLiteral("TenantId")));
	retVal.tenantName = record.value(QStringLiteral("TenantName")).toString();
	retVal.userId = imtdb::VariantToByteArray(record.value(QStringLiteral("UserId")));
	retVal.userName = record.value(QStringLiteral("UserName")).toString();
	retVal.name = record.value(QStringLiteral("Name")).toString();
	if (record.contains(QStringLiteral("Terms"))){
		retVal.terms = record.value(QStringLiteral("Terms")).toString();
	}

	retVal.message = record.value(QStringLiteral("Message")).toString();
	retVal.status = imtauth::UserContractProposal::Status(record.value(QStringLiteral("Status")).toInt());
	retVal.contractId = imtdb::VariantToByteArray(record.value(QStringLiteral("ContractId")));
	retVal.reason = record.value(QStringLiteral("Reason")).toString();
	retVal.createdAt = imtdb::ReadUtcTime(record.value(QStringLiteral("CreatedAt")));
	retVal.respondedAt = imtdb::ReadUtcTime(record.value(QStringLiteral("RespondedAt")));
	retVal.respondedByUserId = imtdb::VariantToByteArray(record.value(QStringLiteral("RespondedByUserId")));

	return retVal;
}


} // anonymous namespace


QStringList CUserContractProposalsComp::GetTableStatements(const QString& proposalsTableName, const QByteArray& driverId)
{
	const QString timeType = driverId == QByteArrayLiteral("QSQLITE") ? QStringLiteral("TEXT") : QStringLiteral("TIMESTAMP");

	return {
		QStringLiteral(
					R"(CREATE TABLE IF NOT EXISTS "%1" ()"
					R"("Id" TEXT PRIMARY KEY, "ProductId" TEXT NOT NULL DEFAULT '', "TenantId" TEXT NOT NULL, "UserId" TEXT NOT NULL, )"
					R"("Name" TEXT NOT NULL, "Terms" TEXT, "Message" TEXT, "Status" INTEGER NOT NULL DEFAULT 0, "ContractId" TEXT, )"
					R"("Reason" TEXT, "CreatedAt" %2, "RespondedAt" %2, "RespondedByUserId" TEXT))").arg(proposalsTableName, timeType),
		// The proposals of an organization and of a user, by the status and the time
		QStringLiteral(R"(CREATE INDEX IF NOT EXISTS "Idx%1TenantStatus" ON "%1" ("TenantId", "Status", "CreatedAt"))").arg(proposalsTableName),
		QStringLiteral(R"(CREATE INDEX IF NOT EXISTS "Idx%1UserStatus" ON "%1" ("UserId", "Status", "CreatedAt"))").arg(proposalsTableName)};
}


// reimplemented (imtauth::IUserContractProposals)

bool CUserContractProposalsComp::AddProposal(imtauth::UserContractProposal& proposal)
{
	if (proposal.tenantId.isEmpty() || proposal.userId.isEmpty() || proposal.name.trimmed().isEmpty() || !EnsureTable()){
		return false;
	}

	proposal.proposalId = QUuid::createUuid().toByteArray(QUuid::WithoutBraces);
	proposal.status = imtauth::UserContractProposal::S_PENDING;
	proposal.createdAt = QDateTime::currentDateTimeUtc();
	proposal.contractId.clear();
	proposal.reason.clear();
	proposal.respondedAt = QDateTime();
	proposal.respondedByUserId.clear();

	// The values are joined, not put by arg(): a second arg() would read a "%1" of a text as a place for a value
	const QStringList values = {
		imtdb::SqlLiteral(proposal.proposalId),
		imtdb::SqlLiteral(proposal.productId),
		imtdb::SqlLiteral(proposal.tenantId),
		imtdb::SqlLiteral(proposal.userId),
		imtdb::SqlLiteral(proposal.name.trimmed()),
		imtdb::SqlLiteral(proposal.terms),
		imtdb::SqlLiteral(proposal.message),
		QStringLiteral("0"),
		imtdb::SqlTimeLiteral(proposal.createdAt)};

	return Exec(QStringLiteral(
				R"(INSERT INTO %1 ("Id", "ProductId", "TenantId", "UserId", "Name", "Terms", "Message", "Status", "CreatedAt") VALUES ()")
				.arg(imtdb::QuoteIdentifier(*m_proposalsTableNameAttrPtr)) + values.join(QStringLiteral(", ")) + QStringLiteral(")"));
}


bool CUserContractProposalsComp::GetProposal(const QByteArray& proposalId, imtauth::UserContractProposal& proposal, bool& isFound) const
{
	proposal = imtauth::UserContractProposal();
	isFound = false;
	if (!EnsureTable()){
		return false;
	}

	if (proposalId.isEmpty()){
		return true;
	}

	QSqlError sqlError;
	QSqlQuery query = m_databaseEngineCompPtr->ExecSqlQuery(
				(CreateSelect(true) + QStringLiteral(R"( WHERE p."Id" = %1)").arg(imtdb::SqlLiteral(proposalId))).toUtf8(),
				&sqlError,
				true);
	if (sqlError.type() != QSqlError::NoError){
		SendErrorMessage(0, sqlError.text(), "Contract proposals");

		return false;
	}

	if (query.next()){
		proposal = ReadProposal(query.record());
		isFound = true;
	}

	return true;
}


bool CUserContractProposalsComp::CloseProposal(
			const QByteArray& proposalId,
			imtauth::UserContractProposal::Status status,
			const QByteArray& contractId,
			const QString& reason,
			const QByteArray& respondedByUserId,
			bool& isClosed)
{
	isClosed = false;
	if (proposalId.isEmpty() || status == imtauth::UserContractProposal::S_PENDING || !EnsureTable()){
		return false;
	}

	// The pending one only: of two answers given at once one closes it
	const QStringList assignments = {
		QStringLiteral(R"("Status" = %1)").arg(int(status)),
		QStringLiteral(R"("ContractId" = )") + (contractId.isEmpty() ? QStringLiteral("NULL") : imtdb::SqlLiteral(contractId)),
		QStringLiteral(R"("Reason" = )") + (reason.isEmpty() ? QStringLiteral("NULL") : imtdb::SqlLiteral(reason)),
		QStringLiteral(R"("RespondedAt" = )") + imtdb::SqlTimeLiteral(QDateTime::currentDateTimeUtc()),
		QStringLiteral(R"("RespondedByUserId" = )") + imtdb::SqlLiteral(respondedByUserId)};

	int closedCount = 0;
	if (!Exec(
				QStringLiteral("UPDATE %1 SET ").arg(imtdb::QuoteIdentifier(*m_proposalsTableNameAttrPtr))
							+ assignments.join(QStringLiteral(", "))
							+ QStringLiteral(R"( WHERE "Id" = )") + imtdb::SqlLiteral(proposalId) + QStringLiteral(R"( AND "Status" = 0)"),
				&closedCount)){
		return false;
	}

	isClosed = closedCount > 0;

	return true;
}


bool CUserContractProposalsComp::CountPendingProposals(const QByteArray& userId, int& count) const
{
	count = 0;
	if (userId.isEmpty() || !EnsureTable()){
		return false;
	}

	QSqlError sqlError;
	QSqlQuery query = m_databaseEngineCompPtr->ExecSqlQuery(
				QStringLiteral(R"(SELECT COUNT(*) FROM %1 WHERE "UserId" = %2 AND "Status" = 0)")
							.arg(imtdb::QuoteIdentifier(*m_proposalsTableNameAttrPtr), imtdb::SqlLiteral(userId)).toUtf8(),
				&sqlError,
				true);
	if (sqlError.type() != QSqlError::NoError || !query.next()){
		SendErrorMessage(0, sqlError.text(), "Contract proposals");

		return false;
	}

	count = query.value(0).toInt();

	return true;
}


bool CUserContractProposalsComp::ListProposals(const imtauth::UserContractProposalListRequest& request, imtauth::UserContractProposalPage& page) const
{
	page = imtauth::UserContractProposalPage();
	if ((request.tenantId.isEmpty() == request.userId.isEmpty()) || !EnsureTable()){
		return false;
	}

	const bool isOfTenant = !request.tenantId.isEmpty();
	QStringList conditions = {isOfTenant
				? QStringLiteral(R"(p."TenantId" = %1)").arg(imtdb::SqlLiteral(request.tenantId))
				: QStringLiteral(R"(p."UserId" = %1)").arg(imtdb::SqlLiteral(request.userId))};
	if (!request.productId.isEmpty()){
		conditions.append(QStringLiteral(R"(p."ProductId" = %1)").arg(imtdb::SqlLiteral(request.productId)));
	}

	if (request.isPendingOnly){
		conditions.append(QStringLiteral(R"(p."Status" = 0)"));
	}

	const QString base = CreateSelect(false) + QStringLiteral(" WHERE ") + conditions.join(QStringLiteral(" AND "));

	// The name of the proposal or of the other side
	const QString text = request.text.trimmed();
	const QString search = text.isEmpty()
				? QString()
				: QStringLiteral(" WHERE (") + imtdb::CreateContainsIgnoringCaseCondition(QStringLiteral(R"(q."Name")"), text)
							+ QStringLiteral(" OR ")
							+ imtdb::CreateContainsIgnoringCaseCondition(isOfTenant ? QStringLiteral(R"(q."UserName")") : QStringLiteral(R"(q."TenantName")"), text)
							+ QStringLiteral(")");

	QSqlError sqlError;
	QSqlQuery countQuery = m_databaseEngineCompPtr->ExecSqlQuery(
				(QStringLiteral("SELECT COUNT(*) FROM (") + base + QStringLiteral(") q") + search).toUtf8(),
				&sqlError,
				true);
	if (sqlError.type() != QSqlError::NoError || !countQuery.next()){
		SendErrorMessage(0, sqlError.text(), "Contract proposals");

		return false;
	}

	page.totalCount = countQuery.value(0).toInt();
	if (request.count == 0 || page.totalCount == 0){
		return true;
	}

	// The pending ones first, then the newer ones
	QSqlQuery query = m_databaseEngineCompPtr->ExecSqlQuery(
				(QStringLiteral("SELECT * FROM (") + base + QStringLiteral(") q") + search
							+ QStringLiteral(R"( ORDER BY CASE WHEN q."Status" = 0 THEN 0 ELSE 1 END, q."CreatedAt" DESC, q."Id")")
							+ imtdb::LimitOffsetClause(request.offset, request.count, IsPostgres())).toUtf8(),
				&sqlError,
				true);
	if (sqlError.type() != QSqlError::NoError){
		SendErrorMessage(0, sqlError.text(), "Contract proposals");

		return false;
	}

	while (query.next()){
		page.proposals.append(ReadProposal(query.record()));
	}

	return true;
}


// private methods

bool CUserContractProposalsComp::EnsureTable() const
{
	if (!m_databaseEngineCompPtr.IsValid()){
		return false;
	}

	QMutexLocker locker(&m_tableMutex);
	if (m_isTableReady){
		return true;
	}

	for (const QString& statement : GetTableStatements(QString::fromUtf8(*m_proposalsTableNameAttrPtr), m_databaseEngineCompPtr->GetDatabaseDriverId())){
		if (!Exec(statement)){
			return false;
		}
	}

	m_isTableReady = true;

	return true;
}


bool CUserContractProposalsComp::Exec(const QString& statement, int* affectedRowsPtr) const
{
	QSqlError sqlError;
	QSqlQuery query = m_databaseEngineCompPtr->ExecSqlQuery(statement.toUtf8(), &sqlError);
	if (sqlError.type() != QSqlError::NoError){
		SendErrorMessage(0, sqlError.text(), "Contract proposals");

		return false;
	}

	if (affectedRowsPtr != nullptr){
		*affectedRowsPtr = qMax(0, query.numRowsAffected());
	}

	return true;
}


QString CUserContractProposalsComp::CreateSelect(bool withTerms) const
{
	const bool isPostgres = IsPostgres();

	return QStringLiteral(
				R"(SELECT p."Id" AS "Id", p."ProductId" AS "ProductId", p."TenantId" AS "TenantId", p."UserId" AS "UserId", )"
				R"(p."Name" AS "Name", %1p."Message" AS "Message", p."Status" AS "Status", p."ContractId" AS "ContractId", )"
				R"(p."Reason" AS "Reason", p."CreatedAt" AS "CreatedAt", p."RespondedAt" AS "RespondedAt", )"
				R"(p."RespondedByUserId" AS "RespondedByUserId", )"
				R"(COALESCE(NULLIF(u."Name", ''), p."UserId") AS "UserName", COALESCE(NULLIF(t."Name", ''), p."TenantId") AS "TenantName" )"
				R"(FROM %2 p )"
				R"(LEFT JOIN %3 u ON u."DocumentId" = %4 AND u."State" = 'Active' )"
				R"(LEFT JOIN %5 t ON t."Id" = %6)")
				.arg(
							withTerms ? QStringLiteral(R"(p."Terms" AS "Terms", )") : QString(),
							imtdb::QuoteIdentifier(*m_proposalsTableNameAttrPtr),
							imtdb::QuoteIdentifier(*m_usersTableNameAttrPtr),
							imtdb::TextAsUuid(QStringLiteral(R"(p."UserId")"), isPostgres),
							imtdb::QuoteIdentifier(*m_tenantsTableNameAttrPtr),
							imtdb::TextAsUuid(QStringLiteral(R"(p."TenantId")"), isPostgres));
}


bool CUserContractProposalsComp::IsPostgres() const
{
	return m_databaseEngineCompPtr->GetDatabaseDriverId() == QByteArrayLiteral("QPSQL");
}


} // namespace imtauthdb


