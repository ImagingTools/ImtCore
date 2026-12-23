// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauthdb/CContractAudienceComp.h>


// Qt includes
#include <QtCore/QHash>
#include <QtCore/QSet>
#include <QtSql/QSqlError>
#include <QtSql/QSqlQuery>
#include <QtSql/QSqlRecord>

// ImtCore includes
#include <imtauth/UserIdentifiers.h>
#include <imtbase/imtbase.h>
#include <imtauthdb/imtauthdb.h>
#include <imtauthdb/CUserTenantConnectionsComp.h>
#include <imtdb/imtdb.h>


namespace imtauthdb
{


namespace
{


/// The IDs of one IN list: a list of tens of thousands is sent in portions
constexpr int s_idPortionSize = 500;

/// Added users from which the statistics of the list are read again: a plan made for an empty list of a contract walks the whole list for each candidate
constexpr int s_analyzedAddedCount = 1000;

/// Candidates up to which a portion sorts them alone instead of walking the index of the names of all users
constexpr int s_sortedCandidateCount = 2000;


QList<QByteArrayList> SplitIds(const QByteArrayList& ids)
{
	QList<QByteArrayList> retVal;
	for (int i = 0; i < ids.size(); i += s_idPortionSize){
		retVal.append(ids.mid(i, s_idPortionSize));
	}

	return retVal;
}


QString AcceptanceLiteral(int acceptanceRequired)
{
	return acceptanceRequired < 0 ? QStringLiteral("NULL") : QString::number(acceptanceRequired > 0 ? 1 : 0);
}


} // anonymous namespace


QStringList CContractAudienceComp::GetTableStatements(const QString& tableName, const QByteArray& driverId)
{
	const bool isPostgres = driverId == QByteArrayLiteral("QPSQL");
	const bool isSqlite = driverId == QByteArrayLiteral("QSQLITE");
	const QString timeType = isSqlite ? QStringLiteral("TEXT") : QStringLiteral("TIMESTAMP");

	// The contracts of a user are found by its ID among the users listed now; a list is read by its contract
	const QString activeOnly = (isPostgres || isSqlite) ? QStringLiteral(R"( WHERE "RemovedAt" IS NULL)") : QString();

	return {
		QStringLiteral(
					R"(CREATE TABLE IF NOT EXISTS "%1" ()"
					R"("ContractId" TEXT NOT NULL, "UserId" TEXT NOT NULL, "Source" INTEGER NOT NULL DEFAULT 0, )"
					R"("AddedAt" %2, "AddedByUserId" TEXT, "AcceptanceRequired" INTEGER, "RemovedAt" %2, )"
					R"(PRIMARY KEY ("ContractId", "UserId")))").arg(tableName, timeType),
		QStringLiteral(R"(CREATE INDEX IF NOT EXISTS "Idx%1UserId" ON "%1" ("UserId"))").arg(tableName) + activeOnly,
		QStringLiteral(R"(CREATE INDEX IF NOT EXISTS "Idx%1ContractAddedAt" ON "%1" ("ContractId", "AddedAt"))").arg(tableName)};
}


QStringList CContractAudienceComp::GetRevisionTableStatements(const QString& tableName)
{
	return {QStringLiteral(R"(CREATE TABLE IF NOT EXISTS "%1" ("ContractId" TEXT PRIMARY KEY, "Revision" BIGINT NOT NULL DEFAULT 0))").arg(tableName)};
}


// reimplemented (imtauth::IContractAudience)

bool CContractAudienceComp::AddUsers(const imtauth::ContractAudienceAddRequest& request, imtauth::ContractAudienceChange& change)
{
	change = imtauth::ContractAudienceChange();
	if (request.contractId.isEmpty() || request.tenantId.isEmpty() || !EnsureTable()){
		return false;
	}

	const QString audience = imtdb::QuoteIdentifier(*m_audienceTableNameAttrPtr);
	const QString contract = imtdb::SqlLiteral(QString::fromUtf8(request.contractId));
	const QString now = imtdb::SqlTimeLiteral(QDateTime::currentDateTimeUtc());
	const QString addedBy = imtdb::SqlLiteral(QString::fromUtf8(request.addedByUserId));
	const QString source = QString::number(int(request.source));
	const QString acceptance = AcceptanceLiteral(request.acceptanceRequired);

	// A removed user is listed again: the row of the history becomes the new entry
	const QString upsert = QStringLiteral(
				R"( ON CONFLICT ("ContractId", "UserId") DO UPDATE SET "Source" = excluded."Source", "AddedAt" = excluded."AddedAt", )"
				R"("AddedByUserId" = excluded."AddedByUserId", "AcceptanceRequired" = excluded."AcceptanceRequired", "RemovedAt" = NULL)");

	QMutexLocker locker(&m_changeMutex);

	if (request.source == imtauth::ContractAudienceEntry::S_CREATED_USERS){
		// Every user the organization created, in one statement however many there are
		const QString createdUserId = imtdb::TextAsUuid(QStringLiteral(R"(cb."EntityId")"), IsPostgres());
		const QString createdUsers = QStringLiteral(
					R"(FROM %1 cb JOIN %2 u ON u."DocumentId" = %3 AND u."State" = 'Active' )"
					R"(WHERE cb."TenantId" = %4 AND cb."EntityType" = %5 )")
					.arg(
								imtdb::QuoteIdentifier(*m_bindingsTableNameAttrPtr),
								imtdb::QuoteIdentifier(*m_usersTableNameAttrPtr),
								createdUserId,
								imtdb::SqlLiteral(QString::fromUtf8(request.tenantId)),
								imtdb::SqlLiteral(QString::fromUtf8(*m_creatorBindingEntityTypeAttrPtr)));
		const QString listed = QStringLiteral(R"(EXISTS (SELECT 1 FROM %1 a WHERE a."ContractId" = %2 AND a."UserId" = cb."EntityId" AND a."RemovedAt" IS NULL))")
					.arg(audience, contract);

		QSqlError sqlError;
		QSqlQuery countQuery = m_databaseEngineCompPtr->ExecSqlQuery((QStringLiteral("SELECT COUNT(*) ") + createdUsers + QStringLiteral("AND ") + listed).toUtf8(), &sqlError, true);
		if (sqlError.type() != QSqlError::NoError || !countQuery.next()){
			SendErrorMessage(0, sqlError.text(), "Contract audience");

			return false;
		}

		change.alreadyCount = countQuery.value(0).toInt();

		const QString insert = QStringLiteral(
					R"(INSERT INTO %1 ("ContractId", "UserId", "Source", "AddedAt", "AddedByUserId", "AcceptanceRequired", "RemovedAt") )"
					R"(SELECT %2, cb."EntityId", %3, %4, %5, %6, NULL )")
					.arg(audience, contract, source, now, addedBy, acceptance)
					+ createdUsers + QStringLiteral("AND NOT ") + listed + upsert;
		if (!Exec(insert, &change.addedCount)){
			return false;
		}

		change.isTruncated = change.addedCount > 0;
		RefreshStatistics(change.addedCount);

		// The users are listed already: a revision that did not grow makes the servers look at the list later
		if (change.addedCount > 0 && !Exec(CreateRevisionStatement(request.contractId))){
			SendWarningMessage(0, QStringLiteral("The revision of the list of the contract '%1' could not be changed").arg(QString::fromUtf8(request.contractId)), "Contract audience");
		}

		return true;
	}

	QByteArrayList requestedIds;
	// A user the organization may not list is reported as it was asked for: an imported ID would tell that the account exists
	QHash<QByteArray, QString> importedIdentifiers;
	if (request.source == imtauth::ContractAudienceEntry::S_IMPORT){
		QHash<QString, QByteArray> foundIds;
		if (!ResolveIdentifiers(request.identifiers, foundIds)){
			return false;
		}

		QSet<QString> seen;
		for (const QString& identifier : request.identifiers){
			const QString trimmed = identifier.trimmed();
			if (trimmed.isEmpty() || seen.contains(trimmed)){
				continue;
			}

			seen.insert(trimmed);
			const QByteArray userId = foundIds.value(trimmed);
			if (userId.isEmpty()){
				change.notFound.append(trimmed);
			}
			else{
				requestedIds.append(userId);
				if (!importedIdentifiers.contains(userId)){
					importedIdentifiers.insert(userId, trimmed);
				}
			}
		}

		requestedIds = imtbase::UniqueIds(requestedIds);
	}
	else{
		requestedIds = imtbase::UniqueIds(request.userIds);
	}

	if (requestedIds.isEmpty()){
		return true;
	}

	if (!m_databaseEngineCompPtr->BeginTransaction()){
		return false;
	}

	for (const QByteArrayList& portion : SplitIds(requestedIds)){
		QSet<QByteArray> eligibleIds;
		QSet<QByteArray> listedIds;
		const bool isRead = SelectEligible(request.tenantId, portion, eligibleIds)
					&& SelectIds(QStringLiteral(R"(SELECT "UserId" FROM %1 WHERE "ContractId" = %2 AND "RemovedAt" IS NULL AND "UserId" IN (%3))")
										.arg(audience, contract, imtdb::SqlValueList(portion)), listedIds);
		if (!isRead){
			m_databaseEngineCompPtr->CancelTransaction();
			change = imtauth::ContractAudienceChange();

			return false;
		}

		QStringList rows;
		for (const QByteArray& userId : portion){
			if (!eligibleIds.contains(userId)){
				change.notFound.append(importedIdentifiers.value(userId, QString::fromUtf8(userId)));
			}
			else if (listedIds.contains(userId)){
				++change.alreadyCount;
			}
			else{
				rows.append(QStringLiteral("(%1, %2, %3, %4, %5, %6, NULL)")
							.arg(contract, imtdb::SqlLiteral(QString::fromUtf8(userId)), source, now, addedBy, acceptance));
				if (change.userIds.size() < s_maxListedUsers){
					change.userIds.append(userId);
				}
				else{
					change.isTruncated = true;
				}
			}
		}

		if (rows.isEmpty()){
			continue;
		}

		const QString insert = QStringLiteral(
					R"(INSERT INTO %1 ("ContractId", "UserId", "Source", "AddedAt", "AddedByUserId", "AcceptanceRequired", "RemovedAt") VALUES )")
					.arg(audience) + rows.join(QStringLiteral(", ")) + upsert;
		if (!Exec(insert)){
			m_databaseEngineCompPtr->CancelTransaction();
			change = imtauth::ContractAudienceChange();

			return false;
		}

		change.addedCount += rows.size();
	}

	if (change.addedCount > 0 && !Exec(CreateRevisionStatement(request.contractId))){
		m_databaseEngineCompPtr->CancelTransaction();
		change = imtauth::ContractAudienceChange();

		return false;
	}

	if (!m_databaseEngineCompPtr->FinishTransaction()){
		change = imtauth::ContractAudienceChange();

		return false;
	}

	RefreshStatistics(change.addedCount);

	return true;
}


bool CContractAudienceComp::RemoveUsers(const QByteArray& contractId, const QByteArrayList& userIds, imtauth::ContractAudienceChange& change)
{
	change = imtauth::ContractAudienceChange();
	if (contractId.isEmpty() || !EnsureTable()){
		return false;
	}

	const QByteArrayList ids = imtbase::UniqueIds(userIds);
	if (ids.isEmpty()){
		return true;
	}

	const QString audience = imtdb::QuoteIdentifier(*m_audienceTableNameAttrPtr);
	const QString contract = imtdb::SqlLiteral(QString::fromUtf8(contractId));
	const QString now = imtdb::SqlTimeLiteral(QDateTime::currentDateTimeUtc());

	QMutexLocker locker(&m_changeMutex);

	if (!m_databaseEngineCompPtr->BeginTransaction()){
		return false;
	}

	for (const QByteArrayList& portion : SplitIds(ids)){
		QSet<QByteArray> listedIds;
		if (!SelectIds(QStringLiteral(R"(SELECT "UserId" FROM %1 WHERE "ContractId" = %2 AND "RemovedAt" IS NULL AND "UserId" IN (%3))")
										.arg(audience, contract, imtdb::SqlValueList(portion)), listedIds)){
			m_databaseEngineCompPtr->CancelTransaction();
			change = imtauth::ContractAudienceChange();

			return false;
		}

		if (listedIds.isEmpty()){
			continue;
		}

		// The row stays as the history of the list
		const QByteArrayList removedIds(listedIds.begin(), listedIds.end());
		if (!Exec(QStringLiteral(R"(UPDATE %1 SET "RemovedAt" = %2 WHERE "ContractId" = %3 AND "RemovedAt" IS NULL AND "UserId" IN (%4))")
							.arg(audience, now, contract, imtdb::SqlValueList(removedIds)))){
			m_databaseEngineCompPtr->CancelTransaction();
			change = imtauth::ContractAudienceChange();

			return false;
		}

		change.removedCount += removedIds.size();
		for (const QByteArray& userId : portion){
			if (!listedIds.contains(userId)){
				continue;
			}

			if (change.userIds.size() < s_maxListedUsers){
				change.userIds.append(userId);
			}
			else{
				change.isTruncated = true;
			}
		}
	}

	// The users taken out lose what they gave under the contract: the servers see it by the revision
	if (change.removedCount > 0 && !Exec(CreateRevisionStatement(contractId))){
		m_databaseEngineCompPtr->CancelTransaction();
		change = imtauth::ContractAudienceChange();

		return false;
	}

	if (!m_databaseEngineCompPtr->FinishTransaction()){
		change = imtauth::ContractAudienceChange();

		return false;
	}

	return true;
}


bool CContractAudienceComp::RemoveAudience(const QByteArray& contractId)
{
	if (contractId.isEmpty() || !EnsureTable()){
		return false;
	}

	QMutexLocker locker(&m_changeMutex);

	if (!m_databaseEngineCompPtr->BeginTransaction()){
		return false;
	}

	const QString contract = imtdb::SqlLiteral(QString::fromUtf8(contractId));
	for (const QByteArray& tableName : {*m_audienceTableNameAttrPtr, *m_revisionsTableNameAttrPtr}){
		if (!Exec(QStringLiteral(R"(DELETE FROM %1 WHERE "ContractId" = %2)").arg(imtdb::QuoteIdentifier(tableName), contract))){
			m_databaseEngineCompPtr->CancelTransaction();

			return false;
		}
	}

	return m_databaseEngineCompPtr->FinishTransaction();
}


bool CContractAudienceComp::ListAudience(const imtauth::ContractAudienceListRequest& request, imtauth::ContractAudiencePage& page) const
{
	page = imtauth::ContractAudiencePage();
	if (request.contractId.isEmpty() || !EnsureTable()){
		return false;
	}

	// From the users along the index of their names, each looked up by the key of the list
	const QString userId = imtdb::UuidAsText(QStringLiteral(R"(u."DocumentId")"), IsPostgres());
	const QString rows = QStringLiteral(
				R"(SELECT %1 AS "UserId", %2 AS "UserName", a."Source" AS "Source", a."AddedAt" AS "AddedAt", )"
				R"(a."AddedByUserId" AS "AddedByUserId", a."AcceptanceRequired" AS "AcceptanceRequired", )"
				R"(CASE WHEN acc."Id" IS NULL THEN 0 WHEN acc."IsAccepted" = 1 THEN 1 ELSE 2 END AS "Answer", acc."AnsweredAt" AS "AnsweredAt", %3 AS "SortKey" )"
				R"(FROM %4 u )"
				R"(JOIN %5 a ON a."ContractId" = %6 AND a."UserId" = %1 AND a."RemovedAt" IS NULL )"
				R"(LEFT JOIN %7 acc ON acc."Id" = a."ContractId" || '.' || a."UserId" )"
				R"(WHERE u."State" = 'Active')")
				.arg(
							userId,
							imtauthdb::UserName(QStringLiteral("u"), IsPostgres()),
							imtauthdb::UserNameKey(QStringLiteral("u"), IsPostgres()),
							imtdb::QuoteIdentifier(*m_usersTableNameAttrPtr),
							imtdb::QuoteIdentifier(*m_audienceTableNameAttrPtr),
							imtdb::SqlLiteral(QString::fromUtf8(request.contractId)),
							imtdb::QuoteIdentifier(*m_acceptancesTableNameAttrPtr));

	QStringList conditions;
	const QString text = request.text.trimmed();
	if (!text.isEmpty()){
		conditions.append(imtdb::CreateContainsIgnoringCaseCondition(QStringLiteral(R"("UserName")"), text));
	}

	if (request.answer >= 0){
		conditions.append(QStringLiteral(R"("Answer" = )") + QString::number(request.answer));
	}

	const QString condition = conditions.isEmpty() ? QStringLiteral("1 = 1") : conditions.join(QStringLiteral(" AND "));

	// The counts of the whole list and of the selection in one pass, apart from the portion: a count in the portion makes it read every row
	QSqlError sqlError;
	QSqlQuery countQuery = m_databaseEngineCompPtr->ExecSqlQuery(
				QStringLiteral(
							R"(SELECT COUNT(*), COALESCE(SUM(CASE WHEN "Answer" = 1 THEN 1 ELSE 0 END), 0), )"
							R"(COALESCE(SUM(CASE WHEN "Answer" = 2 THEN 1 ELSE 0 END), 0), )"
							R"(COALESCE(SUM(CASE WHEN %1 THEN 1 ELSE 0 END), 0) FROM (%2) "AudienceRows")")
							.arg(condition, rows).toUtf8(),
				&sqlError,
				true);
	if (sqlError.type() != QSqlError::NoError || !countQuery.next()){
		SendErrorMessage(0, sqlError.text(), "Contract audience");

		return false;
	}

	page.audienceCount = countQuery.value(0).toInt();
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
	QSqlQuery selectQuery = m_databaseEngineCompPtr->ExecSqlQuery(
				QStringLiteral(
							R"(SELECT p.*, CASE WHEN p."Answer" = 0 THEN NULL ELSE %1 END AS "Comment" )"
							R"(FROM (SELECT * FROM (%2) "AudienceRows" WHERE %3 ORDER BY "SortKey", "UserId"%4) p )"
							R"(LEFT JOIN %5 pacc ON pacc."Id" = %6 || '.' || p."UserId" ORDER BY p."SortKey", p."UserId")")
							.arg(
										comment,
										rows,
										condition,
										imtdb::LimitOffsetClause(request.offset, request.count, IsPostgres()),
										imtdb::QuoteIdentifier(*m_acceptancesTableNameAttrPtr),
										imtdb::SqlLiteral(QString::fromUtf8(request.contractId))).toUtf8(),
				&sqlError,
				true);
	if (sqlError.type() != QSqlError::NoError){
		SendErrorMessage(0, sqlError.text(), "Contract audience");

		return false;
	}

	while (selectQuery.next()){
		const QSqlRecord record = selectQuery.record();

		imtauth::ContractAudienceEntry entry;
		entry.userId = imtdb::VariantToByteArray(record.value(QStringLiteral("UserId")));
		entry.userName = record.value(QStringLiteral("UserName")).toString();
		entry.source = imtauth::ContractAudienceEntry::Source(qBound(0, record.value(QStringLiteral("Source")).toInt(), int(imtauth::ContractAudienceEntry::S_USER_REQUEST)));
		entry.addedAt = imtdb::ReadUtcTime(record.value(QStringLiteral("AddedAt")));
		entry.addedByUserId = imtdb::VariantToByteArray(record.value(QStringLiteral("AddedByUserId")));
		const QVariant acceptance = record.value(QStringLiteral("AcceptanceRequired"));
		entry.acceptanceRequired = acceptance.isNull() ? -1 : (acceptance.toInt() != 0 ? 1 : 0);
		entry.answer = imtauth::ContractAudienceEntry::Answer(qBound(0, record.value(QStringLiteral("Answer")).toInt(), int(imtauth::ContractAudienceEntry::A_DECLINED)));
		entry.answeredAt = imtdb::ReadUtcTime(record.value(QStringLiteral("AnsweredAt")));
		entry.comment = record.value(QStringLiteral("Comment")).toString();
		page.entries.append(entry);
	}

	return true;
}


bool CContractAudienceComp::ListCandidates(const imtauth::ContractAudienceCandidateRequest& request, imtauth::ContractAudienceCandidatePage& page) const
{
	page = imtauth::ContractAudienceCandidatePage();
	if (request.tenantId.isEmpty() || request.contractId.isEmpty() || !EnsureTable()){
		return false;
	}

	// From the users along the index of their names; the lists of the organization and the users already added are hashed once each
	const QString userId = imtdb::UuidAsText(QStringLiteral(R"(u."DocumentId")"), IsPostgres());
	QString memberJoin;
	const QString isMember = CreateMemberCondition(request.tenantId, memberJoin);
	QString rows = QStringLiteral(
				R"(SELECT %1 AS "UserId", %2 AS "UserName", CASE WHEN %3 THEN 1 ELSE 0 END AS "IsMember", %4 AS "SortKey" )"
				R"(FROM %5 u%12 )"
				R"(WHERE u."State" = 'Active' )"
				R"(AND (%1 IN (SELECT cb."EntityId" FROM %6 cb WHERE cb."TenantId" = %7 AND cb."EntityType" = %8) )"
				R"(OR %1 IN (SELECT uc."UserId" FROM %9 uc WHERE uc."TenantId" = %7) OR %3) )"
				R"(AND %1 NOT IN (SELECT a."UserId" FROM %10 a WHERE a."ContractId" = %11 AND a."RemovedAt" IS NULL))")
				.arg(
							userId,
							imtauthdb::UserName(QStringLiteral("u"), IsPostgres()),
							isMember,
							imtauthdb::UserNameKey(QStringLiteral("u"), IsPostgres()),
							imtdb::QuoteIdentifier(*m_usersTableNameAttrPtr),
							imtdb::QuoteIdentifier(*m_bindingsTableNameAttrPtr),
							imtdb::SqlLiteral(QString::fromUtf8(request.tenantId)),
							imtdb::SqlLiteral(QString::fromUtf8(*m_creatorBindingEntityTypeAttrPtr)),
							imtdb::QuoteIdentifier(*m_connectionsTableNameAttrPtr))
				.arg(
							imtdb::QuoteIdentifier(*m_audienceTableNameAttrPtr),
							imtdb::SqlLiteral(QString::fromUtf8(request.contractId)),
							memberJoin);

	const QString text = request.text.trimmed();
	const QString condition = text.isEmpty()
				? QStringLiteral("1 = 1")
				: imtdb::CreateContainsIgnoringCaseCondition(QStringLiteral(R"("UserName")"), text);

	QSqlError sqlError;
	QSqlQuery countQuery = m_databaseEngineCompPtr->ExecSqlQuery(
				QStringLiteral(R"(SELECT COUNT(*) FROM (%1) "CandidateRows" WHERE %2)").arg(rows, condition).toUtf8(),
				&sqlError,
				true);
	if (sqlError.type() != QSqlError::NoError || !countQuery.next()){
		SendErrorMessage(0, sqlError.text(), "Contract audience");

		return false;
	}

	page.totalCount = countQuery.value(0).toInt();
	if (request.count == 0 || qMax(0, request.offset) >= page.totalCount){
		return true;
	}

	// A few candidates among many users are sorted alone: along the index of the names they would be looked for among all users
	const QString portion = page.totalCount <= s_sortedCandidateCount
				? QStringLiteral(R"(WITH "CandidateRows" AS MATERIALIZED (%1) SELECT * FROM "CandidateRows" WHERE %2)").arg(rows, condition)
				: QStringLiteral(R"(SELECT * FROM (%1) "CandidateRows" WHERE %2)").arg(rows, condition);
	QSqlQuery selectQuery = m_databaseEngineCompPtr->ExecSqlQuery(
				(portion + QStringLiteral(R"( ORDER BY "SortKey", "UserId")") + imtdb::LimitOffsetClause(request.offset, request.count, IsPostgres())).toUtf8(),
				&sqlError,
				true);
	if (sqlError.type() != QSqlError::NoError){
		SendErrorMessage(0, sqlError.text(), "Contract audience");

		return false;
	}

	while (selectQuery.next()){
		imtauth::ContractAudienceCandidate candidate;
		candidate.userId = imtdb::VariantToByteArray(selectQuery.value(0));
		candidate.userName = selectQuery.value(1).toString();
		candidate.isMember = selectQuery.value(2).toInt() != 0;
		page.candidates.append(candidate);
	}

	return true;
}


bool CContractAudienceComp::GetUserAudiences(const QByteArray& userId, imtauth::UserAudienceEntries& entries) const
{
	entries.clear();
	if (userId.isEmpty() || !EnsureTable()){
		return false;
	}

	QSqlError sqlError;
	QSqlQuery query = m_databaseEngineCompPtr->ExecSqlQuery(
				QStringLiteral(R"(SELECT "ContractId", "AcceptanceRequired" FROM %1 WHERE "UserId" = %2 AND "RemovedAt" IS NULL ORDER BY "ContractId")")
							.arg(imtdb::QuoteIdentifier(*m_audienceTableNameAttrPtr), imtdb::SqlLiteral(QString::fromUtf8(userId))).toUtf8(),
				&sqlError,
				true);
	if (sqlError.type() != QSqlError::NoError){
		SendErrorMessage(0, sqlError.text(), "Contract audience");

		return false;
	}

	while (query.next()){
		imtauth::UserAudienceEntry entry;
		entry.contractId = imtdb::VariantToByteArray(query.value(0));
		entry.acceptanceRequired = query.value(1).isNull() ? -1 : (query.value(1).toInt() != 0 ? 1 : 0);
		entries.append(entry);
	}

	return true;
}


bool CContractAudienceComp::FindEntry(const QByteArray& contractId, const QByteArray& userId, bool& isFound, int& acceptanceRequired) const
{
	isFound = false;
	acceptanceRequired = -1;
	if (contractId.isEmpty() || userId.isEmpty() || !EnsureTable()){
		return false;
	}

	QSqlError sqlError;
	QSqlQuery query = m_databaseEngineCompPtr->ExecSqlQuery(
				QStringLiteral(R"(SELECT "AcceptanceRequired" FROM %1 WHERE "ContractId" = %2 AND "UserId" = %3 AND "RemovedAt" IS NULL)")
							.arg(
										imtdb::QuoteIdentifier(*m_audienceTableNameAttrPtr),
										imtdb::SqlLiteral(QString::fromUtf8(contractId)),
										imtdb::SqlLiteral(QString::fromUtf8(userId))).toUtf8(),
				&sqlError,
				true);
	if (sqlError.type() != QSqlError::NoError){
		SendErrorMessage(0, sqlError.text(), "Contract audience");

		return false;
	}

	if (query.next()){
		isFound = true;
		acceptanceRequired = query.value(0).isNull() ? -1 : (query.value(0).toInt() != 0 ? 1 : 0);
	}

	return true;
}


bool CContractAudienceComp::FilterAudience(const QByteArray& contractId, const QByteArrayList& userIds, QByteArrayList& audienceUserIds) const
{
	// The result may be the list asked about
	const QByteArrayList askedIds = imtbase::UniqueIds(userIds);
	audienceUserIds.clear();
	if (contractId.isEmpty() || !EnsureTable()){
		return false;
	}

	for (const QByteArrayList& portion : SplitIds(askedIds)){
		QSet<QByteArray> listedIds;
		if (!SelectIds(QStringLiteral(R"(SELECT "UserId" FROM %1 WHERE "ContractId" = %2 AND "RemovedAt" IS NULL AND "UserId" IN (%3))")
										.arg(imtdb::QuoteIdentifier(*m_audienceTableNameAttrPtr), imtdb::SqlLiteral(QString::fromUtf8(contractId)), imtdb::SqlValueList(portion)), listedIds)){
			audienceUserIds.clear();

			return false;
		}

		for (const QByteArray& userId : portion){
			if (listedIds.contains(userId)){
				audienceUserIds.append(userId);
			}
		}
	}

	return true;
}


bool CContractAudienceComp::GetUnansweredUserIds(
			const QByteArray& contractId,
			bool isAcceptanceRequired,
			bool isAsked,
			const QByteArray& afterUserId,
			int count,
			QByteArrayList& userIds) const
{
	// The last page is often given as the start of the next one
	const QByteArray afterId = afterUserId;
	userIds.clear();
	if (contractId.isEmpty() || count <= 0 || !EnsureTable()){
		return false;
	}

	QSqlError sqlError;
	QSqlQuery query = m_databaseEngineCompPtr->ExecSqlQuery(
				QStringLiteral(
							R"(SELECT a."UserId" FROM %1 a )"
							R"(JOIN %2 u ON u."DocumentId" = %3 AND u."State" = 'Active' )"
							R"(WHERE a."ContractId" = %4 AND a."RemovedAt" IS NULL AND a."UserId" > %5 )"
							R"(AND COALESCE(a."AcceptanceRequired", %8) %9 0 )"
							R"(AND NOT EXISTS (SELECT 1 FROM %6 acc WHERE acc."Id" = a."ContractId" || '.' || a."UserId") )"
							R"(ORDER BY a."UserId" LIMIT %7)")
							.arg(
										imtdb::QuoteIdentifier(*m_audienceTableNameAttrPtr),
										imtdb::QuoteIdentifier(*m_usersTableNameAttrPtr),
										imtdb::TextAsUuid(QStringLiteral(R"(a."UserId")"), IsPostgres()),
										imtdb::SqlLiteral(QString::fromUtf8(contractId)),
										imtdb::SqlLiteral(QString::fromUtf8(afterId)),
										imtdb::QuoteIdentifier(*m_acceptancesTableNameAttrPtr),
										QString::number(count),
										QString::number(isAcceptanceRequired ? 1 : 0),
										isAsked ? QStringLiteral("<>") : QStringLiteral("=")).toUtf8(),
				&sqlError,
				true);
	if (sqlError.type() != QSqlError::NoError){
		SendErrorMessage(0, sqlError.text(), "Contract audience");

		return false;
	}

	while (query.next()){
		userIds.append(imtdb::VariantToByteArray(query.value(0)));
	}

	return true;
}


bool CContractAudienceComp::FilterBoundAudience(
			const QByteArray& contractId,
			bool isAcceptanceRequired,
			const QByteArrayList& userIds,
			QByteArrayList& boundUserIds) const
{
	// The result may be the list asked about
	const QByteArrayList askedIds = imtbase::UniqueIds(userIds);
	boundUserIds.clear();
	if (contractId.isEmpty() || !EnsureTable()){
		return false;
	}

	// Bound: listed now, and accepted, or need not answer and did not refuse
	const QString contract = imtdb::SqlLiteral(QString::fromUtf8(contractId));
	for (const QByteArrayList& portion : SplitIds(askedIds)){
		QSet<QByteArray> boundIds;
		const QString query = QStringLiteral(
					R"(SELECT a."UserId" FROM %1 a LEFT JOIN %2 acc ON acc."Id" = a."ContractId" || '.' || a."UserId" )"
					R"(WHERE a."ContractId" = %3 AND a."RemovedAt" IS NULL AND a."UserId" IN (%4) )"
					R"(AND (acc."IsAccepted" = 1 OR (COALESCE(a."AcceptanceRequired", %5) = 0 AND acc."Id" IS NULL)))")
					.arg(
								imtdb::QuoteIdentifier(*m_audienceTableNameAttrPtr),
								imtdb::QuoteIdentifier(*m_acceptancesTableNameAttrPtr),
								contract,
								imtdb::SqlValueList(portion),
								QString::number(isAcceptanceRequired ? 1 : 0));
		if (!SelectIds(query, boundIds)){
			boundUserIds.clear();

			return false;
		}

		for (const QByteArray& userId : portion){
			if (boundIds.contains(userId)){
				boundUserIds.append(userId);
			}
		}
	}

	return true;
}


bool CContractAudienceComp::GetAudienceRevisions(const QByteArrayList& contractIds, QHash<QByteArray, qint64>& revisions) const
{
	revisions.clear();
	if (!EnsureTable()){
		return false;
	}

	const QByteArrayList ids = imtbase::UniqueIds(contractIds);
	for (const QByteArray& contractId : ids){
		revisions.insert(contractId, 0);
	}

	for (const QByteArrayList& portion : SplitIds(ids)){
		QSqlError sqlError;
		QSqlQuery query = m_databaseEngineCompPtr->ExecSqlQuery(
					QStringLiteral(R"(SELECT "ContractId", "Revision" FROM %1 WHERE "ContractId" IN (%2))")
								.arg(imtdb::QuoteIdentifier(*m_revisionsTableNameAttrPtr), imtdb::SqlValueList(portion)).toUtf8(),
					&sqlError,
					true);
		if (sqlError.type() != QSqlError::NoError){
			SendErrorMessage(0, sqlError.text(), "Contract audience");
			revisions.clear();

			return false;
		}

		while (query.next()){
			revisions.insert(imtdb::VariantToByteArray(query.value(0)), query.value(1).toLongLong());
		}
	}

	return true;
}


bool CContractAudienceComp::TouchAudience(const QByteArray& contractId)
{
	if (contractId.isEmpty() || !EnsureTable()){
		return false;
	}

	return Exec(CreateRevisionStatement(contractId));
}


// private methods

QString CContractAudienceComp::CreateRevisionStatement(const QByteArray& contractId) const
{
	const QString revisions = imtdb::QuoteIdentifier(*m_revisionsTableNameAttrPtr);

	return QStringLiteral(R"(INSERT INTO %1 ("ContractId", "Revision") VALUES (%2, 1) ON CONFLICT ("ContractId") DO UPDATE SET "Revision" = %1."Revision" + 1)")
				.arg(revisions, imtdb::SqlLiteral(QString::fromUtf8(contractId)));
}


bool CContractAudienceComp::EnsureTable() const
{
	if (!m_databaseEngineCompPtr.IsValid()){
		return false;
	}

	QMutexLocker locker(&m_tableMutex);
	if (m_isTableReady){
		return true;
	}

	// The users connected to an organization may be added: their table is read even before anyone connects
	const QByteArray driverId = m_databaseEngineCompPtr->GetDatabaseDriverId();
	const QStringList statements = GetTableStatements(QString::fromUtf8(*m_audienceTableNameAttrPtr), driverId)
				+ GetRevisionTableStatements(QString::fromUtf8(*m_revisionsTableNameAttrPtr))
				+ CUserTenantConnectionsComp::GetConnectionsTableStatements(QString::fromUtf8(*m_connectionsTableNameAttrPtr), driverId);
	for (const QString& statement : statements){
		if (!Exec(statement)){
			return false;
		}
	}

	if (!IsPostgres() && !RemoveOrphanedAudiences()){
		return false;
	}

	m_isTableReady = true;

	return true;
}


bool CContractAudienceComp::RemoveOrphanedAudiences() const
{
	// The contracts make their table by themselves: without it nothing tells which contracts are gone
	QSqlError sqlError;
	QSqlQuery query = m_databaseEngineCompPtr->ExecSqlQuery(
				QStringLiteral("SELECT 1 FROM sqlite_master WHERE type = 'table' AND name = %1").arg(imtdb::SqlLiteral(QString::fromUtf8(*m_contractsTableNameAttrPtr))).toUtf8(),
				&sqlError);
	if (sqlError.type() != QSqlError::NoError){
		SendErrorMessage(0, sqlError.text(), "Contract audience");

		return false;
	}

	if (!query.next()){
		return true;
	}

	query.finish();

	const QString contracts = imtdb::QuoteIdentifier(*m_contractsTableNameAttrPtr);
	for (const QByteArray& tableName : {*m_audienceTableNameAttrPtr, *m_revisionsTableNameAttrPtr}){
		const QString table = imtdb::QuoteIdentifier(tableName);
		if (!Exec(QStringLiteral(R"(DELETE FROM %1 WHERE NOT EXISTS (SELECT 1 FROM %2 WHERE %2."Id" = %1."ContractId"))").arg(table, contracts))){
			return false;
		}
	}

	return true;
}


bool CContractAudienceComp::SelectEligible(const QByteArray& tenantId, const QByteArrayList& userIds, QSet<QByteArray>& eligibleIds) const
{
	eligibleIds.clear();
	if (userIds.isEmpty()){
		return true;
	}

	return SelectIds(QStringLiteral(
				R"(SELECT %3 FROM (%1) e JOIN %2 u ON u."DocumentId" = e."UserId" AND u."State" = 'Active')")
				.arg(
							CreateEligibleQuery(tenantId, &userIds),
							imtdb::QuoteIdentifier(*m_usersTableNameAttrPtr),
							imtdb::UuidAsText(QStringLiteral(R"(e."UserId")"), IsPostgres())),
				eligibleIds);
}


bool CContractAudienceComp::ResolveIdentifiers(const QStringList& identifiers, QHash<QString, QByteArray>& userIds) const
{
	userIds.clear();

	QHash<QString, QStringList> identifiersByLoginKey;
	QHash<QString, QStringList> identifiersByMailKey;
	for (const QString& identifier : identifiers){
		const QString trimmed = identifier.trimmed();
		if (trimmed.isEmpty()){
			continue;
		}

		identifiersByLoginKey[imtauth::UserIdentifiers::CreateIdentifierKey(trimmed.toUtf8())].append(trimmed);
		if (trimmed.contains(QLatin1Char('@'))){
			const QString mailKey = imtauth::UserIdentifiers::CreateMailKey(trimmed);
			if (!mailKey.isEmpty()){
				identifiersByMailKey[mailKey].append(trimmed);
			}
		}
	}

	// An identifier more than one user has is no user: an e-mail is not unique
	QHash<QString, QSet<QByteArray>> matches;
	auto resolve = [&](const QHash<QString, QStringList>& identifiersByKey, const QString& keyColumn) -> bool {
		const QStringList keys = identifiersByKey.keys();
		for (int i = 0; i < keys.size(); i += s_idPortionSize){
			QByteArrayList portion;
			for (const QString& key : keys.mid(i, s_idPortionSize)){
				portion.append(key.toUtf8());
			}

			QSqlError sqlError;
			QSqlQuery query = m_databaseEngineCompPtr->ExecSqlQuery(
						QStringLiteral(R"(SELECT %1, "%2" FROM %3 WHERE "State" = 'Active' AND "%2" IN (%4))")
									.arg(imtdb::UuidAsText(QStringLiteral(R"("DocumentId")"), IsPostgres()), keyColumn, imtdb::QuoteIdentifier(*m_usersTableNameAttrPtr), imtdb::SqlValueList(portion)).toUtf8(),
						&sqlError,
						true);
			if (sqlError.type() != QSqlError::NoError){
				SendErrorMessage(0, sqlError.text(), "Contract audience");

				return false;
			}

			while (query.next()){
				const QByteArray userId = imtdb::VariantToByteArray(query.value(0));
				for (const QString& identifier : identifiersByKey.value(query.value(1).toString())){
					matches[identifier].insert(userId);
				}
			}
		}

		return true;
	};

	if (!resolve(identifiersByLoginKey, QString::fromUtf8(imtauth::UserIdentifiers::s_loginKeyColumn))
				|| !resolve(identifiersByMailKey, QString::fromUtf8(imtauth::UserIdentifiers::s_mailKeyColumn))){
		return false;
	}

	for (auto iter = matches.cbegin(); iter != matches.cend(); ++iter){
		if (iter.value().size() == 1){
			userIds.insert(iter.key(), *iter.value().cbegin());
		}
	}

	return true;
}


QString CContractAudienceComp::CreateEligibleQuery(const QByteArray& tenantId, const QByteArrayList* userIdsPtr) const
{
	const QString tenant = imtdb::SqlLiteral(QString::fromUtf8(tenantId));

	// The chosen users are found by the stored ID in each table, along its index
	const QString ids = (userIdsPtr == nullptr) ? QString() : (userIdsPtr->isEmpty() ? QStringLiteral("NULL") : imtdb::SqlValueList(*userIdsPtr));
	auto chosen = [&ids](const QString& column) -> QString {
		return ids.isEmpty() ? QString() : QStringLiteral(" AND %1 IN (%2)").arg(column, ids);
	};

	// The memberships keep a UUID in PostgreSQL: compared as one, without a cast of the column; a text that is no UUID is no member
	QString memberIds = ids;
	if (userIdsPtr != nullptr && IsPostgres()){
		QByteArrayList uuids;
		for (const QByteArray& userId : *userIdsPtr){
			if (imtbase::isValidUuid(userId)){
				uuids.append(userId);
			}
		}

		memberIds = uuids.isEmpty() ? QStringLiteral("NULL") : imtdb::SqlValueList(uuids);
	}

	// The users the organization created and the ones connected to it, by the key of the users: the members need no cast then
	QString retVal = QStringLiteral(
				R"(SELECT %5 AS "UserId", 0 AS "IsMember" FROM %1 cb WHERE cb."TenantId" = %2 AND cb."EntityType" = %3%7)"
				R"( UNION ALL SELECT %6, 0 FROM %4 uc WHERE uc."TenantId" = %2%8)")
				.arg(
							imtdb::QuoteIdentifier(*m_bindingsTableNameAttrPtr),
							tenant,
							imtdb::SqlLiteral(QString::fromUtf8(*m_creatorBindingEntityTypeAttrPtr)),
							imtdb::QuoteIdentifier(*m_connectionsTableNameAttrPtr),
							imtdb::TextAsUuid(QStringLiteral(R"(cb."EntityId")"), IsPostgres()),
							imtdb::TextAsUuid(QStringLiteral(R"(uc."UserId")"), IsPostgres()),
							chosen(QStringLiteral(R"(cb."EntityId")")),
							chosen(QStringLiteral(R"(uc."UserId")")));

	// The IDs of the organizations are UUIDs in PostgreSQL: another one has no members there
	if (IsPostgres() && !imtbase::isValidUuid(tenantId)){
		return retVal;
	}

	// Its active members and its owner, who is a member even without a membership
	retVal += QStringLiteral(
				R"( UNION ALL SELECT m."UserId", 1 FROM %1 m WHERE m."TenantId" = %2 AND m."IsActive" = TRUE%6)"
				R"( UNION ALL SELECT %3, 1 FROM %4 t WHERE t."Id" = %2 AND t."OwnerId" IS NOT NULL AND %5 <> ''%7)")
				.arg(
							imtdb::QuoteIdentifier(*m_membershipsTableNameAttrPtr),
							tenant,
							imtdb::TextAsUuid(imtdb::UuidAsText(QStringLiteral(R"(t."OwnerId")"), IsPostgres()), IsPostgres()),
							imtdb::QuoteIdentifier(*m_tenantsTableNameAttrPtr),
							imtdb::UuidAsText(QStringLiteral(R"(t."OwnerId")"), IsPostgres()),
							(userIdsPtr != nullptr) ? QStringLiteral(R"( AND m."UserId" IN (%1))").arg(memberIds) : QString(),
							chosen(imtdb::UuidAsText(QStringLiteral(R"(t."OwnerId")"), IsPostgres())));

	return retVal;
}


QString CContractAudienceComp::CreateMemberCondition(const QByteArray& tenantId, QString& memberJoin) const
{
	// The IDs of the organizations are UUIDs in PostgreSQL: another one has no members there
	memberJoin.clear();
	if (IsPostgres() && !imtbase::isValidUuid(tenantId)){
		return QStringLiteral("1 = 0");
	}

	// Its active members, joined once, and its owner, who is a member even without a membership
	const QString tenant = imtdb::SqlLiteral(QString::fromUtf8(tenantId));
	memberJoin = QStringLiteral(R"( LEFT JOIN %1 m ON m."TenantId" = %2 AND m."IsActive" = TRUE AND m."UserId" = u."DocumentId")")
				.arg(imtdb::QuoteIdentifier(*m_membershipsTableNameAttrPtr), tenant);

	return QStringLiteral(R"((m."UserId" IS NOT NULL OR %1 IN (SELECT %2 FROM %3 t WHERE t."Id" = %4 AND t."OwnerId" IS NOT NULL)))")
				.arg(
							imtdb::UuidAsText(QStringLiteral(R"(u."DocumentId")"), IsPostgres()),
							imtdb::UuidAsText(QStringLiteral(R"(t."OwnerId")"), IsPostgres()),
							imtdb::QuoteIdentifier(*m_tenantsTableNameAttrPtr),
							tenant);
}


bool CContractAudienceComp::SelectIds(const QString& query, QSet<QByteArray>& ids) const
{
	ids.clear();

	QSqlError sqlError;
	QSqlQuery sqlQuery = m_databaseEngineCompPtr->ExecSqlQuery(query.toUtf8(), &sqlError, true);
	if (sqlError.type() != QSqlError::NoError){
		SendErrorMessage(0, sqlError.text(), "Contract audience");

		return false;
	}

	while (sqlQuery.next()){
		ids.insert(imtdb::VariantToByteArray(sqlQuery.value(0)));
	}

	return true;
}


bool CContractAudienceComp::Exec(const QString& statement, int* affectedRowsPtr) const
{
	QSqlError sqlError;
	QSqlQuery query = m_databaseEngineCompPtr->ExecSqlQuery(statement.toUtf8(), &sqlError);
	if (sqlError.type() != QSqlError::NoError){
		SendErrorMessage(0, sqlError.text(), "Contract audience");

		return false;
	}

	if (affectedRowsPtr != nullptr){
		*affectedRowsPtr = qMax(0, query.numRowsAffected());
	}

	return true;
}


void CContractAudienceComp::RefreshStatistics(int addedCount) const
{
	if (addedCount >= s_analyzedAddedCount && !Exec(QStringLiteral("ANALYZE ") + imtdb::QuoteIdentifier(*m_audienceTableNameAttrPtr))){
		SendWarningMessage(0, QStringLiteral("The statistics of the lists of the contracts could not be read again"), "Contract audience");
	}
}


bool CContractAudienceComp::IsPostgres() const
{
	return m_databaseEngineCompPtr->GetDatabaseDriverId() == QByteArrayLiteral("QPSQL");
}


} // namespace imtauthdb


