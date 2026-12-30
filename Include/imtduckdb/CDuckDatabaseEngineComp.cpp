// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtduckdb/CDuckDatabaseEngineComp.h>


// Qt includes
#include <QtCore/QDebug>
#include <QtCore/QElapsedTimer>
#include <QtCore/QFile>

// ImtCore includes
#include <imtdb/imtdb.h>
#include <imtduckdb/CDuckAppender.h>
#include <imtduckdb/CDuckConnectionEngine.h>
#include <imtduckdb/CDuckTableOperations.h>
#include <imtduckdb/CDuckSqlResult.h>


namespace imtduckdb
{


// reimplemented (imtdb::IDatabaseEngine)

bool CDuckDatabaseEngineComp::BeginTransaction() const
{
	if (!EnsureDatabaseOpen()){
		return false;
	}

	/**
		The lock is kept until FinishTransaction() or CancelTransaction(), so no other thread can use the connection inside the transaction.
	*/
	m_connectionMutex.lock();

	if (m_isTransactionActive){
		m_connectionMutex.unlock();

		SendErrorMessage(0, QStringLiteral("Unable to begin transaction. A transaction is already active"), __FILE__);

		return false;
	}

	QString errorText;
	if (!m_driverPtr->ExecuteStatement("BEGIN TRANSACTION", &errorText)){
		m_connectionMutex.unlock();

		SendErrorMessage(0, QStringLiteral("Unable to begin transaction. Error: '%1'").arg(errorText), __FILE__);

		return false;
	}

	m_isTransactionActive = true;

	return true;
}


bool CDuckDatabaseEngineComp::FinishTransaction() const
{
	return EndTransaction("COMMIT", QStringLiteral("commit"));
}


bool CDuckDatabaseEngineComp::CancelTransaction() const
{
	return EndTransaction("ROLLBACK", QStringLiteral("rollback"));
}


bool CDuckDatabaseEngineComp::IsTransactionActive() const
{
	// The thread of the transaction holds the recursive lock: who does not get it now is not inside the transaction
	const std::unique_lock<std::recursive_mutex> lock(m_connectionMutex, std::try_to_lock);

	return lock.owns_lock() && m_isTransactionActive;
}


QByteArray CDuckDatabaseEngineComp::GetDatabaseDriverId() const
{
	return QByteArrayLiteral("DUCKDB");
}


QSqlQuery CDuckDatabaseEngineComp::ExecSqlQuery(const QByteArray& queryString, QSqlError* sqlErrorPtr, bool isForwardOnly) const
{
	if (!EnsureDatabaseOpen()){
		if (sqlErrorPtr != nullptr){
			*sqlErrorPtr = QSqlError(QString(), QStringLiteral("DuckDB database could not be opened"), QSqlError::ConnectionError);
		}

		return QSqlQuery();
	}

	std::lock_guard<std::recursive_mutex> lock(m_connectionMutex);

	QSqlQuery retVal(new CDuckSqlResult(m_driverPtr.get(), m_connection));

	retVal.setForwardOnly(isForwardOnly);

	QElapsedTimer execTimer;
	execTimer.start();

	bool success = retVal.exec(queryString);

	if (IsVerboseEnabled()){
		qDebug().noquote() << QStringLiteral("[DuckDb] exec: %1 ms, query: %2")
					.arg(execTimer.elapsed()).arg(imtdb::RedactSqlForLog(QString::fromUtf8(queryString)).left(80).simplified());
	}

	const QSqlError queryError = retVal.lastError();
	if (sqlErrorPtr != nullptr){
		*sqlErrorPtr = queryError;
	}

	if (!success){
		SendErrorMessage(0, QStringLiteral("Database query failed: '%1', SQL-statement: '%2'").arg(queryError.text(), imtdb::RedactSqlForLog(QString::fromUtf8(queryString))), __FILE__);
	}

	return retVal;
}


QSqlQuery CDuckDatabaseEngineComp::ExecSqlQuery(
	const QByteArray& queryString,
	const QVariantMap& bindValues,
	QSqlError* sqlErrorPtr,
	bool isForwardOnly) const
{
	if (!EnsureDatabaseOpen()){
		if (sqlErrorPtr != nullptr){
			*sqlErrorPtr = QSqlError(QString(), QStringLiteral("DuckDB database could not be opened"), QSqlError::ConnectionError);
		}

		return QSqlQuery();
	}

	std::lock_guard<std::recursive_mutex> lock(m_connectionMutex);

	QSqlQuery retVal(new CDuckSqlResult(m_driverPtr.get(), m_connection));

	retVal.setForwardOnly(isForwardOnly);

	QElapsedTimer execTimer;
	execTimer.start();

	bool success = retVal.prepare(queryString);
	if (success){
		for (auto value = bindValues.cbegin(); value != bindValues.cend(); ++ value){
			retVal.bindValue(value.key(), *value);
		}

		success = retVal.exec();
	}

	if (IsVerboseEnabled()){
		qDebug().noquote() << QStringLiteral("[DuckDb] exec: %1 ms, query: %2")
					.arg(execTimer.elapsed()).arg(imtdb::RedactSqlForLog(QString::fromUtf8(queryString)).left(80).simplified());
	}

	const QSqlError queryError = retVal.lastError();
	if (sqlErrorPtr != nullptr){
		*sqlErrorPtr = queryError;
	}

	if (!success){
		SendErrorMessage(0, QStringLiteral("Database query failed: '%1', SQL-statement: '%2'").arg(queryError.text(), imtdb::RedactSqlForLog(QString::fromUtf8(queryString))), __FILE__);
	}

	return retVal;
}


QSqlQuery CDuckDatabaseEngineComp::ExecSqlQueryFromFile(const QString& filePath, QSqlError* sqlErrorPtr, bool isForwardOnly) const
{
	QByteArray queryString;
	if (!ReadSqlFile(filePath, queryString, sqlErrorPtr)){
		return QSqlQuery();
	}

	return ExecSqlQuery(queryString, sqlErrorPtr, isForwardOnly);
}


QSqlQuery CDuckDatabaseEngineComp::ExecSqlQueryFromFile(
	const QString& filePath,
	const QVariantMap& bindValues,
	QSqlError* sqlErrorPtr,
	bool isForwardOnly) const
{
	QByteArray queryString;
	if (!ReadSqlFile(filePath, queryString, sqlErrorPtr)){
		return QSqlQuery();
	}

	return ExecSqlQuery(queryString, bindValues, sqlErrorPtr, isForwardOnly);
}


// reimplemented (imtduckdb::IDuckConnectionProvider)

std::unique_ptr<IDuckConnection> CDuckDatabaseEngineComp::CreateConnection() const
{
	if (!EnsureDatabaseOpen()){
		return nullptr;
	}

	std::lock_guard<std::recursive_mutex> lock(m_connectionMutex);

	duckdb_connection connection = nullptr;
	if (duckdb_connect(m_database, &connection) != DuckDBSuccess){
		SendErrorMessage(0, QStringLiteral("DuckDB connection could not be created"), __FILE__);

		return nullptr;
	}

	return std::make_unique<CDuckConnectionEngine>(connection);
}


// reimplemented (icomp::CComponentBase)

void CDuckDatabaseEngineComp::OnComponentCreated()
{
	BaseClass::OnComponentCreated();

	EnsureDatabaseOpen();
}


void CDuckDatabaseEngineComp::OnComponentDestroyed()
{
	{
		std::lock_guard<std::recursive_mutex> lock(m_connectionMutex);

		CloseDatabase();

		m_isTransactionActive = false;
	}

	BaseClass::OnComponentDestroyed();
}


// private methods

bool CDuckDatabaseEngineComp::EnsureDatabaseOpen() const
{
	/**
		The lock is held during creation and migration, so other threads never see a connection that is not fully initialized.
		The migration calls back into the engine on the same thread, which is why the mutex is recursive.
	*/
	std::lock_guard<std::recursive_mutex> lock(m_connectionMutex);

	if (m_connection != nullptr){
		return true;
	}

	const QString databasePath = GetDatabasePath();
	const bool readOnly = m_readOnlyAttrPtr.IsValid() && *m_readOnlyAttrPtr;

	QList<std::pair<QByteArray, QByteArray>> configOptions;

	const QByteArray memoryLimit = m_memoryLimitAttrPtr.IsValid() ? *m_memoryLimitAttrPtr : QByteArray();
	if (!memoryLimit.isEmpty()){
		configOptions.append({ QByteArrayLiteral("memory_limit"), memoryLimit });
	}

	const int threadCount = m_threadCountAttrPtr.IsValid() ? *m_threadCountAttrPtr : 0;
	if (threadCount > 0){
		configOptions.append({ QByteArrayLiteral("threads"), QByteArray::number(threadCount) });
	}

	const QByteArray checkpointThreshold = m_checkpointThresholdAttrPtr.IsValid() ? *m_checkpointThresholdAttrPtr : QByteArray();
	if (!checkpointThreshold.isEmpty()){
		configOptions.append({ QByteArrayLiteral("checkpoint_threshold"), checkpointThreshold });
	}

	if (readOnly){
		configOptions.append({ QByteArrayLiteral("access_mode"), QByteArrayLiteral("READ_ONLY") });
	}

	QString errorText;

	duckdb_config config = nullptr;
	duckdb_create_config(&config);

	for (const auto& [name, option] : std::as_const(configOptions)){
		if (duckdb_set_config(config, name.constData(), option.constData()) != DuckDBSuccess){
			errorText = QStringLiteral("Invalid value '%1' of the option '%2'").arg(QString(option), QString(name));

			break;
		}
	}

	/**
		An empty path opens an in-memory database.
	*/
	const QByteArray path = databasePath.toUtf8();

	char* openErrorPtr = nullptr;
	if (errorText.isEmpty() && duckdb_open_ext(path.isEmpty() ? nullptr : path.constData(), &m_database, config, &openErrorPtr) != DuckDBSuccess){
		errorText = openErrorPtr != nullptr ? QString::fromUtf8(openErrorPtr) : QStringLiteral("unknown error");
	}

	duckdb_free(openErrorPtr);
	duckdb_destroy_config(&config);

	if (errorText.isEmpty() && duckdb_connect(m_database, &m_connection) != DuckDBSuccess){
		errorText = QStringLiteral("The connection could not be created");
	}

	if (!errorText.isEmpty()){
		SendErrorMessage(0, QStringLiteral("DuckDB database '%1' could not be opened. Error: %2").arg(databasePath, errorText), __FILE__);

		CloseDatabase();

		return false;
	}

	m_driverPtr = std::make_unique<CDuckSqlDriver>(m_connection);

	/**
		A read-only database is expected to already be fully migrated; CREATE TABLE / DDL would fail on it.
	*/
	if (readOnly){
		return true;
	}

	if (!CreateDatabaseMetaInfo() || !ExecuteDatabasePatches()){
		SendErrorMessage(0, QStringLiteral("DuckDB database '%1' could not be migrated. Continuing with the current schema").arg(databasePath), __FILE__);
	}

	return true;
}


bool CDuckDatabaseEngineComp::EndTransaction(const char* statement, const QString& actionName) const
{
	if (!EnsureDatabaseOpen()){
		return false;
	}

	std::lock_guard<std::recursive_mutex> lock(m_connectionMutex);

	if (!m_isTransactionActive){
		SendErrorMessage(0, QStringLiteral("Unable to %1 transaction. No transaction is active").arg(actionName), __FILE__);

		return false;
	}

	QString errorText;

	const bool isSuccessful = m_driverPtr->ExecuteStatement(statement, &errorText);
	if (!isSuccessful){
		SendErrorMessage(0, QStringLiteral("Unable to %1 transaction. Error: '%2'").arg(actionName, errorText), __FILE__);
	}

	m_isTransactionActive = false;

	/**
		Releases the lock taken in BeginTransaction().
	*/
	m_connectionMutex.unlock();

	return isSuccessful;
}


bool CDuckDatabaseEngineComp::ReadSqlFile(const QString& filePath, QByteArray& queryString, QSqlError* sqlErrorPtr) const
{
	QFile sqlQueryFile(filePath);
	if (!sqlQueryFile.open(QFile::ReadOnly)){
		const QString errorText = QStringLiteral("Could not open SQL file '%1'. Error: %2").arg(filePath, sqlQueryFile.errorString());

		SendErrorMessage(0, errorText, __FILE__);

		if (sqlErrorPtr != nullptr){
			*sqlErrorPtr = QSqlError(QString(), errorText, QSqlError::UnknownError);
		}

		return false;
	}

	queryString = sqlQueryFile.readAll();

	sqlQueryFile.close();

	return true;
}


bool CDuckDatabaseEngineComp::CreateDatabaseMetaInfo() const
{
	QSqlError sqlError;

	ExecSqlQuery(
		QByteArrayLiteral(
			"CREATE TABLE IF NOT EXISTS \"Revisions\" ("
			"Revision INTEGER NOT NULL PRIMARY KEY, "
			"CreationDate TIMESTAMP DEFAULT CURRENT_TIMESTAMP, "
			"Description VARCHAR"
			")"),
		&sqlError);

	if (sqlError.type() != QSqlError::NoError){
		SendErrorMessage(0, QStringLiteral("\n\t| Revision table could not be created\n\t| Error: %1").arg(sqlError.text()), __FILE__);

		return false;
	}

	return true;
}


bool CDuckDatabaseEngineComp::ExecuteDatabasePatches() const
{
	if (!m_migrationControllerCompPtr.IsValid()){
		return true;
	}

	int newRevision = -1;
	const int databaseVersion = GetDatabaseVersion();

	if (!BeginTransaction()){
		return false;
	}

	if (!m_migrationControllerCompPtr->DoMigration(newRevision, istd::CIntRange(databaseVersion + 1, -1))){
		CancelTransaction();

		return false;
	}

	if (newRevision >= 0){
		QSqlError sqlError;
		ExecSqlQuery(QStringLiteral(R"(INSERT OR REPLACE INTO "Revisions" (Revision) VALUES (%1))").arg(newRevision).toUtf8(), &sqlError);

		if (sqlError.type() != QSqlError::NoError){
			SendErrorMessage(0, QStringLiteral("Setting the database revision failed: '%1'").arg(sqlError.text()), __FILE__);

			CancelTransaction();

			return false;
		}
	}

	return FinishTransaction();
}


int CDuckDatabaseEngineComp::GetDatabaseVersion() const
{
	QSqlError sqlError;

	QSqlQuery queryGetRevision = ExecSqlQuery(QByteArrayLiteral(R"(SELECT * FROM "Revisions" ORDER BY Revision DESC LIMIT 1)"), &sqlError);
	if (sqlError.type() != QSqlError::NoError || !queryGetRevision.next()){
		return -1;
	}

	return queryGetRevision.value(0).toInt();
}


QString CDuckDatabaseEngineComp::GetDatabasePath() const
{
	if (!m_dbFilePathCompPtr.IsValid()){
		SendInfoMessageOnce(0, QObject::tr("Database file path was not set. Using an in-memory DuckDB database"));

		return QString();
	}

	return m_dbFilePathCompPtr->GetPath();
}


void CDuckDatabaseEngineComp::CloseDatabase() const
{
	m_driverPtr.reset();

	duckdb_disconnect(&m_connection);
	duckdb_close(&m_database);
}


} // namespace imtduckdb

