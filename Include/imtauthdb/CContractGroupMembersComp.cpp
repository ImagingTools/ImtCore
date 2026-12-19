// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauthdb/CContractGroupMembersComp.h>


// Qt includes
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QSet>
#include <QtSql/QSqlError>
#include <QtSql/QSqlQuery>
#include <QtSql/QSqlRecord>

// ImtCore includes
#include <imtauthdb/AuthSql.h>
#include <imtdb/imtdb.h>


namespace imtauthdb
{


namespace
{


/// The IDs of one IN list: a list of tens of thousands is sent in portions
constexpr int s_idPortionSize = 500;


/// The IDs once each, in their order
QByteArrayList UniqueIds(const QByteArrayList& ids)
{
	QByteArrayList retVal;
	QSet<QByteArray> seen;
	for (const QByteArray& id : ids){
		if (!id.isEmpty() && !seen.contains(id)){
			seen.insert(id);
			retVal.append(id);
		}
	}

	return retVal;
}


QByteArrayList ReadGroupIds(const QVariant& value)
{
	QByteArrayList retVal;
	const QJsonArray groups = QJsonDocument::fromJson(value.toString().toUtf8()).array();
	for (const QJsonValue& group : groups){
		const QByteArray groupId = group.toString().toUtf8();
		if (!groupId.isEmpty()){
			retVal.append(groupId);
		}
	}

	return retVal;
}


} // anonymous namespace


// reimplemented (imtauth::IContractGroupMembers)

bool CContractGroupMembersComp::ListMembers(const imtauth::ContractGroupMemberListRequest& request, imtauth::ContractGroupMemberPage& page) const
{
	page = imtauth::ContractGroupMemberPage();

	const QString rows = CreateMemberRows(request.scope);
	if (rows.isEmpty()){
		return m_databaseEngineCompPtr.IsValid();
	}

	QStringList conditions;
	const QString text = request.text.trimmed();
	if (!text.isEmpty()){
		conditions.append(imtdb::CreateContainsIgnoringCaseCondition(QStringLiteral(R"("UserName")"), text));
	}

	if (request.answer >= 0){
		conditions.append(QStringLiteral(R"("Answer" = )") + QString::number(request.answer));
	}

	const QString condition = conditions.isEmpty() ? QStringLiteral("1 = 1") : conditions.join(QStringLiteral(" AND "));

	// The counts of all the users and of the selection in one pass, apart from the portion: a count in the portion makes it read every row
	QSqlError sqlError;
	QSqlQuery countQuery = m_databaseEngineCompPtr->ExecSqlQuery(
				QStringLiteral(
							R"(SELECT COUNT(*), COALESCE(SUM(CASE WHEN "Answer" = 1 THEN 1 ELSE 0 END), 0), )"
							R"(COALESCE(SUM(CASE WHEN "Answer" = 2 THEN 1 ELSE 0 END), 0), )"
							R"(COALESCE(SUM(CASE WHEN %1 THEN 1 ELSE 0 END), 0) FROM (%2) "MemberRows")")
							.arg(condition, rows).toUtf8(),
				&sqlError,
				true);
	if (sqlError.type() != QSqlError::NoError || !countQuery.next()){
		SendErrorMessage(0, sqlError.text(), "Contract group members");

		return false;
	}

	page.memberCount = countQuery.value(0).toInt();
	page.acceptedCount = countQuery.value(1).toInt();
	page.declinedCount = countQuery.value(2).toInt();
	page.totalCount = countQuery.value(3).toInt();

	if (request.count == 0 || qMax(0, request.offset) >= page.totalCount){
		return true;
	}

	// The reason of an answer is in the document of the acceptance: read for the rows of the portion only
	const QString comment = IsPostgres()
				? QStringLiteral(R"(CAST(pacc."Data" AS jsonb)->>'Comment')")
				: QStringLiteral(R"(json_extract(pacc."Data", '$.Comment'))");

	return ReadEntries(
				QStringLiteral(
							R"(SELECT p.*, CASE WHEN p."Answer" = 0 THEN NULL ELSE %1 END AS "Comment" )"
							R"(FROM (SELECT * FROM (%2) "MemberRows" WHERE %3 ORDER BY "SortKey", "UserId"%4) p )"
							R"(LEFT JOIN %5 pacc ON pacc."Id" = %6 || '.' || p."UserId" ORDER BY p."SortKey", p."UserId")")
							.arg(
										comment,
										rows,
										condition,
										authsql::Portion(request.offset, request.count, IsPostgres()),
										Table(*m_acceptancesTableNameAttrPtr),
										authsql::Literal(request.scope.contractId)),
				page.entries);
}


bool CContractGroupMembersComp::GetMembers(const imtauth::ContractGroupMemberScope& scope, imtauth::ContractGroupMemberEntries& members) const
{
	members.clear();

	const QString rows = CreateMemberRows(scope);
	if (rows.isEmpty()){
		return m_databaseEngineCompPtr.IsValid();
	}

	return ReadEntries(QStringLiteral(R"(SELECT * FROM (%1) "MemberRows" ORDER BY "SortKey", "UserId")").arg(rows), members);
}


bool CContractGroupMembersComp::FilterMembers(const imtauth::ContractGroupMemberScope& scope, const QByteArrayList& userIds, QByteArrayList& memberIds) const
{
	// The result may be the list asked about
	const QByteArrayList askedIds = UniqueIds(userIds);
	memberIds.clear();
	if (!m_databaseEngineCompPtr.IsValid()){
		return false;
	}

	for (qsizetype index = 0; index < askedIds.size(); index += s_idPortionSize){
		const QByteArrayList portion = askedIds.mid(index, s_idPortionSize);
		const QString rows = CreateMemberRows(scope, &portion);
		if (rows.isEmpty()){
			continue;
		}

		QByteArrayList portionMemberIds;
		if (!SelectIds(QStringLiteral(R"(SELECT "UserId" FROM (%1) "MemberRows")").arg(rows), portionMemberIds)){
			memberIds.clear();

			return false;
		}

		memberIds.append(portionMemberIds);
	}

	return true;
}


bool CContractGroupMembersComp::GetUnansweredMemberIds(
			const imtauth::ContractGroupMemberScope& scope,
			const QByteArray& afterUserId,
			int count,
			QByteArrayList& userIds) const
{
	// The last portion is often given as the start of the next one
	const QByteArray afterId = afterUserId;
	userIds.clear();
	if (!m_databaseEngineCompPtr.IsValid() || count <= 0){
		return false;
	}

	const QString rows = CreateMemberRows(scope);
	if (rows.isEmpty()){
		return true;
	}

	return SelectIds(
				QStringLiteral(R"(SELECT "UserId" FROM (%1) "MemberRows" WHERE "Answer" = 0 AND "UserId" > %2 ORDER BY "UserId" LIMIT %3)")
							.arg(rows, authsql::Literal(afterId), QString::number(count)),
				userIds);
}


// private methods

QString CContractGroupMembersComp::CreateMemberRows(const imtauth::ContractGroupMemberScope& scope, const QByteArrayList* userIdsPtr) const
{
	if (!m_databaseEngineCompPtr.IsValid() || scope.contractId.isEmpty() || scope.tenantId.isEmpty() || scope.groupIds.isEmpty()){
		return QString();
	}

	const bool isPostgres = IsPostgres();

	// The IDs of the organizations and the users are UUIDs in PostgreSQL: another one selects nobody there
	if (isPostgres && !authsql::IsUuid(scope.tenantId)){
		return QString();
	}

	QString userCondition;
	if (userIdsPtr != nullptr){
		QByteArrayList userIds;
		for (const QByteArray& userId : *userIdsPtr){
			if (!isPostgres || authsql::IsUuid(userId)){
				userIds.append(userId);
			}
		}

		if (userIds.isEmpty()){
			return QString();
		}

		userCondition = QStringLiteral(R"( AND u."DocumentId" IN (%1))").arg(imtdb::SqlValueList(userIds));
	}

	QStringList groupLiterals;
	for (const QByteArray& groupId : scope.groupIds){
		groupLiterals.append(authsql::Literal(groupId));
	}

	// The groups a user is put in are an array of its document; the index of PostgreSQL finds the users of the groups
	const QString groups = isPostgres ? QStringLiteral(R"(u."Document"->'Groups')") : QStringLiteral(R"(json_extract(u."Document", '$.Groups'))");
	const QString groupCondition = isPostgres
				? QStringLiteral(R"((%1 ?| array[%2]))").arg(groups, groupLiterals.join(QStringLiteral(", ")))
				: QStringLiteral(R"(EXISTS (SELECT 1 FROM json_each(%1) AS item WHERE item.value IN (%2)))").arg(groups, groupLiterals.join(QStringLiteral(", ")));
	const QString groupsText = isPostgres ? QStringLiteral("CAST(%1 AS TEXT)").arg(groups) : groups;

	const QString userId = authsql::AsText(QStringLiteral(R"(u."DocumentId")"), isPostgres);

	// A user of the groups who left the organization is no member of its contracts: only its active members count
	return QStringLiteral(
				R"(SELECT %1 AS "UserId", %2 AS "UserName", %3 AS "Groups", )"
				R"(CASE WHEN acc."Id" IS NULL THEN 0 WHEN acc."IsAccepted" = 1 THEN 1 ELSE 2 END AS "Answer", acc."AnsweredAt" AS "AnsweredAt", %4 AS "SortKey" )"
				R"(FROM %5 u )"
				R"(JOIN %6 m ON m."UserId" = u."DocumentId" AND m."TenantId" = %7 AND m."IsActive" = TRUE )"
				R"(LEFT JOIN %8 acc ON acc."Id" = %9 || '.' || %1 )"
				R"(WHERE u."State" = 'Active' AND %10%11)")
				.arg(
							userId,
							authsql::UserName(QStringLiteral("u"), isPostgres),
							groupsText,
							authsql::UserNameKey(QStringLiteral("u"), isPostgres),
							Table(*m_usersTableNameAttrPtr),
							Table(*m_membershipsTableNameAttrPtr),
							authsql::Literal(scope.tenantId),
							Table(*m_acceptancesTableNameAttrPtr),
							authsql::Literal(scope.contractId),
							groupCondition,
							userCondition);
}


bool CContractGroupMembersComp::ReadEntries(const QString& query, imtauth::ContractGroupMemberEntries& entries) const
{
	entries.clear();

	QSqlError sqlError;
	QSqlQuery selectQuery = m_databaseEngineCompPtr->ExecSqlQuery(query.toUtf8(), &sqlError, true);
	if (sqlError.type() != QSqlError::NoError){
		SendErrorMessage(0, sqlError.text(), "Contract group members");

		return false;
	}

	while (selectQuery.next()){
		const QSqlRecord record = selectQuery.record();

		imtauth::ContractGroupMemberEntry entry;
		entry.userId = imtdb::VariantToByteArray(record.value(QStringLiteral("UserId")));
		entry.userName = record.value(QStringLiteral("UserName")).toString();
		entry.groupIds = ReadGroupIds(record.value(QStringLiteral("Groups")));
		entry.answer = imtauth::ContractGroupMemberEntry::Answer(qBound(0, record.value(QStringLiteral("Answer")).toInt(), int(imtauth::ContractGroupMemberEntry::A_DECLINED)));
		entry.answeredAt = authsql::ReadTime(record.value(QStringLiteral("AnsweredAt")));
		if (record.contains(QStringLiteral("Comment"))){
			entry.comment = record.value(QStringLiteral("Comment")).toString();
		}

		entries.append(entry);
	}

	return true;
}


bool CContractGroupMembersComp::SelectIds(const QString& query, QByteArrayList& ids) const
{
	ids.clear();

	QSqlError sqlError;
	QSqlQuery sqlQuery = m_databaseEngineCompPtr->ExecSqlQuery(query.toUtf8(), &sqlError, true);
	if (sqlError.type() != QSqlError::NoError){
		SendErrorMessage(0, sqlError.text(), "Contract group members");

		return false;
	}

	while (sqlQuery.next()){
		ids.append(imtdb::VariantToByteArray(sqlQuery.value(0)));
	}

	return true;
}


QString CContractGroupMembersComp::Table(const QByteArray& tableName) const
{
	return authsql::Table(tableName);
}


bool CContractGroupMembersComp::IsPostgres() const
{
	return m_databaseEngineCompPtr->GetDatabaseDriverId() == QByteArrayLiteral("QPSQL");
}


} // namespace imtauthdb


