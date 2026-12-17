// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauthdb/CUserContractProviderComp.h>


// Qt includes
#include <QtCore/QTimeZone>
#include <QtCore/QUuid>
#include <QtSql/QSqlError>
#include <QtSql/QSqlQuery>
#include <QtSql/QSqlRecord>

// ImtCore includes
#include <imtauth/ContractState.h>
#include <imtauthdb/AuthSql.h>
#include <imtdb/imtdb.h>


namespace imtauthdb
{


namespace
{


QDateTime ReadTime(const QVariant& value)
{
	if (value.isNull()){
		return QDateTime();
	}

	// PostgreSQL gives a time without a zone, SQLite the text it was written as: both are UTC
	QDateTime retVal = (value.metaType().id() == QMetaType::QDateTime)
				? value.toDateTime()
				: QDateTime::fromString(value.toString(), Qt::ISODateWithMs);
	if (!retVal.isValid()){
		retVal = QDateTime::fromString(value.toString(), Qt::ISODate);
	}

	if (retVal.isValid() && retVal.timeSpec() == Qt::LocalTime){
		retVal.setTimeZone(QTimeZone::UTC);
	}

	return retVal;
}


} // namespace


// reimplemented (imtauth::IUserContractProvider)

bool CUserContractProviderComp::ListUserContracts(const imtauth::UserContractListRequest& request, imtauth::UserContractPage& page) const
{
	page = imtauth::UserContractPage();

	if (!m_databaseEngineCompPtr.IsValid()){
		return false;
	}

	// The IDs of the users are UUIDs in PostgreSQL: another one is no user there
	if (request.userId.isEmpty() || (IsPostgres() && QUuid::fromString(QString::fromUtf8(request.userId)).isNull())){
		return true;
	}

	const QString user = imtdb::SqlLiteral(QString::fromUtf8(request.userId));

	// The contracts of the user, from its own rows: the entries of the lists and the parties that are its groups
	QStringList ownParts;
	ownParts.append(QStringLiteral(
				R"(SELECT "ContractId" AS "Id", 1 AS "IsInAudience", 0 AS "IsInGroup", "AcceptanceRequired" AS "EntryAcceptance" )"
				R"(FROM "%1" WHERE "UserId" = %2 AND "RemovedAt" IS NULL)")
				.arg(QString::fromUtf8(*m_audienceTableNameAttrPtr), user));

	QByteArrayList groupIds;
	for (const QByteArray& groupId : request.groupIds){
		if (!groupId.isEmpty() && !groupIds.contains(groupId)){
			groupIds.append(groupId);
		}
	}

	if (!groupIds.isEmpty()){
		ownParts.append(QStringLiteral(R"(SELECT "ContractId", 0, 1, NULL FROM "%1" WHERE "TenantId" IN (%2))")
					.arg(QString::fromUtf8(*m_partiesTableNameAttrPtr), imtdb::SqlValueList(groupIds)));
	}

	// The stored state is the one of the last change: the dates may have ended the contract since
	const QString stateNow = authsql::ContractStateAt(QStringLiteral("contract."), authsql::TimeLiteral(QDateTime::currentDateTimeUtc()));
	const QString inForceStates = authsql::StateList({imtauth::CS_SIGNED, imtauth::CS_ACTIVE});
	const QString endedStates = authsql::StateList({imtauth::CS_EXPIRED, imtauth::CS_TERMINATED, imtauth::CS_SUPERSEDED});

	QStringList conditions;
	conditions.append(QStringLiteral(R"(%1 IN (%2, %3))").arg(stateNow, inForceStates, endedStates));
	if (!request.productId.isEmpty()){
		conditions.append(QStringLiteral(R"(contract."ProductId" = %1)").arg(imtdb::SqlLiteral(QString::fromUtf8(request.productId))));
	}

	if (!request.contractId.isEmpty()){
		conditions.append(QStringLiteral(R"(contract."Id" = %1)").arg(imtdb::SqlLiteral(QString::fromUtf8(request.contractId))));
	}

	// A group binds the user only in an organization it belongs to now: as a member or as its owner
	conditions.append(QStringLiteral(
				R"((own."IsInAudience" = 1 OR tenant."OwnerId" = %1 )"
				R"(OR EXISTS (SELECT 1 FROM "%2" membership WHERE membership."UserId" = %1 AND membership."TenantId" = tenant."Id" AND membership."IsActive" = TRUE)))")
				.arg(user, QString::fromUtf8(*m_membershipsTableNameAttrPtr)));

	const QString source = QStringLiteral(
				R"(FROM (SELECT "Id", MAX("IsInAudience") AS "IsInAudience", MAX("IsInGroup") AS "IsInGroup", MAX("EntryAcceptance") AS "EntryAcceptance" )"
				R"(FROM (%1) parts GROUP BY "Id") own )"
				R"(JOIN "%2" contract ON contract."Id" = own."Id" )"
				R"(LEFT JOIN "%3" tenant ON tenant."Id" = %4 )"
				R"(LEFT JOIN "%5" answer ON answer."ContractId" = contract."Id" AND answer."UserId" = %6 )"
				R"(WHERE %7)")
				.arg(
							ownParts.join(QStringLiteral(" UNION ALL ")),
							QString::fromUtf8(*m_contractsTableNameAttrPtr),
							QString::fromUtf8(*m_tenantsTableNameAttrPtr),
							AsTenantId(QStringLiteral(R"(contract."InitiatorTenantId")")),
							QString::fromUtf8(*m_acceptancesTableNameAttrPtr),
							user,
							conditions.join(QStringLiteral(" AND ")));

	// A contract asks the answer of its groups by itself; an entry of its list may set its own need
	const QString contractAcceptance = QStringLiteral(R"(COALESCE(contract."PersonalAcceptanceRequired", 0))");
	const QString isAsked = QStringLiteral(R"(((own."IsInGroup" = 1 AND %1 <> 0) OR (own."IsInAudience" = 1 AND COALESCE(own."EntryAcceptance", %1) <> 0)))")
				.arg(contractAcceptance);
	const QString unanswered = QStringLiteral(R"((answer."ContractId" IS NULL AND %1 IN (%2) AND %3))").arg(stateNow, inForceStates, isAsked);

	QStringList filters;
	const QString text = request.text.trimmed();
	if (!text.isEmpty()){
		filters.append(QStringLiteral("(%1 OR %2 OR %3)").arg(
					imtdb::CreateContainsIgnoringCaseCondition(QStringLiteral(R"(contract."Number")"), text),
					imtdb::CreateContainsIgnoringCaseCondition(QStringLiteral(R"(contract."Name")"), text),
					imtdb::CreateContainsIgnoringCaseCondition(QStringLiteral(R"(tenant."Name")"), text)));
	}

	switch (request.answer){
	case imtauth::ContractAudienceEntry::A_PENDING:
		filters.append(unanswered);
		break;
	case imtauth::ContractAudienceEntry::A_ACCEPTED:
		filters.append(QStringLiteral(R"(answer."IsAccepted" <> 0)"));
		break;
	case imtauth::ContractAudienceEntry::A_DECLINED:
		filters.append(QStringLiteral(R"(answer."IsAccepted" = 0)"));
		break;
	default:
		break;
	}

	const QString filter = filters.isEmpty() ? QStringLiteral("1 = 1") : filters.join(QStringLiteral(" AND "));

	// The count of the request and the one of the contracts to answer, in one pass
	QSqlError sqlError;
	QSqlQuery countQuery = m_databaseEngineCompPtr->ExecSqlQuery(
				QStringLiteral(R"(SELECT SUM(CASE WHEN %1 THEN 1 ELSE 0 END), SUM(CASE WHEN %2 THEN 1 ELSE 0 END) %3;)")
							.arg(filter, unanswered, source)
							.toUtf8(),
				&sqlError,
				true);
	if (sqlError.type() != QSqlError::NoError || !countQuery.next()){
		SendErrorMessage(0, sqlError.text(), "User contracts");

		return false;
	}

	page.totalCount = countQuery.value(0).toInt();
	page.unansweredCount = countQuery.value(1).toInt();
	if (request.count == 0 || page.totalCount == 0){
		return true;
	}

	const int offset = qMax(0, request.offset);
	QString portion;
	if (request.count > 0){
		portion = QStringLiteral(" LIMIT %1 OFFSET %2").arg(request.count).arg(offset);
	}
	else if (offset > 0){
		// SQLite takes no OFFSET without a LIMIT
		portion = IsPostgres() ? QStringLiteral(" OFFSET %1").arg(offset) : QStringLiteral(" LIMIT -1 OFFSET %1").arg(offset);
	}

	const QString selectQueryText = QStringLiteral(
				R"(SELECT contract."Id" AS "Id", contract."InitiatorTenantId" AS "InitiatorTenantId", tenant."Name" AS "TenantName", )"
				R"(own."IsInAudience" AS "IsInAudience", answer."ContractId" AS "AnsweredId", answer."IsAccepted" AS "IsAccepted", )"
				R"(answer."AnsweredAt" AS "AnsweredAt" )"
				R"(%1 AND %2 )"
				R"(ORDER BY CASE WHEN %3 THEN 0 ELSE 1 END, contract."UpdatedAt" DESC, contract."Id"%4;)")
				.arg(source, filter, unanswered, portion);

	QSqlQuery selectQuery = m_databaseEngineCompPtr->ExecSqlQuery(selectQueryText.toUtf8(), &sqlError, true);
	if (sqlError.type() != QSqlError::NoError){
		SendErrorMessage(0, sqlError.text(), "User contracts");

		return false;
	}

	while (selectQuery.next()){
		const QSqlRecord record = selectQuery.record();

		imtauth::UserContract contract;
		contract.contractId = imtdb::VariantToByteArray(record.value(QStringLiteral("Id")));
		contract.initiatorTenantId = imtdb::VariantToByteArray(record.value(QStringLiteral("InitiatorTenantId")));
		contract.initiatorName = record.value(QStringLiteral("TenantName")).toString();
		contract.isInAudience = record.value(QStringLiteral("IsInAudience")).toInt() != 0;
		if (!record.value(QStringLiteral("AnsweredId")).isNull()){
			contract.answer = record.value(QStringLiteral("IsAccepted")).toInt() != 0
						? imtauth::ContractAudienceEntry::A_ACCEPTED
						: imtauth::ContractAudienceEntry::A_DECLINED;
			contract.answeredAt = ReadTime(record.value(QStringLiteral("AnsweredAt")));
		}

		page.contracts.append(contract);
	}

	return true;
}


// private methods

QString CUserContractProviderComp::AsTenantId(const QString& textColumn) const
{
	if (!IsPostgres()){
		return textColumn;
	}

	return QStringLiteral(R"((CASE WHEN %1 ~* '^[0-9a-f]{8}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{12}$' THEN CAST(%1 AS uuid) END))").arg(textColumn);
}


bool CUserContractProviderComp::IsPostgres() const
{
	return m_databaseEngineCompPtr->GetDatabaseDriverId() == QByteArrayLiteral("QPSQL");
}


} // namespace imtauthdb


