// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauthdb/COrganizationMemberProviderComp.h>


// Qt includes
#include <QtCore/QDateTime>
#include <QtCore/QTimeZone>
#include <QtCore/QUuid>
#include <QtSql/QSqlError>
#include <QtSql/QSqlQuery>
#include <QtSql/QSqlRecord>

// ImtCore includes
#include <imtauth/ITenantInvitation.h>
#include <imtauthdb/AuthSql.h>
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

	// PostgreSQL gives a time without a zone, SQLite the text it was written as: both are UTC
	QDateTime dateTime = value.toDateTime();
	if (dateTime.isValid() && dateTime.timeSpec() == Qt::LocalTime){
		dateTime.setTimeZone(QTimeZone::UTC);
	}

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

	// The kinds in the order of the list: the invitations, the members with the owner, the users the organization created
	const QList<QStringList> kindParts = CreateKindQueries(request.tenantId, ownerId, creatorId, request.isMembersOnly);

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

	// Each kind is counted and read alone: a portion reads only the kinds it reaches, the members along the index of the names
	QSqlError sqlError;
	QList<int> kindCounts;
	for (const QStringList& parts : kindParts){
		QSqlQuery countQuery = m_databaseEngineCompPtr->ExecSqlQuery(
					QStringLiteral(R"(SELECT COUNT(*) FROM (%1) "KindRows" WHERE %2;)").arg(parts.join(QStringLiteral(" UNION ALL ")), condition).toUtf8(),
					&sqlError,
					true);
		if (sqlError.type() != QSqlError::NoError || !countQuery.next()){
			SendErrorMessage(0, sqlError.text(), "Organization members");

			return false;
		}

		kindCounts.append(countQuery.value(0).toInt());
		page.totalCount += kindCounts.last();
	}

	// Below 0 the count reads to the end
	int skipped = qMax(0, request.offset);
	int left = request.count;
	const QString order = QStringLiteral(R"( ORDER BY "SortKey", "UserId")");
	for (qsizetype kindIndex = 0; kindIndex < kindParts.size() && left != 0; ++kindIndex){
		if (skipped >= kindCounts[kindIndex]){
			skipped -= kindCounts[kindIndex];

			continue;
		}

		// Each part reads in its order only as far as the portion reaches: a union sorted as one would sort all its rows
		const QString reach = (left > 0) ? authsql::Portion(0, skipped + left, IsPostgres()) : QString();
		QStringList portions;
		for (qsizetype partIndex = 0; partIndex < kindParts[kindIndex].size(); ++partIndex){
			portions.append(QStringLiteral(R"(SELECT * FROM (SELECT * FROM (%1) "KindRows" WHERE %2%3%4) "Part%5")")
						.arg(kindParts[kindIndex][partIndex], condition, order, reach)
						.arg(partIndex));
		}

		QSqlQuery selectQuery = m_databaseEngineCompPtr->ExecSqlQuery(
					(portions.join(QStringLiteral(" UNION ALL ")) + order + authsql::Portion(skipped, left, IsPostgres())).toUtf8(),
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

			if (left > 0){
				--left;
			}
		}

		skipped = 0;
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


QList<QStringList> COrganizationMemberProviderComp::CreateKindQueries(const QByteArray& tenantId, const QByteArray& ownerId, const QByteArray& creatorId, bool isMembersOnly) const
{
	const bool isPostgres = IsPostgres();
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
	const QString invitedName = userName.arg(QStringLiteral("ui"), AsText(QStringLiteral(R"(inv."UserId")")));
	QString invitations = (QStringLiteral(
				R"(SELECT 0 AS "Kind", %1 AS "InvitationId", %2 AS "UserId", %3 AS "UserName", '' AS "OrgPermissions", )"
				R"(%4 AS "InvitedByUserId", %5 AS "InvitedByName", inv."CreatedAt" AS "CreatedAt", inv."ExpiresAt" AS "ExpiresAt", %10 AS "SortKey" )"
				R"(FROM %6 inv )"
				R"(LEFT JOIN %7 ui ON ui."DocumentId" = inv."UserId" AND ui."State" = 'Active' )"
				R"(LEFT JOIN %7 ub ON ub."DocumentId" = inv."InvitedByUserId" AND ub."State" = 'Active' )"
				R"(WHERE inv."TenantId" = %8 AND inv."Status" = )") + pendingStatus + QStringLiteral(
				R"( AND NOT EXISTS (SELECT 1 FROM %9 ms WHERE ms."TenantId" = inv."TenantId" AND ms."UserId" = inv."UserId" AND ms."IsActive" = TRUE))"))
				.arg(
							AsText(QStringLiteral(R"(inv."Id")")),
							AsText(QStringLiteral(R"(inv."UserId")")),
							invitedName,
							AsText(QStringLiteral(R"(inv."InvitedByUserId")")),
							userName.arg(QStringLiteral("ub"), AsText(QStringLiteral(R"(inv."InvitedByUserId")"))),
							TableName(*m_invitationsTableNameAttrPtr),
							users,
							tenant,
							memberships,
							authsql::NameSortKey(invitedName, isPostgres));
	if (!insiderIds.isEmpty()){
		invitations += QStringLiteral(R"( AND %1 NOT IN (%2))").arg(AsText(QStringLiteral(R"(inv."UserId")")), insiderIds.join(QStringLiteral(", ")));
	}

	// Read from the current rows of the users along the index of their names: a removed user stays a member, shown by its ID
	QString members = QStringLiteral(
				R"(SELECT 1 AS "Kind", '' AS "InvitationId", %1 AS "UserId", %2 AS "UserName", m."OrgPermissions" AS "OrgPermissions", )"
				R"('' AS "InvitedByUserId", '' AS "InvitedByName", NULL AS "CreatedAt", NULL AS "ExpiresAt", %3 AS "SortKey" )"
				R"(FROM %4 um )"
				R"(JOIN %5 m ON m."UserId" = um."DocumentId" AND m."TenantId" = %6 AND m."IsActive" = TRUE )"
				R"(WHERE um."State" <> 'InActive')")
				.arg(
							AsText(QStringLiteral(R"(um."DocumentId")")),
							authsql::UserName(QStringLiteral("um"), isPostgres),
							authsql::UserNameKey(QStringLiteral("um"), isPostgres),
							users,
							memberships,
							tenant);

	// The creator is no member unless it owns the organization
	if (!creatorId.isEmpty() && creatorId != ownerId){
		members += QStringLiteral(R"( AND %1 <> %2)").arg(AsText(QStringLiteral(R"(m."UserId")")), creator);
	}

	// The owner is a member even without a membership; a user ID of PostgreSQL is a UUID
	QStringList memberParts = {members};
	if (!ownerId.isEmpty() && (!isPostgres || IsUuid(ownerId))){
		const QString ownerName = QStringLiteral(R"(COALESCE((SELECT NULLIF(uo."Name", '') FROM %1 uo WHERE uo."DocumentId" = %2 AND uo."State" = 'Active' LIMIT 1), %2))")
					.arg(users, owner);
		memberParts.append(QStringLiteral(
					R"(SELECT 1 AS "Kind", '' AS "InvitationId", %1 AS "UserId", %2 AS "UserName", '' AS "OrgPermissions", '' AS "InvitedByUserId", )"
					R"('' AS "InvitedByName", NULL AS "CreatedAt", NULL AS "ExpiresAt", %3 AS "SortKey" )"
					R"(WHERE NOT EXISTS (SELECT 1 FROM %4 ms WHERE ms."TenantId" = %5 AND ms."UserId" = %1 AND ms."IsActive" = TRUE))")
					.arg(owner, ownerName, authsql::NameSortKey(ownerName, isPostgres), memberships, tenant));
	}

	if (isMembersOnly){
		return {memberParts};
	}

	// The users the organization created, neither members nor invited; the key (TenantId, EntityType, EntityId) of the bindings finds them.
	// The members and the invited are excluded by the text of the ID first, also when a search makes the join look cheaper; the rest is
	// joined with the users by the text of the ID: a cast of each ID to a UUID costs more than the join itself
	QString created = (QStringLiteral(
				R"(SELECT cb."EntityId" AS "EntityId" FROM %1 cb WHERE cb."TenantId" = %2 AND cb."EntityType" = %3 )"
				R"(AND NOT EXISTS (SELECT 1 FROM %4 ms WHERE ms."TenantId" = %5 AND %6 = cb."EntityId" AND ms."IsActive" = TRUE) )"
				R"(AND NOT EXISTS (SELECT 1 FROM %7 inv WHERE inv."TenantId" = %5 AND %8 = cb."EntityId" AND inv."Status" = )") + pendingStatus + QStringLiteral(")"))
				.arg(
							TableName(*m_bindingsTableNameAttrPtr),
							imtdb::SqlLiteral(QString::fromUtf8(tenantId)),
							imtdb::SqlLiteral(QString::fromUtf8(*m_creatorBindingEntityTypeAttrPtr)),
							memberships,
							tenant,
							AsText(QStringLiteral(R"(ms."UserId")")),
							TableName(*m_invitationsTableNameAttrPtr),
							AsText(QStringLiteral(R"(inv."UserId")")));
	if (!ownerId.isEmpty()){
		created += QStringLiteral(R"( AND cb."EntityId" <> %1)").arg(owner);
	}

	const QString externals = QStringLiteral(
				R"(WITH "CreatedRows" AS MATERIALIZED (%1) )"
				R"(SELECT 2 AS "Kind", '' AS "InvitationId", %2 AS "UserId", %3 AS "UserName", '' AS "OrgPermissions", )"
				R"('' AS "InvitedByUserId", '' AS "InvitedByName", NULL AS "CreatedAt", NULL AS "ExpiresAt", %4 AS "SortKey" )"
				R"(FROM "CreatedRows" cr JOIN %5 ue ON %2 = cr."EntityId" AND ue."State" = 'Active')")
				.arg(
							created,
							AsText(QStringLiteral(R"(ue."DocumentId")")),
							authsql::UserName(QStringLiteral("ue"), isPostgres),
							authsql::UserNameKey(QStringLiteral("ue"), isPostgres),
							users);

	return {{invitations}, memberParts, {externals}};
}


QString COrganizationMemberProviderComp::AsText(const QString& column) const
{
	// The IDs are UUIDs in PostgreSQL and text in SQLite
	return IsPostgres() ? column + QStringLiteral("::text") : column;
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


