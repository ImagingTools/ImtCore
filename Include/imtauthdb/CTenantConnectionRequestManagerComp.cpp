// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauthdb/CTenantConnectionRequestManagerComp.h>


// Qt includes
#include <QtCore/QCryptographicHash>
#include <QtCore/QDateTime>
#include <QtCore/QFile>
#include <QtCore/QUuid>
#include <QtSql/QSqlError>
#include <QtSql/QSqlRecord>

// ACF includes
#include <istd/CChangeNotifier.h>

// ImtCore includes
#include <imtauth/TenantEvents.h>
#include <imtbase/imtbase.h>
#include <imtdb/imtdb.h>


namespace imtauthdb
{


namespace
{


const QString s_messageSource = QStringLiteral("Tenant connections");


// 12 characters a person can read out: digits and the letters A to F
QString GenerateConnectionCode()
{
	const QByteArray uniqueId = QUuid::createUuid().toByteArray(QUuid::WithoutBraces);

	return QString::fromUtf8(QCryptographicHash::hash(uniqueId, QCryptographicHash::Sha256).toHex().left(12).toUpper());
}


// The two organizations in the two columns, in either order
QString PairCondition(const QString& firstColumn, const QString& secondColumn, const QByteArray& tenantId, const QByteArray& otherTenantId)
{
	return QStringLiteral(R"((("%1" = %3 AND "%2" = %4) OR ("%1" = %4 AND "%2" = %3)))")
				.arg(firstColumn, secondColumn, imtdb::SqlLiteral(tenantId), imtdb::SqlLiteral(otherTenantId));
}


} // anonymous namespace


// reimplemented (imtauth::ITenantConnectionRequestManager)

bool CTenantConnectionRequestManagerComp::AreConnectionCodesEnabled() const
{
	return m_connectionCodesEnabledParamCompPtr.IsValid() ? m_connectionCodesEnabledParamCompPtr->IsEnabled() : *m_connectionCodesEnabledAttrPtr;
}


QString CTenantConnectionRequestManagerComp::GetConnectionCode(const QByteArray& tenantId)
{
	QString connectionCode;
	bool isAllowed = false;

	return ReadConnectionCode(tenantId, connectionCode, isAllowed) ? connectionCode : QString();
}


bool CTenantConnectionRequestManagerComp::GetAllowConnectionsByCode(const QByteArray& tenantId)
{
	QString connectionCode;
	bool isAllowed = false;

	// A setting that cannot be read lets nobody in
	return ReadConnectionCode(tenantId, connectionCode, isAllowed) && isAllowed;
}


QString CTenantConnectionRequestManagerComp::RegenerateConnectionCode(const QByteArray& tenantId)
{
	QString connectionCode;
	bool isAllowed = false;
	if (!ReadConnectionCode(tenantId, connectionCode, isAllowed)){
		return QString();
	}

	istd::CChangeNotifier changeNotifier(this);

	connectionCode = GenerateConnectionCode();
	int changedCount = 0;
	const bool isDone = Exec(QStringLiteral(R"(UPDATE "TenantConnectionCodes" SET "ConnectionCode" = %1 WHERE "TenantId" = %2)")
				.arg(imtdb::SqlLiteral(connectionCode), imtdb::SqlLiteral(tenantId)), &changedCount);

	return isDone && changedCount > 0 ? connectionCode : QString();
}


bool CTenantConnectionRequestManagerComp::SetAllowConnectionsByCode(const QByteArray& tenantId, bool allow)
{
	QString connectionCode;
	bool isAllowed = false;
	if (!ReadConnectionCode(tenantId, connectionCode, isAllowed)){
		return false;
	}

	istd::CChangeNotifier changeNotifier(this);

	int changedCount = 0;
	const bool isDone = Exec(QStringLiteral(R"(UPDATE "TenantConnectionCodes" SET "AllowConnectionsByCode" = %1 WHERE "TenantId" = %2)")
				.arg(allow ? QStringLiteral("TRUE") : QStringLiteral("FALSE"), imtdb::SqlLiteral(tenantId)), &changedCount);

	return isDone && changedCount > 0;
}


QByteArray CTenantConnectionRequestManagerComp::FindTenantByConnectionCode(const QString& connectionCode) const
{
	if (connectionCode.isEmpty() || !AreConnectionCodesEnabled()){
		return QByteArray();
	}

	// The code is unique
	return SelectIds(QStringLiteral(R"(SELECT "TenantId" FROM "TenantConnectionCodes" WHERE "ConnectionCode" = %1)")
				.arg(imtdb::SqlLiteral(connectionCode))).value(0);
}


QByteArray CTenantConnectionRequestManagerComp::CreateConnectionRequest(
			const QByteArray& sourceTenantId,
			const QString& connectionCode,
			const QString& message,
			QString* errorMessagePtr)
{
	if (sourceTenantId.isEmpty() || connectionCode.isEmpty()){
		return Refuse(QStringLiteral("Source organization and connection code are required"), errorMessagePtr);
	}

	if (!AreConnectionCodesEnabled()){
		return Refuse(QStringLiteral("Connection codes are switched off"), errorMessagePtr);
	}

	const QByteArray targetTenantId = FindTenantByConnectionCode(connectionCode);
	if (targetTenantId.isEmpty()){
		return Refuse(QStringLiteral("No organization has this connection code"), errorMessagePtr);
	}

	if (targetTenantId == sourceTenantId){
		return Refuse(QStringLiteral("This is the connection code of your own organization"), errorMessagePtr);
	}

	if (!GetAllowConnectionsByCode(targetTenantId)){
		return Refuse(QStringLiteral("The target organization does not accept connections by code"), errorMessagePtr);
	}

	return CreateRequest(sourceTenantId, targetTenantId, connectionCode, message, errorMessagePtr);
}


QByteArray CTenantConnectionRequestManagerComp::CreateConnectionRequestToTenant(
			const QByteArray& sourceTenantId,
			const QByteArray& targetTenantId,
			const QString& message,
			QString* errorMessagePtr)
{
	if (sourceTenantId.isEmpty() || targetTenantId.isEmpty()){
		return Refuse(QStringLiteral("Source and target organizations are required"), errorMessagePtr);
	}

	imtauth::ITenantDirectoryProfileUniquePtr profilePtr = m_directoryCompPtr.IsValid() ? m_directoryCompPtr->GetProfile(targetTenantId) : nullptr;
	if (!profilePtr.IsValid() || !profilePtr->IsListed()){
		return Refuse(QStringLiteral("The organization is not listed in the directory"), errorMessagePtr);
	}

	return CreateRequest(sourceTenantId, targetTenantId, QString(), message, errorMessagePtr);
}


QByteArray CTenantConnectionRequestManagerComp::ApproveConnectionRequest(const QByteArray& requestId, const QByteArray& approvingTenantId)
{
	imtauth::TenantConnectionRequest request;
	if (approvingTenantId.isEmpty() || !GetConnectionRequest(requestId, request)){
		return QByteArray();
	}

	if (request.status != imtauth::TenantConnectionRequest::S_PENDING){
		SendErrorMessage(0, QStringLiteral("The request is answered already"), s_messageSource);

		return QByteArray();
	}

	if (request.targetTenantId != approvingTenantId){
		SendErrorMessage(0, QStringLiteral("Only the organization asked can approve the request"), s_messageSource);

		return QByteArray();
	}

	QByteArray connectionId;
	{
		QMutexLocker locker(&m_changeMutex);

		if (!m_databaseEngineCompPtr->BeginTransaction()){
			return QByteArray();
		}

		// Another answer may have come since the reading: then nothing is connected
		if (CloseRequest(requestId, imtauth::TenantConnectionRequest::S_APPROVED)){
			connectionId = Connect(request.sourceTenantId, request.targetTenantId);
		}

		if (connectionId.isEmpty() || !m_databaseEngineCompPtr->FinishTransaction()){
			m_databaseEngineCompPtr->CancelTransaction();
			SendErrorMessage(0, QStringLiteral("The request could not be approved"), s_messageSource);

			return QByteArray();
		}
	}

	PublishAnswer(request, imtauth::TenantConnectionRequest::S_APPROVED);

	return connectionId;
}


bool CTenantConnectionRequestManagerComp::RejectConnectionRequest(const QByteArray& requestId, const QByteArray& tenantId)
{
	imtauth::TenantConnectionRequest request;
	if (!GetConnectionRequest(requestId, request) || request.targetTenantId != tenantId || !CloseRequest(requestId, imtauth::TenantConnectionRequest::S_REJECTED)){
		return false;
	}

	PublishAnswer(request, imtauth::TenantConnectionRequest::S_REJECTED);

	return true;
}


bool CTenantConnectionRequestManagerComp::CancelConnectionRequest(const QByteArray& requestId, const QByteArray& tenantId)
{
	imtauth::TenantConnectionRequest request;
	if (!GetConnectionRequest(requestId, request) || request.sourceTenantId != tenantId || !CloseRequest(requestId, imtauth::TenantConnectionRequest::S_CANCELED)){
		return false;
	}

	PublishAnswer(request, imtauth::TenantConnectionRequest::S_CANCELED);

	return true;
}


QByteArrayList CTenantConnectionRequestManagerComp::GetConnectionRequestIds(const QByteArray& tenantId) const
{
	if (!imtbase::isValidUuid(tenantId)){
		return QByteArrayList();
	}

	return SelectIds(QStringLiteral(R"(SELECT "Id" FROM "TenantConnectionRequests" WHERE "SourceTenantId" = %1 OR "TargetTenantId" = %1 ORDER BY "CreatedAt", "Id")")
				.arg(imtdb::SqlLiteral(tenantId)));
}


bool CTenantConnectionRequestManagerComp::GetConnectionRequest(const QByteArray& requestId, imtauth::TenantConnectionRequest& request) const
{
	request = imtauth::TenantConnectionRequest();

	if (!imtbase::isValidUuid(requestId)){
		return false;
	}

	std::optional<QSqlQuery> query = Select(QStringLiteral(R"(SELECT * FROM "TenantConnectionRequests" WHERE "Id" = %1)").arg(imtdb::SqlLiteral(requestId)));
	if (!query || !query->next()){
		return false;
	}

	const QSqlRecord record = query->record();
	request.requestId = imtdb::VariantToByteArray(record.value(QStringLiteral("Id")));
	request.sourceTenantId = imtdb::VariantToByteArray(record.value(QStringLiteral("SourceTenantId")));
	request.targetTenantId = imtdb::VariantToByteArray(record.value(QStringLiteral("TargetTenantId")));
	request.connectionCode = record.value(QStringLiteral("ConnectionCode")).toString();
	request.message = record.value(QStringLiteral("Message")).toString();
	request.status = imtauth::TenantConnectionRequest::Status(record.value(QStringLiteral("Status")).toInt());
	request.createdAt = imtdb::UtcTimeText(record.value(QStringLiteral("CreatedAt")));
	request.respondedAt = imtdb::UtcTimeText(record.value(QStringLiteral("RespondedAt")));

	return true;
}


QByteArrayList CTenantConnectionRequestManagerComp::GetConnectionIds(const QByteArray& tenantId) const
{
	if (!imtbase::isValidUuid(tenantId)){
		return QByteArrayList();
	}

	return SelectIds(QStringLiteral(R"(SELECT "Id" FROM "TenantConnections" WHERE ("TenantAId" = %1 OR "TenantBId" = %1) AND "Status" = %2 ORDER BY "CreatedAt", "Id")")
				.arg(imtdb::SqlLiteral(tenantId), QString::number(int(imtauth::TenantConnection::S_ACTIVE))));
}


QByteArrayList CTenantConnectionRequestManagerComp::GetConnectedTenantIds(const QByteArray& tenantId) const
{
	if (!imtbase::isValidUuid(tenantId)){
		return QByteArrayList();
	}

	return SelectIds(QStringLiteral(
				R"(SELECT CASE WHEN "TenantAId" = %1 THEN "TenantBId" ELSE "TenantAId" END FROM "TenantConnections" )"
				R"(WHERE ("TenantAId" = %1 OR "TenantBId" = %1) AND "Status" = %2)")
				.arg(imtdb::SqlLiteral(tenantId), QString::number(int(imtauth::TenantConnection::S_ACTIVE))));
}


bool CTenantConnectionRequestManagerComp::GetConnection(const QByteArray& connectionId, imtauth::TenantConnection& connection) const
{
	connection = imtauth::TenantConnection();

	if (!imtbase::isValidUuid(connectionId)){
		return false;
	}

	std::optional<QSqlQuery> query = Select(QStringLiteral(R"(SELECT * FROM "TenantConnections" WHERE "Id" = %1)").arg(imtdb::SqlLiteral(connectionId)));
	if (!query || !query->next()){
		return false;
	}

	const QSqlRecord record = query->record();
	connection.connectionId = imtdb::VariantToByteArray(record.value(QStringLiteral("Id")));
	connection.tenantAId = imtdb::VariantToByteArray(record.value(QStringLiteral("TenantAId")));
	connection.tenantBId = imtdb::VariantToByteArray(record.value(QStringLiteral("TenantBId")));
	connection.status = imtauth::TenantConnection::Status(record.value(QStringLiteral("Status")).toInt());
	connection.createdAt = imtdb::UtcTimeText(record.value(QStringLiteral("CreatedAt")));
	connection.updatedAt = imtdb::UtcTimeText(record.value(QStringLiteral("UpdatedAt")));

	return true;
}


bool CTenantConnectionRequestManagerComp::RemoveConnection(const QByteArray& connectionId, const QByteArray& tenantId)
{
	imtauth::TenantConnection connection;
	if (!GetConnection(connectionId, connection) || (connection.tenantAId != tenantId && connection.tenantBId != tenantId)){
		return false;
	}

	// The contracts of the organizations stay: a connection is their address book only
	int removedCount = 0;
	{
		QMutexLocker locker(&m_changeMutex);

		if (!Exec(QStringLiteral(R"(UPDATE "TenantConnections" SET "Status" = %1, "UpdatedAt" = %2 WHERE "Id" = %3 AND "Status" = %4)")
					.arg(
								QString::number(int(imtauth::TenantConnection::S_REMOVED)),
								imtdb::SqlTimeLiteral(QDateTime::currentDateTimeUtc()),
								imtdb::SqlLiteral(connectionId),
								QString::number(int(imtauth::TenantConnection::S_ACTIVE))),
					&removedCount)){
			return false;
		}
	}

	if (removedCount == 0){
		return false;
	}

	imtauth::TenantEvent::Publish(this, {
				{imtauth::TenantEvent::s_type, imtauth::TenantEvent::s_connectionRemoved},
				{imtauth::TenantEvent::s_connectionId, connection.connectionId},
				{imtauth::TenantEvent::s_sourceTenantId, connection.tenantAId},
				{imtauth::TenantEvent::s_targetTenantId, connection.tenantBId}});

	return true;
}


bool CTenantConnectionRequestManagerComp::AreConnected(const QByteArray& tenantId, const QByteArray& otherTenantId) const
{
	QByteArray connectionId;
	bool isActive = false;

	return FindConnection(tenantId, otherTenantId, connectionId, isActive) && isActive;
}


QByteArray CTenantConnectionRequestManagerComp::EnsureConnection(const QByteArray& tenantId, const QByteArray& otherTenantId)
{
	if (tenantId == otherTenantId){
		return QByteArray();
	}

	istd::CChangeNotifier changeNotifier(this);

	QMutexLocker locker(&m_changeMutex);

	return Connect(tenantId, otherTenantId);
}


// private methods

QByteArray CTenantConnectionRequestManagerComp::Refuse(const QString& reason, QString* errorMessagePtr) const
{
	SendErrorMessage(0, reason, s_messageSource);
	if (errorMessagePtr != nullptr){
		*errorMessagePtr = reason;
	}

	return QByteArray();
}


QByteArray CTenantConnectionRequestManagerComp::CreateRequest(
			const QByteArray& sourceTenantId,
			const QByteArray& targetTenantId,
			const QString& connectionCode,
			const QString& message,
			QString* errorMessagePtr)
{
	if (!m_tenantManagerCompPtr->GetTenant(sourceTenantId).IsValid()){
		return Refuse(QStringLiteral("Source organization not found"), errorMessagePtr);
	}

	if (!m_tenantManagerCompPtr->GetTenant(targetTenantId).IsValid()){
		return Refuse(QStringLiteral("Target organization not found"), errorMessagePtr);
	}

	if (targetTenantId == sourceTenantId){
		return Refuse(QStringLiteral("An organization does not connect to itself"), errorMessagePtr);
	}

	const QByteArray requestId = QUuid::createUuid().toByteArray(QUuid::WithoutBraces);
	{
		QMutexLocker locker(&m_changeMutex);

		QByteArray connectionId;
		bool isConnected = false;
		if (!FindConnection(sourceTenantId, targetTenantId, connectionId, isConnected)){
			return Refuse(QStringLiteral("The connections of the organizations could not be read"), errorMessagePtr);
		}

		if (isConnected){
			return Refuse(QStringLiteral("The organizations are already connected"), errorMessagePtr);
		}

		// In either direction
		std::optional<QSqlQuery> pendingQuery = Select(QStringLiteral(R"(SELECT COUNT(*) FROM "TenantConnectionRequests" WHERE %1 AND "Status" = %2)")
					.arg(
								PairCondition(QStringLiteral("SourceTenantId"), QStringLiteral("TargetTenantId"), sourceTenantId, targetTenantId),
								QString::number(int(imtauth::TenantConnectionRequest::S_PENDING))));
		if (!pendingQuery || !pendingQuery->next()){
			return Refuse(QStringLiteral("The connection requests of the organizations could not be read"), errorMessagePtr);
		}

		if (pendingQuery->value(0).toInt() > 0){
			return Refuse(QStringLiteral("A connection request between these organizations is already pending"), errorMessagePtr);
		}

		// The values are joined, not put by arg(): a second arg() would read a "%1" a message has as a place for a value
		const QStringList values = {
			imtdb::SqlLiteral(requestId),
			imtdb::SqlLiteral(sourceTenantId),
			imtdb::SqlLiteral(targetTenantId),
			imtdb::SqlLiteralOrNull(connectionCode),
			imtdb::SqlLiteralOrNull(message),
			QString::number(int(imtauth::TenantConnectionRequest::S_PENDING)),
			imtdb::SqlTimeLiteral(QDateTime::currentDateTimeUtc())};
		int insertedCount = 0;
		if (!Exec(QStringLiteral(
					R"(INSERT INTO "TenantConnectionRequests" ("Id", "SourceTenantId", "TargetTenantId", "ConnectionCode", "Message", "Status", "CreatedAt") VALUES ()")
					+ values.join(QStringLiteral(", ")) + QStringLiteral(") ON CONFLICT DO NOTHING"),
					&insertedCount)){
			return Refuse(QStringLiteral("The connection request could not be stored"), errorMessagePtr);
		}

		// Another server stored a request of the two organizations since they were read: that one stays
		if (insertedCount == 0){
			return Refuse(QStringLiteral("A connection request between these organizations is already pending"), errorMessagePtr);
		}
	}

	imtauth::TenantEvent::Publish(this, {
				{imtauth::TenantEvent::s_type, imtauth::TenantEvent::s_connectionRequestCreated},
				{imtauth::TenantEvent::s_requestId, requestId},
				{imtauth::TenantEvent::s_sourceTenantId, sourceTenantId},
				{imtauth::TenantEvent::s_targetTenantId, targetTenantId},
				{imtauth::TenantEvent::s_status, int(imtauth::TenantConnectionRequest::S_PENDING)}});

	return requestId;
}


bool CTenantConnectionRequestManagerComp::ReadConnectionCode(const QByteArray& tenantId, QString& connectionCode, bool& isAllowed) const
{
	if (!AreConnectionCodesEnabled() || !imtbase::isValidUuid(tenantId)){
		return false;
	}

	const QString selection = QStringLiteral(R"(SELECT "ConnectionCode", "AllowConnectionsByCode" FROM "TenantConnectionCodes" WHERE "TenantId" = %1)")
				.arg(imtdb::SqlLiteral(tenantId));

	std::optional<QSqlQuery> query = Select(selection);
	if (!query){
		return false;
	}

	if (!query->next()){
		// Another request may make the code at the same time: the first one stays
		if (!Exec(QStringLiteral(
					R"(INSERT INTO "TenantConnectionCodes" ("TenantId", "ConnectionCode", "AllowConnectionsByCode", "CreatedAt") VALUES (%1, %2, TRUE, %3) )"
					R"(ON CONFLICT ("TenantId") DO NOTHING)")
					.arg(imtdb::SqlLiteral(tenantId), imtdb::SqlLiteral(GenerateConnectionCode()), imtdb::SqlTimeLiteral(QDateTime::currentDateTimeUtc())))){
			return false;
		}

		query = Select(selection);
		if (!query || !query->next()){
			return false;
		}
	}

	connectionCode = query->value(0).toString();
	isAllowed = query->value(1).toBool();

	return true;
}


bool CTenantConnectionRequestManagerComp::CloseRequest(const QByteArray& requestId, imtauth::TenantConnectionRequest::Status status) const
{
	int closedCount = 0;

	return Exec(QStringLiteral(R"(UPDATE "TenantConnectionRequests" SET "Status" = %1, "RespondedAt" = %2 WHERE "Id" = %3 AND "Status" = %4)")
				.arg(
							QString::number(int(status)),
							imtdb::SqlTimeLiteral(QDateTime::currentDateTimeUtc()),
							imtdb::SqlLiteral(requestId),
							QString::number(int(imtauth::TenantConnectionRequest::S_PENDING))),
				&closedCount) && closedCount > 0;
}


void CTenantConnectionRequestManagerComp::PublishAnswer(const imtauth::TenantConnectionRequest& request, imtauth::TenantConnectionRequest::Status status)
{
	imtauth::TenantEvent::Publish(this, {
				{imtauth::TenantEvent::s_type, imtauth::TenantEvent::s_connectionRequestStatusChanged},
				{imtauth::TenantEvent::s_requestId, request.requestId},
				{imtauth::TenantEvent::s_sourceTenantId, request.sourceTenantId},
				{imtauth::TenantEvent::s_targetTenantId, request.targetTenantId},
				{imtauth::TenantEvent::s_status, int(status)}});
}


bool CTenantConnectionRequestManagerComp::FindConnection(
			const QByteArray& tenantId,
			const QByteArray& otherTenantId,
			QByteArray& connectionId,
			bool& isActive) const
{
	connectionId.clear();
	isActive = false;

	if (!imtbase::isValidUuid(tenantId) || !imtbase::isValidUuid(otherTenantId)){
		return false;
	}

	// The active state is the lowest one
	std::optional<QSqlQuery> query = Select(QStringLiteral(R"(SELECT "Id", "Status" FROM "TenantConnections" WHERE %1 ORDER BY "Status")")
				.arg(PairCondition(QStringLiteral("TenantAId"), QStringLiteral("TenantBId"), tenantId, otherTenantId)));
	if (!query){
		return false;
	}

	if (query->next()){
		connectionId = imtdb::VariantToByteArray(query->value(0));
		isActive = query->value(1).toInt() == int(imtauth::TenantConnection::S_ACTIVE);
	}

	return true;
}


QByteArray CTenantConnectionRequestManagerComp::Connect(const QByteArray& tenantId, const QByteArray& otherTenantId) const
{
	QByteArray connectionId;
	bool isActive = false;
	if (!FindConnection(tenantId, otherTenantId, connectionId, isActive)){
		return QByteArray();
	}

	if (isActive){
		return connectionId;
	}

	const QString active = QString::number(int(imtauth::TenantConnection::S_ACTIVE));
	const QString now = imtdb::SqlTimeLiteral(QDateTime::currentDateTimeUtc());
	if (!connectionId.isEmpty()){
		return Exec(QStringLiteral(R"(UPDATE "TenantConnections" SET "Status" = %1, "UpdatedAt" = %2 WHERE "Id" = %3)")
					.arg(active, now, imtdb::SqlLiteral(connectionId))) ? connectionId : QByteArray();
	}

	// The smaller ID first: the pair is unique
	if (!Exec(QStringLiteral(
				R"(INSERT INTO "TenantConnections" ("Id", "TenantAId", "TenantBId", "Status", "CreatedAt", "UpdatedAt") VALUES (%1, %2, %3, %4, %5, %5) )"
				R"(ON CONFLICT ("TenantAId", "TenantBId") DO UPDATE SET "Status" = %4, "UpdatedAt" = %5)")
				.arg(
							imtdb::SqlLiteral(QUuid::createUuid().toByteArray(QUuid::WithoutBraces)),
							imtdb::SqlLiteral(qMin(tenantId, otherTenantId)),
							imtdb::SqlLiteral(qMax(tenantId, otherTenantId)),
							active,
							now))){
		return QByteArray();
	}

	// Another server may have connected them first: its connection stays
	return FindConnection(tenantId, otherTenantId, connectionId, isActive) && isActive ? connectionId : QByteArray();
}


bool CTenantConnectionRequestManagerComp::EnsureTables() const
{
	if (!m_databaseEngineCompPtr.IsValid()){
		return false;
	}

	QMutexLocker locker(&m_tableMutex);
	if (m_areTablesReady){
		return true;
	}

	// The tables refer to the table of the organizations
	if (!m_tenantManagerCompPtr.EnsureInitialized()){
		return false;
	}

	QFile scriptFile(imtdb::GetSqlResourcePath(*m_databaseEngineCompPtr, QStringLiteral("CreateTenantConnectionsTable.sql")));
	if (!scriptFile.open(QFile::ReadOnly)){
		SendErrorMessage(0, QStringLiteral("The script of the tables of the connections could not be read"), s_messageSource);

		return false;
	}

	for (const QString& statement : imtdb::SplitSqlStatements(QString::fromUtf8(scriptFile.readAll()))){
		QSqlError sqlError;
		m_databaseEngineCompPtr->ExecSqlQuery(statement.toUtf8(), &sqlError);
		if (sqlError.type() != QSqlError::NoError){
			SendErrorMessage(0, sqlError.text(), s_messageSource);

			return false;
		}
	}

	m_areTablesReady = true;

	return true;
}


std::optional<QSqlQuery> CTenantConnectionRequestManagerComp::Select(const QString& statement) const
{
	if (!EnsureTables()){
		return std::nullopt;
	}

	QSqlError sqlError;
	QSqlQuery query = m_databaseEngineCompPtr->ExecSqlQuery(statement.toUtf8(), &sqlError, true);
	if (sqlError.type() != QSqlError::NoError){
		SendErrorMessage(0, sqlError.text(), s_messageSource);

		return std::nullopt;
	}

	return query;
}


bool CTenantConnectionRequestManagerComp::Exec(const QString& statement, int* affectedRowsPtr) const
{
	if (!EnsureTables()){
		return false;
	}

	QSqlError sqlError;
	QSqlQuery query = m_databaseEngineCompPtr->ExecSqlQuery(statement.toUtf8(), &sqlError);
	if (sqlError.type() != QSqlError::NoError){
		SendErrorMessage(0, sqlError.text(), s_messageSource);

		return false;
	}

	if (affectedRowsPtr != nullptr){
		*affectedRowsPtr = qMax(0, query.numRowsAffected());
	}

	return true;
}


QByteArrayList CTenantConnectionRequestManagerComp::SelectIds(const QString& statement) const
{
	QByteArrayList retVal;

	std::optional<QSqlQuery> query = Select(statement);
	while (query && query->next()){
		retVal.append(imtdb::VariantToByteArray(query->value(0)));
	}

	return retVal;
}


} // namespace imtauthdb
