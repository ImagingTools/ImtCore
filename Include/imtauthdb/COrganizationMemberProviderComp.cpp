// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauthdb/COrganizationMemberProviderComp.h>


// Qt includes
#include <QtCore/QDateTime>
#include <QtCore/QUuid>
#include <QtSql/QSqlError>
#include <QtSql/QSqlQuery>
#include <QtSql/QSqlRecord>

// ImtCore includes
#include <imtauth/ITenantInvitation.h>
#include <imtdb/imtdb.h>


namespace imtauthdb
{


namespace
{


bool IsUuid(const QByteArray& id)
{
	return !QUuid::fromString(QString::fromUtf8(id)).isNull();
}


// A time of the database as the invitations give it
QString DateTimeText(const QVariant& value)
{
	if (value.isNull()){
		return QString();
	}

	const QDateTime dateTime = value.toDateTime();

	return dateTime.isValid() ? dateTime.toString(Qt::ISODateWithMs) : value.toString();
}


} // anonymous namespace


// reimplemented (imtauth::IOrganizationMemberProvider)

bool COrganizationMemberProviderComp::ListOrganizationMembers(
			const imtauth::OrganizationMemberListRequest& request,
			imtauth::OrganizationMemberPage& page) const
{
	page = imtauth::OrganizationMemberPage();

	if (!m_databaseEngineCompPtr.IsValid()){
		return false;
	}

	// The IDs of the organizations are UUIDs in PostgreSQL: another one is no organization there
	if (request.tenantId.isEmpty() || (IsPostgres() && !IsUuid(request.tenantId))){
		return true;
	}

	QByteArray ownerId;
	QByteArray creatorId;
	bool isFound = false;
	if (!ReadTenant(request.tenantId, ownerId, creatorId, isFound)){
		return false;
	}

	if (!isFound){
		return true;
	}

	const QString rowsQuery = CreateRowsQuery(request.tenantId, ownerId, creatorId, request.isMembersOnly);

	QStringList conditions;
	const QString text = request.text.trimmed();
	if (!text.isEmpty()){
		conditions.append(imtdb::CreateContainsIgnoringCaseCondition(QStringLiteral(R"("UserName")"), text));
	}

	if (!request.userIds.isEmpty()){
		QStringList userIds;
		for (const QByteArray& userId : request.userIds){
			userIds.append(imtdb::SqlLiteral(QString::fromUtf8(userId)));
		}

		conditions.append(QStringLiteral(R"("UserId" IN (%1))").arg(userIds.join(QStringLiteral(", "))));
	}

	const QString condition = conditions.isEmpty() ? QStringLiteral("1 = 1") : conditions.join(QStringLiteral(" AND "));

	QSqlError sqlError;
	QSqlQuery countQuery = m_databaseEngineCompPtr->ExecSqlQuery(
				QStringLiteral(R"(WITH "MemberRows" AS (%1) SELECT COUNT(*) FROM "MemberRows" WHERE %2;)").arg(rowsQuery, condition).toUtf8(),
				&sqlError,
				true);
	if (sqlError.type() != QSqlError::NoError || !countQuery.next()){
		SendErrorMessage(0, sqlError.text(), "Organization members");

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
				QStringLiteral(R"(WITH "MemberRows" AS (%1) SELECT * FROM "MemberRows" WHERE %2 ORDER BY "Kind", "UserName", "UserId"%3;)")
							.arg(rowsQuery, condition, portion).toUtf8(),
				&sqlError,
				true);
	if (sqlError.type() != QSqlError::NoError){
		SendErrorMessage(0, sqlError.text(), "Organization members");

		return false;
	}

	while (selectQuery.next()){
		const QSqlRecord record = selectQuery.record();

		imtauth::OrganizationMemberRow row;
		const int kind = record.value(QStringLiteral("Kind")).toInt();
		row.kind = kind == 0
					? imtauth::OrganizationMemberRow::K_INVITATION
					: (kind == 2 ? imtauth::OrganizationMemberRow::K_EXTERNAL : imtauth::OrganizationMemberRow::K_MEMBER);
		row.userId = imtdb::VariantToByteArray(record.value(QStringLiteral("UserId")));
		row.userName = record.value(QStringLiteral("UserName")).toString();
		const QString permissions = record.value(QStringLiteral("OrgPermissions")).toString();
		for (const QString& permission : permissions.split(QLatin1Char('|'), Qt::SkipEmptyParts)){
			row.organizationPermissions.append(permission.toUtf8());
		}
		row.invitationId = imtdb::VariantToByteArray(record.value(QStringLiteral("InvitationId")));
		row.invitedByUserId = imtdb::VariantToByteArray(record.value(QStringLiteral("InvitedByUserId")));
		row.invitedByName = record.value(QStringLiteral("InvitedByName")).toString();
		row.createdAt = DateTimeText(record.value(QStringLiteral("CreatedAt")));
		row.expiresAt = DateTimeText(record.value(QStringLiteral("ExpiresAt")));
		page.rows.append(row);
	}

	return true;
}


// private methods

bool COrganizationMemberProviderComp::ReadTenant(const QByteArray& tenantId, QByteArray& ownerId, QByteArray& creatorId, bool& isFound) const
{
	isFound = false;

	QSqlError sqlError;
	QSqlQuery query = m_databaseEngineCompPtr->ExecSqlQuery(
				QStringLiteral(R"(SELECT "OwnerId", "CreatorId" FROM %1 WHERE "Id" = %2;)")
							.arg(TableName(*m_tenantsTableNameAttrPtr), imtdb::SqlLiteral(QString::fromUtf8(tenantId)))
							.toUtf8(),
				&sqlError,
				true);
	if (sqlError.type() != QSqlError::NoError){
		SendErrorMessage(0, sqlError.text(), "Organization members");

		return false;
	}

	if (query.next()){
		isFound = true;
		ownerId = imtdb::VariantToByteArray(query.value(0));
		creatorId = imtdb::VariantToByteArray(query.value(1));
	}

	return true;
}


QString COrganizationMemberProviderComp::CreateRowsQuery(const QByteArray& tenantId, const QByteArray& ownerId, const QByteArray& creatorId, bool isMembersOnly) const
{
	const QString memberships = TableName(*m_membershipsTableNameAttrPtr);
	const QString users = TableName(*m_usersTableNameAttrPtr);
	const QString tenant = imtdb::SqlLiteral(QString::fromUtf8(tenantId));
	const QString owner = imtdb::SqlLiteral(QString::fromUtf8(ownerId));
	const QString creator = imtdb::SqlLiteral(QString::fromUtf8(creatorId));

	// The name of a user, its ID when it has none
	const QString userName = QStringLiteral(R"(COALESCE(NULLIF(%1."Name", ''), %2))");

	// The owner and the creator are in the organization: an invitation of one of them is stale
	QStringList insiderIds;
	if (!ownerId.isEmpty()){
		insiderIds.append(owner);
	}
	if (!creatorId.isEmpty()){
		insiderIds.append(creator);
	}

	const QString pendingStatus = QString::number(int(imtauth::ITenantInvitation::TIS_PENDING));

	// The memberships take one placeholder of the same pass: a second pass would read a placeholder in the ID of the organization
	QString invitations = (QStringLiteral(
				R"(SELECT 0 AS "Kind", %1 AS "InvitationId", %2 AS "UserId", %3 AS "UserName", '' AS "OrgPermissions", )"
				R"(%4 AS "InvitedByUserId", %5 AS "InvitedByName", inv."CreatedAt" AS "CreatedAt", inv."ExpiresAt" AS "ExpiresAt" )"
				R"(FROM %6 inv )"
				R"(LEFT JOIN %7 ui ON ui."DocumentId" = inv."UserId" AND ui."State" = 'Active' )"
				R"(LEFT JOIN %7 ub ON ub."DocumentId" = inv."InvitedByUserId" AND ub."State" = 'Active' )"
				R"(WHERE inv."TenantId" = %8 AND inv."Status" = )") + pendingStatus + QStringLiteral(
				R"( AND NOT EXISTS (SELECT 1 FROM %9 ms WHERE ms."TenantId" = inv."TenantId" AND ms."UserId" = inv."UserId" AND ms."IsActive" = TRUE))"))
				.arg(
							AsText(QStringLiteral(R"(inv."Id")")),
							AsText(QStringLiteral(R"(inv."UserId")")),
							userName.arg(QStringLiteral("ui"), AsText(QStringLiteral(R"(inv."UserId")"))),
							AsText(QStringLiteral(R"(inv."InvitedByUserId")")),
							userName.arg(QStringLiteral("ub"), AsText(QStringLiteral(R"(inv."InvitedByUserId")"))),
							TableName(*m_invitationsTableNameAttrPtr),
							users,
							tenant,
							memberships);
	if (!insiderIds.isEmpty()){
		invitations += QStringLiteral(R"( AND %1 NOT IN (%2))").arg(AsText(QStringLiteral(R"(inv."UserId")")), insiderIds.join(QStringLiteral(", ")));
	}

	QString members = QStringLiteral(
				R"(SELECT 1 AS "Kind", '' AS "InvitationId", %1 AS "UserId", %2 AS "UserName", m."OrgPermissions" AS "OrgPermissions", )"
				R"('' AS "InvitedByUserId", '' AS "InvitedByName", NULL AS "CreatedAt", NULL AS "ExpiresAt" )"
				R"(FROM %3 m )"
				R"(LEFT JOIN %4 um ON um."DocumentId" = m."UserId" AND um."State" = 'Active' )"
				R"(WHERE m."TenantId" = %5 AND m."IsActive" = TRUE)")
				.arg(
							AsText(QStringLiteral(R"(m."UserId")")),
							userName.arg(QStringLiteral("um"), AsText(QStringLiteral(R"(m."UserId")"))),
							memberships,
							users,
							tenant);

	// The creator is no member unless it owns the organization
	if (!creatorId.isEmpty() && creatorId != ownerId){
		members += QStringLiteral(R"( AND %1 <> %2)").arg(AsText(QStringLiteral(R"(m."UserId")")), creator);
	}

	// The users the organization created, neither members nor invited; the key (TenantId, EntityType, EntityId) of the bindings finds them
	const QString createdUserId = AsUserId(QStringLiteral(R"(cb."EntityId")"));
	QString externals = (QStringLiteral(
				R"(SELECT 2, '', cb."EntityId", %1, '', '', '', NULL, NULL )"
				R"(FROM %2 cb )"
				R"(JOIN %3 ue ON ue."DocumentId" = %4 AND ue."State" = 'Active' )"
				R"(WHERE cb."TenantId" = %5 AND cb."EntityType" = %6 )"
				R"(AND NOT EXISTS (SELECT 1 FROM %7 ms WHERE ms."TenantId" = %8 AND ms."UserId" = ue."DocumentId" AND ms."IsActive" = TRUE) )"
				R"(AND NOT EXISTS (SELECT 1 FROM %9 inv WHERE inv."TenantId" = %8 AND inv."UserId" = ue."DocumentId" AND inv."Status" = )") + pendingStatus + QStringLiteral(")"))
				.arg(
							userName.arg(QStringLiteral("ue"), QStringLiteral(R"(cb."EntityId")")),
							TableName(*m_bindingsTableNameAttrPtr),
							users,
							createdUserId,
							imtdb::SqlLiteral(QString::fromUtf8(tenantId)),
							imtdb::SqlLiteral(QString::fromUtf8(*m_creatorBindingEntityTypeAttrPtr)),
							memberships,
							tenant,
							TableName(*m_invitationsTableNameAttrPtr));
	if (!ownerId.isEmpty()){
		externals += QStringLiteral(R"( AND cb."EntityId" <> %1)").arg(owner);
	}

	// The members come alone or after the invitations, which name the columns for all; the external users are no members
	QString retVal = isMembersOnly
				? members
				: invitations + QStringLiteral(" UNION ALL ") + members + QStringLiteral(" UNION ALL ") + externals;

	// The owner is a member even without a membership; a user ID of PostgreSQL is a UUID
	if (!ownerId.isEmpty() && (!IsPostgres() || IsUuid(ownerId))){
		retVal += QStringLiteral(
					R"( UNION ALL SELECT 1, '', %1, COALESCE((SELECT NULLIF(uo."Name", '') FROM %2 uo WHERE uo."DocumentId" = %1 AND uo."State" = 'Active' LIMIT 1), %1), )"
					R"('', '', '', NULL, NULL )"
					R"(WHERE NOT EXISTS (SELECT 1 FROM %3 ms WHERE ms."TenantId" = %4 AND ms."UserId" = %1 AND ms."IsActive" = TRUE))")
					.arg(owner, users, memberships, tenant);
	}

	return retVal;
}


QString COrganizationMemberProviderComp::AsText(const QString& column) const
{
	// The IDs are UUIDs in PostgreSQL and text in SQLite
	return IsPostgres() ? column + QStringLiteral("::text") : column;
}


QString COrganizationMemberProviderComp::AsUserId(const QString& textColumn) const
{
	// A cast of a text that is no UUID would fail the whole query
	if (!IsPostgres()){
		return textColumn;
	}

	return QStringLiteral(R"((CASE WHEN %1 ~* '^[0-9a-f]{8}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{12}$' THEN CAST(%1 AS uuid) END))").arg(textColumn);
}


QString COrganizationMemberProviderComp::TableName(const QByteArray& tableName) const
{
	return QStringLiteral(R"("%1")").arg(QString::fromUtf8(tableName));
}


bool COrganizationMemberProviderComp::IsPostgres() const
{
	return m_databaseEngineCompPtr->GetDatabaseDriverId() == QByteArrayLiteral("QPSQL");
}


} // namespace imtauthdb


