// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtdb/CParamsSetSqliteFile.h>


// Qt includes
#include <QtCore/QFile>
#include <QtCore/QUuid>
#include <QtSql/QSqlError>

// ImtCore includes
#include <imtdb/imtdb.h>


namespace imtdb
{


namespace
{


/// Version of the tables, the 'user_version' of the file
constexpr int s_tablesVersion = 1;


} // anonymous namespace


// public methods

CParamsSetSqliteFile::CParamsSetSqliteFile(const QString& filePath)
	:m_connectionName(QUuid::createUuid().toString())
{
	QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), m_connectionName).setDatabaseName(filePath);
}


CParamsSetSqliteFile::~CParamsSetSqliteFile()
{
	QSqlDatabase::database(m_connectionName, false).close();
	QSqlDatabase::removeDatabase(m_connectionName);
}


bool CParamsSetSqliteFile::Read(CStoredParamsSet& paramsSet, QString& errorMessage) const
{
	QSqlDatabase database;
	if (!Open(database, errorMessage)){
		return false;
	}

	// The transaction gives one state of the file for all queries, it ends with the connection
	QSqlQuery query(database);

	return		Execute(query, QStringLiteral("BEGIN"), errorMessage) &&
				ReadTablesVersion(query, errorMessage) &&
				ReadValues(query, paramsSet, errorMessage) &&
				ReadLinks(query, paramsSet, errorMessage);
}


bool CParamsSetSqliteFile::Write(const CStoredParamsSet& paramsSet, QString& errorMessage) const
{
	QSqlDatabase database;
	if (!Open(database, errorMessage)){
		return false;
	}

	QSqlQuery query(database);
	if (!Execute(query, QStringLiteral("BEGIN IMMEDIATE"), errorMessage)){
		return false;
	}

	const bool isWritten =
				CreateTables(query, errorMessage) &&
				WriteValues(query, paramsSet.GetValues(), errorMessage) &&
				WriteLinks(query, paramsSet.GetLinks(), errorMessage) &&
				Execute(query, QStringLiteral("COMMIT"), errorMessage);
	if (!isWritten){
		QString rollbackErrorMessage;
		Execute(query, QStringLiteral("ROLLBACK"), rollbackErrorMessage);
	}

	return isWritten;
}


// private methods

bool CParamsSetSqliteFile::Open(QSqlDatabase& database, QString& errorMessage) const
{
	database = QSqlDatabase::database(m_connectionName, false);
	if (!database.isOpen() && !database.open()){
		errorMessage = database.lastError().text();

		return false;
	}

	return true;
}


// private static methods

bool CParamsSetSqliteFile::ReadTablesVersion(QSqlQuery& query, QString& errorMessage)
{
	if (!Execute(query, QStringLiteral("PRAGMA user_version"), errorMessage)){
		return false;
	}

	const int tablesVersion = query.next() ? query.value(0).toInt() : 0;
	if (tablesVersion != s_tablesVersion){
		errorMessage = QStringLiteral("version %1 of the parameter tables is not known").arg(tablesVersion);

		return false;
	}

	return true;
}


bool CParamsSetSqliteFile::ReadValues(QSqlQuery& query, CStoredParamsSet& paramsSet, QString& errorMessage)
{
	if (!Execute(query, QStringLiteral(R"(SELECT "Id", "TypeId", "TypeVersion", "Value" FROM "Parameters")"), errorMessage)){
		return false;
	}

	while (query.next()){
		paramsSet.AddValue(
					query.value(0).toString(),
					CStoredParamValue(query.value(1).toString().toUtf8(), query.value(2).toInt(), query.value(3).toString()));
	}

	return true;
}


bool CParamsSetSqliteFile::ReadLinks(QSqlQuery& query, CStoredParamsSet& paramsSet, QString& errorMessage)
{
	if (!Execute(query, QStringLiteral(R"(SELECT "ParentId", "ParameterId", "ChildId", "Kind" FROM "ParameterLinks")"), errorMessage)){
		return false;
	}

	while (query.next()){
		paramsSet.AddLink(
					CStoredParamsSet::PlaceId(query.value(0).toString(), query.value(1).toString().toUtf8()),
					{query.value(2).toString(), query.value(3).toString() == QLatin1StringView("Composition")});
	}

	return true;
}


bool CParamsSetSqliteFile::CreateTables(QSqlQuery& query, QString& errorMessage)
{
	QFile scriptFile(QStringLiteral(":/SQL/SQLite/CreateParameterTables.sql"));
	if (!scriptFile.open(QIODevice::ReadOnly)){
		errorMessage = QStringLiteral("the script '%1' cannot be opened").arg(scriptFile.fileName());

		return false;
	}

	const QStringList statements = SplitSqlStatements(QString::fromUtf8(scriptFile.readAll()));
	for (const QString& statement : statements){
		if (!Execute(query, statement, errorMessage)){
			return false;
		}
	}

	return Execute(query, QStringLiteral("PRAGMA user_version = %1").arg(s_tablesVersion), errorMessage);
}


bool CParamsSetSqliteFile::WriteValues(QSqlQuery& query, const CStoredParamsSet::Values& values, QString& errorMessage)
{
	for (CStoredParamsSet::Values::const_iterator iter = values.constBegin(); iter != values.constEnd(); ++iter){
		if (!Execute(
					query,
					QStringLiteral(R"(INSERT INTO "Parameters"("Id", "TypeId", "TypeVersion", "Value") VALUES(:Id, :TypeId, :TypeVersion, :Value))"),
					errorMessage,
					{
						{QStringLiteral(":Id"), iter.key()},
						{QStringLiteral(":TypeId"), QString::fromUtf8(iter->GetTypeId())},
						{QStringLiteral(":TypeVersion"), iter->GetVersion()},
						{QStringLiteral(":Value"), iter->GetJson()}})){
			return false;
		}
	}

	return true;
}


bool CParamsSetSqliteFile::WriteLinks(QSqlQuery& query, const CStoredParamsSet::Links& links, QString& errorMessage)
{
	for (CStoredParamsSet::Links::const_iterator iter = links.constBegin(); iter != links.constEnd(); ++iter){
		if (!Execute(
					query,
					QStringLiteral(R"(INSERT INTO "ParameterLinks"("ParentId", "ParameterId", "ChildId", "Kind") VALUES(:ParentId, :ParameterId, :ChildId, :Kind))"),
					errorMessage,
					{
						{QStringLiteral(":ParentId"), iter.key().first},
						{QStringLiteral(":ParameterId"), QString::fromUtf8(iter.key().second)},
						{QStringLiteral(":ChildId"), iter->childPath},
						{QStringLiteral(":Kind"), iter->isOwner ? QStringLiteral("Composition") : QStringLiteral("Aggregation")}})){
			return false;
		}
	}

	return true;
}


bool CParamsSetSqliteFile::Execute(QSqlQuery& query, const QString& statement, QString& errorMessage, const QVariantMap& bindValues)
{
	bool isExecuted = query.prepare(statement);

	for (QVariantMap::const_iterator iter = bindValues.constBegin(); iter != bindValues.constEnd(); ++iter){
		query.bindValue(iter.key(), iter.value());
	}

	isExecuted = isExecuted && query.exec();
	if (!isExecuted){
		errorMessage = query.lastError().text();
	}

	return isExecuted;
}


} // namespace imtdb


