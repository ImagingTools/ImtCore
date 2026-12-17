// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauthdb/CUserTenantConnectionsComp.h>


// Qt includes
#include <QtCore/QUuid>
#include <QtSql/QSqlError>
#include <QtSql/QSqlQuery>
#include <QtSql/QSqlRecord>

// ImtCore includes
#include <imtauth/UserIdentifiers.h>
#include <imtauthdb/AuthSql.h>
#include <imtdb/imtdb.h>


namespace imtauthdb
{


using namespace authsql;


namespace
{


/**
	The key of the identifier an invitation found no single user by: the same one is not sent twice while pending, and
	the user who has it later takes the invitation. The key of a login and of an e-mail of the users.
*/
QString IdentifierKey(const QString& identifier)
{
	return imtauth::UserIdentifiers::CreateIdentifierKey(identifier.trimmed().toUtf8());
}


imtauth::UserConnectionRequest ReadRequest(const QSqlRecord& record)
{
	imtauth::UserConnectionRequest retVal;
	retVal.requestId = imtdb::VariantToByteArray(record.value(QStringLiteral("Id")));
	retVal.tenantId = imtdb::VariantToByteArray(record.value(QStringLiteral("TenantId")));
	retVal.tenantName = record.value(QStringLiteral("TenantName")).toString();
	retVal.userId = imtdb::VariantToByteArray(record.value(QStringLiteral("UserId")));
	retVal.userName = record.value(QStringLiteral("UserName")).toString();
	retVal.identifier = record.value(QStringLiteral("Identifier")).toString();
	retVal.direction = imtauth::UserConnectionRequest::Direction(record.value(QStringLiteral("Direction")).toInt());
	retVal.channel = imtauth::UserConnection::Channel(record.value(QStringLiteral("Channel")).toInt());
	retVal.message = record.value(QStringLiteral("Message")).toString();
	retVal.status = imtauth::UserConnectionRequest::Status(record.value(QStringLiteral("Status")).toInt());
	retVal.createdAt = ReadTime(record.value(QStringLiteral("CreatedAt")));
	retVal.createdByUserId = imtdb::VariantToByteArray(record.value(QStringLiteral("CreatedByUserId")));
	retVal.respondedAt = ReadTime(record.value(QStringLiteral("RespondedAt")));
	retVal.respondedByUserId = imtdb::VariantToByteArray(record.value(QStringLiteral("RespondedByUserId")));

	return retVal;
}


} // anonymous namespace


QStringList CUserTenantConnectionsComp::GetTableStatements(const QString& connectionsTableName, const QString& requestsTableName, const QByteArray& driverId)
{
	return GetConnectionsTableStatements(connectionsTableName, driverId) + GetRequestsTableStatements(requestsTableName, driverId);
}


QStringList CUserTenantConnectionsComp::GetConnectionsTableStatements(const QString& connectionsTableName, const QByteArray& driverId)
{
	const QString timeType = driverId == QByteArrayLiteral("QSQLITE") ? QStringLiteral("TEXT") : QStringLiteral("TIMESTAMP");

	return {
		QStringLiteral(
					R"(CREATE TABLE IF NOT EXISTS "%1" ()"
					R"("TenantId" TEXT NOT NULL, "UserId" TEXT NOT NULL, "Channel" INTEGER NOT NULL DEFAULT 0, )"
					R"("ConnectedAt" %2, "ConnectedByUserId" TEXT, PRIMARY KEY ("TenantId", "UserId")))").arg(connectionsTableName, timeType),
		// The organizations of a user
		QStringLiteral(R"(CREATE INDEX IF NOT EXISTS "Idx%1UserId" ON "%1" ("UserId"))").arg(connectionsTableName)};
}


QStringList CUserTenantConnectionsComp::GetRequestsTableStatements(const QString& requestsTableName, const QByteArray& driverId)
{
	const bool isPostgres = driverId == QByteArrayLiteral("QPSQL");
	const bool isSqlite = driverId == QByteArrayLiteral("QSQLITE");
	const QString timeType = isSqlite ? QStringLiteral("TEXT") : QStringLiteral("TIMESTAMP");

	QStringList retVal = {
		QStringLiteral(
					R"(CREATE TABLE IF NOT EXISTS "%1" ()"
					R"("Id" TEXT PRIMARY KEY, "TenantId" TEXT NOT NULL, "UserId" TEXT NOT NULL DEFAULT '', )"
					R"("Identifier" TEXT, "IdentifierKey" TEXT NOT NULL DEFAULT '', "Direction" INTEGER NOT NULL, "Channel" INTEGER NOT NULL, )"
					R"("Message" TEXT, "Status" INTEGER NOT NULL DEFAULT 0, "CreatedAt" %2, "CreatedByUserId" TEXT, )"
					R"("RespondedAt" %2, "RespondedByUserId" TEXT))").arg(requestsTableName, timeType),
		// The requests of an organization and of a user, the pending ones first by the time
		QStringLiteral(R"(CREATE INDEX IF NOT EXISTS "Idx%1TenantStatus" ON "%1" ("TenantId", "Status", "CreatedAt"))").arg(requestsTableName),
		QStringLiteral(R"(CREATE INDEX IF NOT EXISTS "Idx%1UserStatus" ON "%1" ("UserId", "Status", "CreatedAt"))").arg(requestsTableName)};

	if (isPostgres || isSqlite){
		// One pending request between a user and an organization, in either direction
		retVal.append(QStringLiteral(
					R"(CREATE UNIQUE INDEX IF NOT EXISTS "Uq%1Pending" ON "%1" ("TenantId", "UserId", "IdentifierKey") WHERE "Status" = 0)")
					.arg(requestsTableName));
	}

	return retVal;
}


// reimplemented (imtauth::IUserTenantConnections)

bool CUserTenantConnectionsComp::AddRequest(imtauth::UserConnectionRequest& request, bool& isDuplicate)
{
	isDuplicate = false;
	if (request.tenantId.isEmpty() || (request.userId.isEmpty() && request.identifier.trimmed().isEmpty()) || !EnsureTables()){
		return false;
	}

	const QString requests = Table(*m_requestsTableNameAttrPtr);
	const QString identifierKey = request.userId.isEmpty() ? IdentifierKey(request.identifier) : QString();

	QMutexLocker locker(&m_changeMutex);

	QSqlError sqlError;
	QSqlQuery pendingQuery = m_databaseEngineCompPtr->ExecSqlQuery(
				QStringLiteral(R"(SELECT COUNT(*) FROM %1 WHERE "TenantId" = %2 AND "UserId" = %3 AND "IdentifierKey" = %4 AND "Status" = 0)")
							.arg(requests, Literal(request.tenantId), Literal(request.userId), imtdb::SqlLiteral(identifierKey)).toUtf8(),
				&sqlError,
				true);
	if (sqlError.type() != QSqlError::NoError || !pendingQuery.next()){
		SendErrorMessage(0, sqlError.text(), "User connections");

		return false;
	}

	if (pendingQuery.value(0).toInt() > 0){
		isDuplicate = true;

		return true;
	}

	request.requestId = QUuid::createUuid().toByteArray(QUuid::WithoutBraces);
	request.status = imtauth::UserConnectionRequest::S_PENDING;
	request.createdAt = QDateTime::currentDateTimeUtc();
	request.respondedAt = QDateTime();
	request.respondedByUserId.clear();

	// The values are joined, not put by arg(): a second arg() would read a "%1" a message has as a place for a value
	const QStringList values = {
		Literal(request.requestId),
		Literal(request.tenantId),
		Literal(request.userId),
		imtdb::SqlLiteral(request.identifier.trimmed()),
		imtdb::SqlLiteral(identifierKey),
		QString::number(int(request.direction)),
		QString::number(int(request.channel)),
		imtdb::SqlLiteral(request.message),
		QStringLiteral("0"),
		TimeLiteral(request.createdAt),
		Literal(request.createdByUserId)};

	return Exec(QStringLiteral(
				R"(INSERT INTO %1 ("Id", "TenantId", "UserId", "Identifier", "IdentifierKey", "Direction", "Channel", "Message", "Status", "CreatedAt", "CreatedByUserId") VALUES ()")
				.arg(requests) + values.join(QStringLiteral(", ")) + QStringLiteral(")"));
}


bool CUserTenantConnectionsComp::GetRequest(const QByteArray& requestId, imtauth::UserConnectionRequest& request, bool& isFound) const
{
	request = imtauth::UserConnectionRequest();
	isFound = false;
	if (!EnsureTables()){
		return false;
	}

	if (requestId.isEmpty()){
		return true;
	}

	QSqlError sqlError;
	QSqlQuery query = m_databaseEngineCompPtr->ExecSqlQuery(
				QStringLiteral(
							R"(SELECT r.*, %1 AS "UserName", %2 AS "TenantName" FROM %3 r )"
							R"(LEFT JOIN %4 u ON u."DocumentId" = %5 AND u."State" = 'Active' )"
							R"(LEFT JOIN %6 t ON t."Id" = %7 WHERE r."Id" = %8)")
							.arg(
										UserName(QStringLiteral("u"), QStringLiteral(R"(r."UserId")")),
										TenantName(QStringLiteral("t"), QStringLiteral(R"(r."TenantId")")),
										Table(*m_requestsTableNameAttrPtr),
										Table(*m_usersTableNameAttrPtr),
										AsUuid(QStringLiteral(R"(r."UserId")"), IsPostgres()),
										Table(*m_tenantsTableNameAttrPtr),
										AsUuid(QStringLiteral(R"(r."TenantId")"), IsPostgres()),
										Literal(requestId))
							.toUtf8(),
				&sqlError,
				true);
	if (sqlError.type() != QSqlError::NoError){
		SendErrorMessage(0, sqlError.text(), "User connections");

		return false;
	}

	if (query.next()){
		request = ReadRequest(query.record());
		isFound = true;
	}

	return true;
}


bool CUserTenantConnectionsComp::CloseRequest(
			const QByteArray& requestId,
			imtauth::UserConnectionRequest::Status status,
			const QByteArray& respondedByUserId,
			bool& isClosed)
{
	isClosed = false;
	if (requestId.isEmpty() || status == imtauth::UserConnectionRequest::S_PENDING || !EnsureTables()){
		return false;
	}

	QMutexLocker locker(&m_changeMutex);

	imtauth::UserConnectionRequest request;
	bool isFound = false;
	if (!GetRequest(requestId, request, isFound)){
		return false;
	}

	if (!isFound || request.status != imtauth::UserConnectionRequest::S_PENDING){
		return true;
	}

	// An invitation that found no user is never approved
	const bool isConnecting = status == imtauth::UserConnectionRequest::S_APPROVED;
	if (isConnecting && request.userId.isEmpty()){
		return true;
	}

	if (!m_databaseEngineCompPtr->BeginTransaction()){
		return false;
	}

	const QDateTime now = QDateTime::currentDateTimeUtc();
	int closedCount = 0;
	bool isDone = Exec(QStringLiteral(
				R"(UPDATE %1 SET "Status" = %2, "RespondedAt" = %3, "RespondedByUserId" = %4 WHERE "Id" = %5 AND "Status" = 0)")
				.arg(
							Table(*m_requestsTableNameAttrPtr),
							QString::number(int(status)),
							TimeLiteral(now),
							Literal(respondedByUserId),
							Literal(requestId)),
				&closedCount);

	if (isDone && closedCount > 0 && isConnecting){
		bool isCreator = false;
		isDone = IsCreator(request.tenantId, request.userId, isCreator);
		if (isDone && !isCreator){
			isDone = Exec(QStringLiteral(
						R"(INSERT INTO %1 ("TenantId", "UserId", "Channel", "ConnectedAt", "ConnectedByUserId") VALUES (%2, %3, %4, %5, %6) )"
						R"(ON CONFLICT ("TenantId", "UserId") DO NOTHING)")
						.arg(
									Table(*m_connectionsTableNameAttrPtr),
									Literal(request.tenantId),
									Literal(request.userId),
									QString::number(int(request.channel)),
									TimeLiteral(now),
									Literal(respondedByUserId)));
		}
	}

	if (!isDone){
		m_databaseEngineCompPtr->CancelTransaction();

		return false;
	}

	if (!m_databaseEngineCompPtr->FinishTransaction()){
		return false;
	}

	isClosed = closedCount > 0;

	return true;
}


bool CUserTenantConnectionsComp::CountPendingRequests(
			const QByteArray& tenantId,
			const QByteArray& userId,
			imtauth::UserConnectionRequest::Direction direction,
			int& count) const
{
	count = 0;
	if ((tenantId.isEmpty() == userId.isEmpty()) || !EnsureTables()){
		return false;
	}

	if (tenantId.isEmpty() && !TakeInvitations(userId)){
		return false;
	}

	const QString side = tenantId.isEmpty()
				? QStringLiteral(R"("UserId" = %1)").arg(Literal(userId))
				: QStringLiteral(R"("TenantId" = %1)").arg(Literal(tenantId));

	QSqlError sqlError;
	QSqlQuery query = m_databaseEngineCompPtr->ExecSqlQuery(
				QStringLiteral(R"(SELECT COUNT(*) FROM %1 WHERE %2 AND "Status" = 0 AND "Direction" = %3)")
							.arg(Table(*m_requestsTableNameAttrPtr), side, QString::number(int(direction))).toUtf8(),
				&sqlError,
				true);
	if (sqlError.type() != QSqlError::NoError || !query.next()){
		SendErrorMessage(0, sqlError.text(), "User connections");

		return false;
	}

	count = query.value(0).toInt();

	return true;
}


bool CUserTenantConnectionsComp::ListRequests(const imtauth::UserConnectionRequestListRequest& request, imtauth::UserConnectionRequestPage& page) const
{
	page = imtauth::UserConnectionRequestPage();
	if ((request.tenantId.isEmpty() == request.userId.isEmpty()) || !EnsureTables()){
		return false;
	}

	const bool isOfTenant = !request.tenantId.isEmpty();
	if (!isOfTenant && !TakeInvitations(request.userId)){
		return false;
	}

	QStringList conditions = {isOfTenant
				? QStringLiteral(R"(r."TenantId" = %1)").arg(Literal(request.tenantId))
				: QStringLiteral(R"(r."UserId" = %1)").arg(Literal(request.userId))};
	if (request.direction >= 0){
		conditions.append(QStringLiteral(R"(r."Direction" = %1)").arg(request.direction));
	}

	if (request.status >= 0){
		conditions.append(QStringLiteral(R"(r."Status" = %1)").arg(request.status));
	}

	// The organization sees the identifier it invited by until the user accepts: who has it is not told
	const QString userName = QStringLiteral(R"(CASE WHEN r."Direction" = 1 AND r."Status" <> 1 THEN COALESCE(r."Identifier", '') ELSE %1 END)")
				.arg(UserName(QStringLiteral("u"), QStringLiteral(R"(r."UserId")")));
	const QString base = QStringLiteral(
				R"(SELECT r."Id" AS "Id", r."TenantId" AS "TenantId", r."UserId" AS "UserId", r."Identifier" AS "Identifier", )"
				R"(r."Direction" AS "Direction", r."Channel" AS "Channel", r."Message" AS "Message", r."Status" AS "Status", )"
				R"(r."CreatedAt" AS "CreatedAt", r."CreatedByUserId" AS "CreatedByUserId", r."RespondedAt" AS "RespondedAt", )"
				R"(r."RespondedByUserId" AS "RespondedByUserId", %1 AS "UserName", %2 AS "TenantName" FROM %3 r )"
				R"(LEFT JOIN %4 u ON u."DocumentId" = %5 AND u."State" = 'Active' )"
				R"(LEFT JOIN %6 t ON t."Id" = %7 WHERE %8)")
				.arg(
							userName,
							TenantName(QStringLiteral("t"), QStringLiteral(R"(r."TenantId")")),
							Table(*m_requestsTableNameAttrPtr),
							Table(*m_usersTableNameAttrPtr),
							AsUuid(QStringLiteral(R"(r."UserId")"), IsPostgres()),
							Table(*m_tenantsTableNameAttrPtr),
							AsUuid(QStringLiteral(R"(r."TenantId")"), IsPostgres()),
							conditions.join(QStringLiteral(" AND ")));

	const QString text = request.text.trimmed();
	const QString search = text.isEmpty()
				? QString()
				: QStringLiteral(" WHERE ") + imtdb::CreateContainsIgnoringCaseCondition(
							isOfTenant ? QStringLiteral(R"(q."UserName")") : QStringLiteral(R"(q."TenantName")"),
							text);

	QSqlError sqlError;
	QSqlQuery countQuery = m_databaseEngineCompPtr->ExecSqlQuery(
				(QStringLiteral("SELECT COUNT(*) FROM (") + base + QStringLiteral(") q") + search).toUtf8(),
				&sqlError,
				true);
	if (sqlError.type() != QSqlError::NoError || !countQuery.next()){
		SendErrorMessage(0, sqlError.text(), "User connections");

		return false;
	}

	page.totalCount = countQuery.value(0).toInt();
	if (request.count == 0 || page.totalCount == 0){
		return true;
	}

	QSqlQuery query = m_databaseEngineCompPtr->ExecSqlQuery(
				(QStringLiteral("SELECT * FROM (") + base + QStringLiteral(") q") + search
							+ QStringLiteral(R"( ORDER BY q."CreatedAt" DESC, q."Id")") + Portion(request.offset, request.count, IsPostgres())).toUtf8(),
				&sqlError,
				true);
	if (sqlError.type() != QSqlError::NoError){
		SendErrorMessage(0, sqlError.text(), "User connections");

		return false;
	}

	while (query.next()){
		page.requests.append(ReadRequest(query.record()));
	}

	return true;
}


bool CUserTenantConnectionsComp::Connect(
			const QByteArray& tenantId,
			const QByteArray& userId,
			imtauth::UserConnection::Channel channel,
			const QByteArray& connectedByUserId,
			bool& isNew)
{
	isNew = false;
	if (tenantId.isEmpty() || userId.isEmpty() || channel == imtauth::UserConnection::C_CREATION || !EnsureTables()){
		return false;
	}

	QMutexLocker locker(&m_changeMutex);

	// The creator is connected by its binding already
	bool isCreator = false;
	if (!IsCreator(tenantId, userId, isCreator)){
		return false;
	}

	if (isCreator){
		return true;
	}

	int addedCount = 0;
	if (!Exec(QStringLiteral(
				R"(INSERT INTO %1 ("TenantId", "UserId", "Channel", "ConnectedAt", "ConnectedByUserId") VALUES (%2, %3, %4, %5, %6) )"
				R"(ON CONFLICT ("TenantId", "UserId") DO NOTHING)")
				.arg(
							Table(*m_connectionsTableNameAttrPtr),
							Literal(tenantId),
							Literal(userId),
							QString::number(int(channel)),
							TimeLiteral(QDateTime::currentDateTimeUtc()),
							Literal(connectedByUserId)),
				&addedCount)){
		return false;
	}

	isNew = addedCount > 0;

	return true;
}


bool CUserTenantConnectionsComp::Disconnect(const QByteArray& tenantId, const QByteArray& userId, bool& isRemoved)
{
	isRemoved = false;
	if (tenantId.isEmpty() || userId.isEmpty() || !EnsureTables()){
		return false;
	}

	QMutexLocker locker(&m_changeMutex);

	int removedCount = 0;
	if (!Exec(QStringLiteral(R"(DELETE FROM %1 WHERE "TenantId" = %2 AND "UserId" = %3)")
				.arg(Table(*m_connectionsTableNameAttrPtr), Literal(tenantId), Literal(userId)),
				&removedCount)){
		return false;
	}

	isRemoved = removedCount > 0;

	return true;
}


bool CUserTenantConnectionsComp::FindConnection(
			const QByteArray& tenantId,
			const QByteArray& userId,
			bool& isConnected,
			imtauth::UserConnection::Channel& channel) const
{
	isConnected = false;
	channel = imtauth::UserConnection::C_CODE;
	if (!EnsureTables()){
		return false;
	}

	if (tenantId.isEmpty() || userId.isEmpty()){
		return true;
	}

	bool isCreator = false;
	if (!IsCreator(tenantId, userId, isCreator)){
		return false;
	}

	if (isCreator){
		isConnected = true;
		channel = imtauth::UserConnection::C_CREATION;

		return true;
	}

	int storedChannel = 0;
	if (!FindStoredConnection(tenantId, userId, isConnected, storedChannel)){
		return false;
	}

	if (isConnected){
		channel = imtauth::UserConnection::Channel(storedChannel);
	}

	return true;
}


bool CUserTenantConnectionsComp::ListConnections(const imtauth::UserConnectionListRequest& request, imtauth::UserConnectionPage& page) const
{
	page = imtauth::UserConnectionPage();
	if ((request.tenantId.isEmpty() == request.userId.isEmpty()) || !EnsureTables()){
		return false;
	}

	const bool isOfTenant = !request.tenantId.isEmpty();
	const QString base = CreateConnectionsQuery(request);
	const QString text = request.text.trimmed();
	const QString search = text.isEmpty()
				? QString()
				: QStringLiteral(" WHERE ") + imtdb::CreateContainsIgnoringCaseCondition(
							isOfTenant ? QStringLiteral(R"(q."UserName")") : QStringLiteral(R"(q."TenantName")"),
							text);

	QSqlError sqlError;
	QSqlQuery countQuery = m_databaseEngineCompPtr->ExecSqlQuery(
				(QStringLiteral("SELECT COUNT(*) FROM (") + base + QStringLiteral(") q") + search).toUtf8(),
				&sqlError,
				true);
	if (sqlError.type() != QSqlError::NoError || !countQuery.next()){
		SendErrorMessage(0, sqlError.text(), "User connections");

		return false;
	}

	page.totalCount = countQuery.value(0).toInt();
	if (request.count == 0 || page.totalCount == 0){
		return true;
	}

	const QString order = isOfTenant
				? QStringLiteral(R"( ORDER BY q."UserName", q."UserId")")
				: QStringLiteral(R"( ORDER BY q."TenantName", q."TenantId")");
	QSqlQuery query = m_databaseEngineCompPtr->ExecSqlQuery(
				(QStringLiteral("SELECT * FROM (") + base + QStringLiteral(") q") + search + order
							+ Portion(request.offset, request.count, IsPostgres())).toUtf8(),
				&sqlError,
				true);
	if (sqlError.type() != QSqlError::NoError){
		SendErrorMessage(0, sqlError.text(), "User connections");

		return false;
	}

	while (query.next()){
		const QSqlRecord record = query.record();

		imtauth::UserConnection connection;
		connection.tenantId = imtdb::VariantToByteArray(record.value(QStringLiteral("TenantId")));
		connection.tenantName = record.value(QStringLiteral("TenantName")).toString();
		connection.userId = imtdb::VariantToByteArray(record.value(QStringLiteral("UserId")));
		connection.userName = record.value(QStringLiteral("UserName")).toString();
		connection.channel = imtauth::UserConnection::Channel(record.value(QStringLiteral("Channel")).toInt());
		connection.connectedAt = ReadTime(record.value(QStringLiteral("ConnectedAt")));
		page.connections.append(connection);
	}

	return true;
}


bool CUserTenantConnectionsComp::FindUser(const QString& identifier, QByteArray& userId) const
{
	userId.clear();
	if (!m_databaseEngineCompPtr.IsValid()){
		return false;
	}

	const QString trimmed = identifier.trimmed();
	if (trimmed.isEmpty()){
		return true;
	}

	// The login first; an e-mail is not unique, so the one only a single user has
	QList<QPair<QString, QString>> keys = {
		{QString::fromUtf8(imtauth::UserIdentifiers::s_loginKeyColumn), imtauth::UserIdentifiers::CreateIdentifierKey(trimmed.toUtf8())}};
	if (trimmed.contains(QLatin1Char('@'))){
		const QString mailKey = imtauth::UserIdentifiers::CreateMailKey(trimmed);
		if (!mailKey.isEmpty()){
			keys.append({QString::fromUtf8(imtauth::UserIdentifiers::s_mailKeyColumn), mailKey});
		}
	}

	for (const QPair<QString, QString>& key : keys){
		if (key.second.isEmpty()){
			continue;
		}

		QSqlError sqlError;
		QSqlQuery query = m_databaseEngineCompPtr->ExecSqlQuery(
					QStringLiteral(R"(SELECT %1 FROM %2 WHERE "State" = 'Active' AND "%3" = %4 LIMIT 2)")
								.arg(
											AsText(QStringLiteral(R"("DocumentId")"), IsPostgres()),
											Table(*m_usersTableNameAttrPtr),
											key.first,
											imtdb::SqlLiteral(key.second))
								.toUtf8(),
					&sqlError,
					true);
		if (sqlError.type() != QSqlError::NoError){
			SendErrorMessage(0, sqlError.text(), "User connections");

			return false;
		}

		QByteArrayList foundIds;
		while (query.next()){
			foundIds.append(imtdb::VariantToByteArray(query.value(0)));
		}

		if (foundIds.size() == 1){
			userId = foundIds.first();

			return true;
		}
	}

	return true;
}


// private methods

bool CUserTenantConnectionsComp::TakeInvitations(const QByteArray& userId) const
{
	// As FindUser finds the user of an identifier: the login first, an e-mail only a single user has
	const QString users = Table(*m_usersTableNameAttrPtr);
	const QString requests = Table(*m_requestsTableNameAttrPtr);
	const QString loginKey = QString::fromUtf8(imtauth::UserIdentifiers::s_loginKeyColumn);
	const QString mailKey = QString::fromUtf8(imtauth::UserIdentifiers::s_mailKeyColumn);
	const QString userCondition = QStringLiteral(R"(%1 = %2 AND "State" = 'Active')")
				.arg(AsText(QStringLiteral(R"("DocumentId")"), IsPostgres()), Literal(userId));

	return Exec(QStringLiteral(
				R"(UPDATE %1 SET "UserId" = %2 WHERE "UserId" = '' AND "Status" = 0 AND "Direction" = %3 AND "IdentifierKey" <> '' AND ()"
				R"("IdentifierKey" IN (SELECT "%5" FROM %4 WHERE %7) )"
				R"(OR ("IdentifierKey" IN (SELECT "%6" FROM %4 WHERE %7) )"
				R"(AND NOT EXISTS (SELECT 1 FROM %4 login WHERE login."%5" = %1."IdentifierKey" AND login."State" = 'Active') )"
				R"(AND (SELECT COUNT(*) FROM %4 mail WHERE mail."%6" = %1."IdentifierKey" AND mail."State" = 'Active') = 1)))")
				.arg(
							requests,
							Literal(userId),
							QString::number(int(imtauth::UserConnectionRequest::D_ORGANIZATION_INVITES)),
							users,
							loginKey,
							mailKey,
							userCondition));
}


bool CUserTenantConnectionsComp::EnsureTables() const
{
	if (!m_databaseEngineCompPtr.IsValid()){
		return false;
	}

	QMutexLocker locker(&m_tableMutex);
	if (m_areTablesReady){
		return true;
	}

	for (const QString& statement : GetTableStatements(
				QString::fromUtf8(*m_connectionsTableNameAttrPtr),
				QString::fromUtf8(*m_requestsTableNameAttrPtr),
				m_databaseEngineCompPtr->GetDatabaseDriverId())){
		if (!Exec(statement)){
			return false;
		}
	}

	m_areTablesReady = true;

	return true;
}


bool CUserTenantConnectionsComp::Exec(const QString& statement, int* affectedRowsPtr) const
{
	QSqlError sqlError;
	QSqlQuery query = m_databaseEngineCompPtr->ExecSqlQuery(statement.toUtf8(), &sqlError);
	if (sqlError.type() != QSqlError::NoError){
		SendErrorMessage(0, sqlError.text(), "User connections");

		return false;
	}

	if (affectedRowsPtr != nullptr){
		*affectedRowsPtr = qMax(0, query.numRowsAffected());
	}

	return true;
}


bool CUserTenantConnectionsComp::IsCreator(const QByteArray& tenantId, const QByteArray& userId, bool& isCreator) const
{
	isCreator = false;

	QSqlError sqlError;
	QSqlQuery query = m_databaseEngineCompPtr->ExecSqlQuery(
				QStringLiteral(R"(SELECT COUNT(*) FROM %1 WHERE "TenantId" = %2 AND "EntityType" = %3 AND "EntityId" = %4)")
							.arg(
										Table(*m_bindingsTableNameAttrPtr),
										Literal(tenantId),
										Literal(*m_creatorBindingEntityTypeAttrPtr),
										Literal(userId))
							.toUtf8(),
				&sqlError,
				true);
	if (sqlError.type() != QSqlError::NoError || !query.next()){
		SendErrorMessage(0, sqlError.text(), "User connections");

		return false;
	}

	isCreator = query.value(0).toInt() > 0;

	return true;
}


bool CUserTenantConnectionsComp::FindStoredConnection(const QByteArray& tenantId, const QByteArray& userId, bool& isFound, int& channel) const
{
	isFound = false;
	channel = 0;

	QSqlError sqlError;
	QSqlQuery query = m_databaseEngineCompPtr->ExecSqlQuery(
				QStringLiteral(R"(SELECT "Channel" FROM %1 WHERE "TenantId" = %2 AND "UserId" = %3)")
							.arg(Table(*m_connectionsTableNameAttrPtr), Literal(tenantId), Literal(userId)).toUtf8(),
				&sqlError,
				true);
	if (sqlError.type() != QSqlError::NoError){
		SendErrorMessage(0, sqlError.text(), "User connections");

		return false;
	}

	if (query.next()){
		isFound = true;
		channel = query.value(0).toInt();
	}

	return true;
}


QString CUserTenantConnectionsComp::CreateConnectionsQuery(const imtauth::UserConnectionListRequest& request) const
{
	const bool isOfTenant = !request.tenantId.isEmpty();
	const QString connections = Table(*m_connectionsTableNameAttrPtr);
	const QString bindings = Table(*m_bindingsTableNameAttrPtr);
	const QString creatorType = Literal(*m_creatorBindingEntityTypeAttrPtr);

	// From the index of the one side: the primary key for the organization, the index of the user for the user
	const QString storedSide = isOfTenant
				? QStringLiteral(R"(c."TenantId" = %1)").arg(Literal(request.tenantId))
				: QStringLiteral(R"(c."UserId" = %1)").arg(Literal(request.userId));
	const QString creatorSide = isOfTenant
				? QStringLiteral(R"(cb."TenantId" = %1)").arg(Literal(request.tenantId))
				: QStringLiteral(R"(cb."EntityId" = %1)").arg(Literal(request.userId));

	const QString union_ = QStringLiteral(
				R"(SELECT c."TenantId" AS "TenantId", c."UserId" AS "UserId", c."Channel" AS "Channel", c."ConnectedAt" AS "ConnectedAt" )"
				R"(FROM %1 c WHERE %2 )"
				R"(UNION ALL SELECT cb."TenantId", cb."EntityId", %3, cb."CreatedAt" FROM %4 cb )"
				R"(WHERE cb."EntityType" = %5 AND %6)")
				.arg(
							connections,
							storedSide,
							QString::number(int(imtauth::UserConnection::C_CREATION)),
							bindings,
							creatorType,
							creatorSide);

	// Only the users and the organizations that exist
	return QStringLiteral(
				R"(SELECT x."TenantId" AS "TenantId", x."UserId" AS "UserId", x."Channel" AS "Channel", x."ConnectedAt" AS "ConnectedAt", )"
				R"(%1 AS "UserName", %2 AS "TenantName" FROM (%3) x )"
				R"(JOIN %4 u ON u."DocumentId" = %5 AND u."State" = 'Active' )"
				R"(JOIN %6 t ON t."Id" = %7)")
				.arg(
							UserName(QStringLiteral("u"), QStringLiteral(R"(x."UserId")")),
							TenantName(QStringLiteral("t"), QStringLiteral(R"(x."TenantId")")),
							union_,
							Table(*m_usersTableNameAttrPtr),
							AsUuid(QStringLiteral(R"(x."UserId")"), IsPostgres()),
							Table(*m_tenantsTableNameAttrPtr),
							AsUuid(QStringLiteral(R"(x."TenantId")"), IsPostgres()));
}


QString CUserTenantConnectionsComp::UserName(const QString& userAlias, const QString& idColumn) const
{
	return QStringLiteral(R"(COALESCE(NULLIF(%1."Name", ''), %2))").arg(userAlias, idColumn);
}


QString CUserTenantConnectionsComp::TenantName(const QString& tenantAlias, const QString& idColumn) const
{
	return QStringLiteral(R"(COALESCE(NULLIF(%1."Name", ''), %2))").arg(tenantAlias, idColumn);
}


bool CUserTenantConnectionsComp::IsPostgres() const
{
	return m_databaseEngineCompPtr->GetDatabaseDriverId() == QByteArrayLiteral("QPSQL");
}


} // namespace imtauthdb


