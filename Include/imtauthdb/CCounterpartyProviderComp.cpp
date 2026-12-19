// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauthdb/CCounterpartyProviderComp.h>


// Qt includes
#include <QtCore/QSet>
#include <QtCore/QTimeZone>
#include <QtCore/QUuid>
#include <QtSql/QSqlError>
#include <QtSql/QSqlQuery>
#include <QtSql/QSqlRecord>

// ImtCore includes
#include <imtauth/ContractState.h>
#include <imtauth/ITenantConnectionInfo.h>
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


// reimplemented (imtauth::ICounterpartyProvider)

bool CCounterpartyProviderComp::ListCounterparties(const imtauth::CounterpartyListRequest& request, imtauth::CounterpartyPage& page) const
{
	page = imtauth::CounterpartyPage();

	if (!m_databaseEngineCompPtr.IsValid()){
		return false;
	}

	// The IDs of the organizations are UUIDs in PostgreSQL: another one is no organization there
	if (request.tenantId.isEmpty() || (IsPostgres() && QUuid::fromString(QString::fromUtf8(request.tenantId)).isNull())){
		return true;
	}

	const QString activeStates = authsql::StateList({imtauth::CS_SIGNED, imtauth::CS_ACTIVE});
	const QString pendingStates = authsql::StateList({imtauth::CS_NEGOTIATION, imtauth::CS_SIGNING});
	const QString endedStates = authsql::StateList({imtauth::CS_EXPIRED, imtauth::CS_TERMINATED, imtauth::CS_SUPERSEDED});

	// The stored state is the one of the last change: the dates may have started or ended the contract since
	const QString stateNow = authsql::ContractStateAt(QStringLiteral("contract."), authsql::TimeLiteral(QDateTime::currentDateTimeUtc()));

	QStringList conditions;
	conditions.append(QStringLiteral(R"(own."TenantId" = %1)").arg(imtdb::SqlLiteral(QString::fromUtf8(request.tenantId))));
	conditions.append(QStringLiteral(R"(%1 IN (%2, %3, %4))").arg(stateNow, activeStates, pendingStates, endedStates));
	if (!request.productId.isEmpty()){
		conditions.append(QStringLiteral(R"(contract."ProductId" = %1)").arg(imtdb::SqlLiteral(QString::fromUtf8(request.productId))));
	}

	const QString text = request.text.trimmed();
	if (!text.isEmpty()){
		conditions.append(imtdb::CreateContainsIgnoringCaseCondition(QStringLiteral(R"(tenant."Name")"), text));
	}

	const QString partiesTableName = QString::fromUtf8(*m_partiesTableNameAttrPtr);

	// The groups of internal contracts are not in the table of the organizations: the join leaves them out
	const QString grouped = QStringLiteral(
				R"(FROM "%1" own )"
				R"(JOIN "%2" contract ON contract."Id" = own."ContractId" )"
				R"(JOIN "%1" other ON other."ContractId" = own."ContractId" AND other."TenantId" <> own."TenantId" )"
				R"(JOIN "%3" tenant ON CAST(tenant."Id" AS TEXT) = other."TenantId" )"
				R"(WHERE %4 )"
				R"(GROUP BY tenant."Id", tenant."Name", tenant."IsActive"%5)")
				.arg(
							partiesTableName,
							QString::fromUtf8(*m_contractsTableNameAttrPtr),
							QString::fromUtf8(*m_tenantsTableNameAttrPtr),
							conditions.join(QStringLiteral(" AND ")),
							request.activeOnly
										? QStringLiteral(R"( HAVING SUM(CASE WHEN %1 IN (%2) THEN 1 ELSE 0 END) > 0)").arg(stateNow, activeStates)
										: QString());

	QSqlError sqlError;
	auto readCount = [&]() -> bool{
		QSqlQuery countQuery = m_databaseEngineCompPtr->ExecSqlQuery(
					QStringLiteral(R"(SELECT COUNT(*) FROM (SELECT tenant."Id" %1) counted;)").arg(grouped).toUtf8(),
					&sqlError,
					true);
		if (sqlError.type() != QSqlError::NoError || !countQuery.next()){
			SendErrorMessage(0, sqlError.text(), "Counterparties");

			return false;
		}

		page.totalCount = countQuery.value(0).toInt();

		return true;
	};

	if (request.count == 0){
		return readCount();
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
				R"(SELECT tenant."Id" AS "Id", tenant."Name" AS "Name", tenant."IsActive" AS "IsActive", )"
				R"(SUM(CASE WHEN %1 IN (%2) THEN 1 ELSE 0 END) AS "ActiveCount", )"
				R"(SUM(CASE WHEN %1 IN (%3) THEN 1 ELSE 0 END) AS "PendingCount", )"
				R"(SUM(CASE WHEN %1 IN (%4) THEN 1 ELSE 0 END) AS "EndedCount", )"
				R"(MIN(contract."SubmittedAt") AS "Since", MAX(contract."UpdatedAt") AS "LastChangedAt", )"
				R"(COUNT(*) OVER () AS "TotalCount" )"
				R"(%5 ORDER BY %6, tenant."Id"%7;)")
				.arg(stateNow, activeStates, pendingStates, endedStates, grouped, authsql::NameSortKey(QStringLiteral(R"(tenant."Name")"), IsPostgres()), portion);

	QSqlQuery selectQuery = m_databaseEngineCompPtr->ExecSqlQuery(selectQueryText.toUtf8(), &sqlError, true);
	if (sqlError.type() != QSqlError::NoError){
		SendErrorMessage(0, sqlError.text(), "Counterparties");

		return false;
	}

	// The page counts the counterparties in the same pass; one past the end has no row to count them
	while (selectQuery.next()){
		const QSqlRecord record = selectQuery.record();
		page.totalCount = record.value(QStringLiteral("TotalCount")).toInt();

		imtauth::Counterparty counterparty;
		counterparty.tenantId = imtdb::VariantToByteArray(record.value(QStringLiteral("Id")));
		counterparty.name = record.value(QStringLiteral("Name")).toString();
		counterparty.isActive = record.value(QStringLiteral("IsActive")).toBool();
		counterparty.activeContractCount = record.value(QStringLiteral("ActiveCount")).toInt();
		counterparty.pendingContractCount = record.value(QStringLiteral("PendingCount")).toInt();
		counterparty.endedContractCount = record.value(QStringLiteral("EndedCount")).toInt();
		counterparty.since = ReadTime(record.value(QStringLiteral("Since")));
		counterparty.lastChangedAt = ReadTime(record.value(QStringLiteral("LastChangedAt")));
		page.counterparties.append(counterparty);
	}

	if (page.counterparties.isEmpty() && offset > 0 && !readCount()){
		return false;
	}

	return MarkAddressBook(request.tenantId, page.counterparties);
}


