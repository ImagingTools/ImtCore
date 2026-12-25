// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtduckdb/CDuckConnectionEngine.h>


// Qt includes
#include <QtCore/QFile>
#include <QtCore/QLoggingCategory>

// ImtCore includes
#include <imtduckdb/CDuckAppender.h>
#include <imtduckdb/CDuckSqlResult.h>
#include <imtduckdb/CDuckTableOperations.h>


namespace imtduckdb
{


CDuckConnectionEngine::CDuckConnectionEngine(duckdb_connection connection)
	:m_connection(connection),
	m_driverPtr(std::make_unique<CDuckSqlDriver>(connection))
{
}


CDuckConnectionEngine::~CDuckConnectionEngine()
{
	m_driverPtr.reset();

	duckdb_disconnect(&m_connection);
}


// reimplemented (imtduckdb::IDuckConnection)

std::unique_ptr<IDuckAppender> CDuckConnectionEngine::CreateAppender(
			const QString& tableName,
			const QString& schemaName,
			QString* errorMessagePtr)
{
	return CDuckAppender::Create(m_connection, tableName, schemaName, errorMessagePtr);
}


bool CDuckConnectionEngine::SwapTable(
			const QString& liveTableName,
			const QString& shadowTableName,
			QString* errorMessagePtr)
{
	return CDuckTableOperations::SwapTable(*this, m_isTransactionActive, liveTableName, shadowTableName, errorMessagePtr);
}


// reimplemented (imtdb::IDatabaseEngine)

bool CDuckConnectionEngine::BeginTransaction() const
{
	const bool retVal = m_driverPtr->ExecuteStatement("BEGIN TRANSACTION");
	m_isTransactionActive = m_isTransactionActive || retVal;

	return retVal;
}


bool CDuckConnectionEngine::FinishTransaction() const
{
	const bool retVal = m_driverPtr->ExecuteStatement("COMMIT");
	m_isTransactionActive = false;

	return retVal;
}


bool CDuckConnectionEngine::CancelTransaction() const
{
	const bool retVal = m_driverPtr->ExecuteStatement("ROLLBACK");
	m_isTransactionActive = false;

	return retVal;
}


bool CDuckConnectionEngine::IsTransactionActive() const
{
	return m_isTransactionActive;
}


QByteArray CDuckConnectionEngine::GetDatabaseDriverId() const
{
	return QByteArrayLiteral("DUCKDB");
}


QSqlQuery CDuckConnectionEngine::ExecSqlQuery(const QByteArray& queryString, QSqlError* sqlErrorPtr, bool isForwardOnly) const
{
	QSqlQuery retVal(new CDuckSqlResult(m_driverPtr.get(), m_connection));

	retVal.setForwardOnly(isForwardOnly);

	bool success = retVal.exec(queryString);

	const QSqlError queryError = retVal.lastError();
	if (sqlErrorPtr != nullptr){
		*sqlErrorPtr = queryError;
	}

	if (!success){
		qCritical() << __FILE__ << __LINE__
					<< "\n\t| what(): Database query failed"
					<< "\n\t| Error" << queryError.text()
					<< "\n\t| SQL-statement" << queryString;
	}

	return retVal;
}


QSqlQuery CDuckConnectionEngine::ExecSqlQuery(
			const QByteArray& queryString,
			const QVariantMap& bindValues,
			QSqlError* sqlErrorPtr,
			bool isForwardOnly) const
{
	QSqlQuery retVal(new CDuckSqlResult(m_driverPtr.get(), m_connection));

	retVal.setForwardOnly(isForwardOnly);
	retVal.prepare(queryString);

	for (auto value = bindValues.cbegin(); value != bindValues.cend(); ++ value){
		retVal.bindValue(value.key(), *value);
	}

	retVal.exec();

	const QSqlError queryError = retVal.lastError();
	if (sqlErrorPtr != nullptr){
		*sqlErrorPtr = queryError;
	}

	if (queryError.type() != QSqlError::NoError){
		qCritical() << __FILE__ << __LINE__
					<< "\n\t| what(): sqlError Occured"
					<< "\n\t| Query error" << queryError.text()
					<< "\n\t| Executed query" << queryString
					<< "\n\t| Bind Values" << bindValues;
	}

	return retVal;
}


QSqlQuery CDuckConnectionEngine::ExecSqlQueryFromFile(const QString& filePath, QSqlError* sqlErrorPtr, bool isForwardOnly) const
{
	QFile sqlQueryFile(filePath);
	if (!sqlQueryFile.open(QFile::ReadOnly)){
		qCritical() << __FILE__ << __LINE__
					<< "\n\t| what(): Could not open SQL file"
					<< "\n\t| File path" << filePath
					<< "\n\t| Error" << sqlQueryFile.errorString();

		return QSqlQuery();
	}

	const QByteArray queryString = sqlQueryFile.readAll();

	sqlQueryFile.close();

	return ExecSqlQuery(queryString, sqlErrorPtr, isForwardOnly);
}


QSqlQuery CDuckConnectionEngine::ExecSqlQueryFromFile(
			const QString& filePath,
			const QVariantMap& bindValues,
			QSqlError* sqlErrorPtr,
			bool isForwardOnly) const
{
	QFile sqlQueryFile(filePath);
	if (!sqlQueryFile.open(QFile::ReadOnly)){
		qCritical() << __FILE__ << __LINE__
					<< "\n\t| what(): Could not open SQL file"
					<< "\n\t| File path" << filePath
					<< "\n\t| Error" << sqlQueryFile.errorString();

		return QSqlQuery();
	}

	const QByteArray queryString = sqlQueryFile.readAll();

	sqlQueryFile.close();

	return ExecSqlQuery(queryString, bindValues, sqlErrorPtr, isForwardOnly);
}


} // namespace imtduckdb

