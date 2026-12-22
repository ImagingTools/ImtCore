// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauthdb/CAddressBookProviderComp.h>


// Qt includes
#include <QtCore/QDateTime>
#include <QtCore/QTimeZone>
#include <QtCore/QUuid>
#include <QtSql/QSqlError>
#include <QtSql/QSqlQuery>
#include <QtSql/QSqlRecord>

// ImtCore includes
#include <imtauth/ITenantConnectionInfo.h>
#include <imtauth/ITenantConnectionRequestInfo.h>
#include <imtdb/imtdb.h>


namespace imtauthdb
{


namespace
{


// A time of the database as ISO 8601 in UTC: PostgreSQL gives it without a zone, SQLite as the text it was written as
QString SinceText(const QVariant& value)
{
	if (value.isNull()){
		return QString();
	}

	QDateTime dateTime = (value.metaType().id() == QMetaType::QDateTime)
				? value.toDateTime()
				: QDateTime::fromString(value.toString(), Qt::ISODateWithMs);
	if (!dateTime.isValid()){
		dateTime = QDateTime::fromString(value.toString(), Qt::ISODate);
	}

	if (!dateTime.isValid()){
		return value.toString();
	}

	if (dateTime.timeSpec() == Qt::LocalTime){
		dateTime.setTimeZone(QTimeZone::UTC);
	}

	return dateTime.toUTC().toString(Qt::ISODateWithMs);
}


} // anonymous namespace


// reimplemented (imtauth::IAddressBookProvider)

bool CAddressBookProviderComp::ListAddressBook(const imtauth::AddressBookListRequest& request, imtauth::AddressBookPage& page) const
{
	page = imtauth::AddressBookPage();

	if (!m_databaseEngineCompPtr.IsValid()){
		return false;
	}

	// The IDs of the organizations are UUIDs in PostgreSQL: another one is no organization there
	if (request.tenantId.isEmpty() || (IsPostgres() && QUuid::fromString(QString::fromUtf8(request.tenantId)).isNull())){
		return true;
	}

	const QString tenant = imtdb::SqlLiteral(QString::fromUtf8(request.tenantId));
	const QString requests = TableName(*m_requestsTableNameAttrPtr);
	const QString pending = QString::number(int(imtauth::ITenantConnectionRequestInfo::CRS_PENDING));

	QSqlError sqlError;
	QSqlQuery incomingQuery = m_databaseEngineCompPtr->ExecSqlQuery(
				QStringLiteral(R"(SELECT COUNT(*) FROM %1 WHERE "TargetTenantId" = %2 AND "Status" = %3;)").arg(requests, tenant, pending).toUtf8(),
				&sqlError,
				true);
	if (sqlError.type() != QSqlError::NoError || !incomingQuery.next()){
		SendErrorMessage(0, sqlError.text(), "Address book");

		return false;
	}

	page.incomingRequestCount = incomingQuery.value(0).toInt();

	const QString rowsQuery = CreateRowsQuery(request.tenantId);

	QStringList conditions;
	const QString text = request.text.trimmed();
	if (!text.isEmpty()){
		conditions.append(imtdb::CreateContainsIgnoringCaseCondition(QStringLiteral(R"("PartnerName")"), text));
	}

	if (!request.partnerIds.isEmpty()){
		QStringList partnerIds;
		for (const QByteArray& partnerId : request.partnerIds){
			partnerIds.append(imtdb::SqlLiteral(QString::fromUtf8(partnerId)));
		}

		conditions.append(QStringLiteral(R"("PartnerId" IN (%1))").arg(partnerIds.join(QStringLiteral(", "))));
	}

	const QString condition = conditions.isEmpty() ? QStringLiteral("1 = 1") : conditions.join(QStringLiteral(" AND "));

	QSqlQuery countQuery = m_databaseEngineCompPtr->ExecSqlQuery(
				QStringLiteral(R"(WITH "AddressBookRows" AS (%1) SELECT COUNT(*) FROM "AddressBookRows" WHERE %2;)").arg(rowsQuery, condition).toUtf8(),
				&sqlError,
				true);
	if (sqlError.type() != QSqlError::NoError || !countQuery.next()){
		SendErrorMessage(0, sqlError.text(), "Address book");

		return false;
	}

	page.totalCount = countQuery.value(0).toInt();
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

	QSqlQuery selectQuery = m_databaseEngineCompPtr->ExecSqlQuery(
				QStringLiteral(R"(WITH "AddressBookRows" AS (%1) SELECT * FROM "AddressBookRows" WHERE %2 ORDER BY "Kind", "PartnerName", "PartnerId", "RowId"%3;)")
							.arg(rowsQuery, condition, portion).toUtf8(),
				&sqlError,
				true);
	if (sqlError.type() != QSqlError::NoError){
		SendErrorMessage(0, sqlError.text(), "Address book");

		return false;
	}

	while (selectQuery.next()){
		const QSqlRecord record = selectQuery.record();

		imtauth::AddressBookEntry entry;
		const int kind = record.value(QStringLiteral("Kind")).toInt();
		entry.kind = kind == 0 ? imtauth::AddressBookEntry::K_INCOMING_REQUEST
					: kind == 1 ? imtauth::AddressBookEntry::K_OUTGOING_REQUEST
					: imtauth::AddressBookEntry::K_PARTNER;
		const QByteArray rowId = imtdb::VariantToByteArray(record.value(QStringLiteral("RowId")));
		if (entry.kind == imtauth::AddressBookEntry::K_PARTNER){
			entry.connectionId = rowId;
		}
		else{
			entry.requestId = rowId;
		}
		entry.partnerId = imtdb::VariantToByteArray(record.value(QStringLiteral("PartnerId")));
		entry.partnerName = record.value(QStringLiteral("PartnerName")).toString();
		entry.message = record.value(QStringLiteral("Message")).toString();
		entry.since = SinceText(record.value(QStringLiteral("Since")));
		page.entries.append(entry);
	}

	return true;
}


// private methods

QString CAddressBookProviderComp::CreateRowsQuery(const QByteArray& tenantId) const
{
	const QString requests = TableName(*m_requestsTableNameAttrPtr);
	const QString connections = TableName(*m_connectionsTableNameAttrPtr);
	const QString tenants = TableName(*m_tenantsTableNameAttrPtr);
	const QString tenant = imtdb::SqlLiteral(QString::fromUtf8(tenantId));
	const QString pending = QString::number(int(imtauth::ITenantConnectionRequestInfo::CRS_PENDING));
	const QString active = QString::number(int(imtauth::ITenantConnectionInfo::CS_ACTIVE));

	// The name of the other organization, its ID when it has none
	const QString partnerName = QStringLiteral(R"(COALESCE(NULLIF(t."Name", ''), %1))");

	// A request: 0 to the organization, 1 from it; the IDs are substituted in one pass, so none of them is read as a placeholder
	const QString requestRows = QStringLiteral(
				R"(SELECT %1 AS "Kind", %2 AS "RowId", %3 AS "PartnerId", %4 AS "PartnerName", COALESCE(r."Message", '') AS "Message", )"
				R"(r."CreatedAt" AS "Since" )"
				R"(FROM %5 r LEFT JOIN %6 t ON t."Id" = r.%7 )"
				R"(WHERE r.%8 = %9 AND r."Status" = )") + pending;

	const QString incoming = requestRows.arg(
				QStringLiteral("0"),
				AsText(QStringLiteral(R"(r."Id")")),
				AsText(QStringLiteral(R"(r."SourceTenantId")")),
				partnerName.arg(AsText(QStringLiteral(R"(r."SourceTenantId")"))),
				requests,
				tenants,
				QStringLiteral(R"("SourceTenantId")"),
				QStringLiteral(R"("TargetTenantId")"),
				tenant);

	const QString outgoing = requestRows.arg(
				QStringLiteral("1"),
				AsText(QStringLiteral(R"(r."Id")")),
				AsText(QStringLiteral(R"(r."TargetTenantId")")),
				partnerName.arg(AsText(QStringLiteral(R"(r."TargetTenantId")"))),
				requests,
				tenants,
				QStringLiteral(R"("TargetTenantId")"),
				QStringLiteral(R"("SourceTenantId")"),
				tenant);

	// A connection names the organization on either side
	const QString otherSide = QStringLiteral(R"(CASE WHEN c."TenantAId" = %1 THEN c."TenantBId" ELSE c."TenantAId" END)").arg(tenant);
	const QString partners = QStringLiteral(
				R"(SELECT 2 AS "Kind", %1 AS "RowId", %2 AS "PartnerId", %3 AS "PartnerName", '' AS "Message", c."CreatedAt" AS "Since" )"
				R"(FROM %4 c LEFT JOIN %5 t ON t."Id" = %6 )"
				R"(WHERE (c."TenantAId" = %7 OR c."TenantBId" = %7) AND c."Status" = %8)")
				.arg(
							AsText(QStringLiteral(R"(c."Id")")),
							AsText(otherSide),
							partnerName.arg(AsText(otherSide)),
							connections,
							tenants,
							otherSide,
							tenant,
							active);

	return incoming + QStringLiteral(" UNION ALL ") + outgoing + QStringLiteral(" UNION ALL ") + partners;
}


QString CAddressBookProviderComp::AsText(const QString& column) const
{
	// The IDs are UUIDs in PostgreSQL and text in SQLite
	return IsPostgres() ? QStringLiteral("CAST(%1 AS TEXT)").arg(column) : column;
}


QString CAddressBookProviderComp::TableName(const QByteArray& tableName) const
{
	return QStringLiteral(R"("%1")").arg(QString::fromUtf8(tableName));
}


bool CAddressBookProviderComp::IsPostgres() const
{
	return m_databaseEngineCompPtr->GetDatabaseDriverId() == QByteArrayLiteral("QPSQL");
}


} // namespace imtauthdb