// private methods

bool CCounterpartyProviderComp::MarkAddressBook(const QByteArray& tenantId, QList<imtauth::Counterparty>& counterparties) const
{
	if (counterparties.isEmpty()){
		return true;
	}

	QByteArrayList partnerIds;
	for (const imtauth::Counterparty& counterparty : std::as_const(counterparties)){
		partnerIds.append(counterparty.tenantId);
	}

	const QString tenantLiteral = imtdb::SqlLiteral(QString::fromUtf8(tenantId));
	const QString partnerList = imtdb::SqlValueList(partnerIds);

	// Only the connections with the organizations of the page, by both indexed sides
	const QString queryText = QStringLiteral(
				R"(SELECT CASE WHEN "TenantAId" = %1 THEN "TenantBId" ELSE "TenantAId" END AS "PartnerId" FROM "%2" )"
				R"(WHERE (("TenantAId" = %1 AND "TenantBId" IN (%3)) OR ("TenantBId" = %1 AND "TenantAId" IN (%3))) AND "Status" = %4;)")
				.arg(tenantLiteral, QString::fromUtf8(*m_connectionsTableNameAttrPtr), partnerList)
				.arg(int(imtauth::ITenantConnectionInfo::CS_ACTIVE));

	QSqlError sqlError;
	QSqlQuery sqlQuery = m_databaseEngineCompPtr->ExecSqlQuery(queryText.toUtf8(), &sqlError, true);
	if (sqlError.type() != QSqlError::NoError){
		SendErrorMessage(0, sqlError.text(), "Counterparties");

		return false;
	}

	QSet<QByteArray> connectedIds;
	while (sqlQuery.next()){
		connectedIds.insert(imtdb::VariantToByteArray(sqlQuery.value(0)));
	}

	for (imtauth::Counterparty& counterparty : counterparties){
		counterparty.isInAddressBook = connectedIds.contains(counterparty.tenantId);
	}

	return true;
}


bool CCounterpartyProviderComp::IsPostgres() const
{
	return m_databaseEngineCompPtr->GetDatabaseDriverId() == QByteArrayLiteral("QPSQL");
}


} // namespace imtauthdb


