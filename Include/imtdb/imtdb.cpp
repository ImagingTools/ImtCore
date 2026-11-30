// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtdb/imtdb.h>

// Qt includes
#include <QtCore/QDateTime>
#include <QtCore/QDebug>
#include <QtCore/QFile>
#include <QtCore/QTimeZone>
#include <QtCore/QUuid>
#include <QtCore/QVariant>
#include <QtSql/QSqlError>
#include <QtSql/QSqlQuery>


namespace imtdb
{


QString SqlEncode(const QString& sqlQuery)
{
	QString retVal = sqlQuery;

	return retVal.replace('\'', QStringLiteral("''")).replace(';', '\b');
}


QString GetSqlResourcePath(const IDatabaseEngine& databaseEngine, const QString& fileName)
{
	const QByteArray driverName = databaseEngine.GetDatabaseDriverId();
	const bool isSqlite = driverName.compare(QByteArrayLiteral("QSQLITE"), Qt::CaseInsensitive) == 0;
	const QString prefix = isSqlite ? QStringLiteral(":/SQL/SQLite/") : QStringLiteral(":/SQL/Postgres/");

	return prefix + fileName;
}


QString UtcNow()
{
	return QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs);
}


QString EscapeSql(const QString& value)
{
	QString escaped = value;
	escaped.replace('\'', QStringLiteral("''"));

	return escaped;
}


QStringList SplitSqlStatements(const QString& sqlQuery)
{
	enum State
	{
		S_CODE,
		S_LITERAL,
		S_IDENTIFIER,
		S_LINE_COMMENT,
		S_BLOCK_COMMENT
	};

	QStringList statements;
	QString statement;
	State state = S_CODE;

	const int length = sqlQuery.length();
	for (int i = 0; i < length; ++i){
		const QChar character = sqlQuery.at(i);
		const QChar nextCharacter = (i + 1 < length) ? sqlQuery.at(i + 1) : QChar();

		switch (state){
		case S_CODE:
			if (character == ';'){
				if (!statement.trimmed().isEmpty()){
					statements.append(statement);
				}
				statement.clear();

				continue;
			}

			if (character == '\''){
				state = S_LITERAL;
			}
			else if (character == '"'){
				state = S_IDENTIFIER;
			}
			else if (character == '-' && nextCharacter == '-'){
				state = S_LINE_COMMENT;
			}
			else if (character == '/' && nextCharacter == '*'){
				// Both characters are taken, so "/*/" does not end the comment
				state = S_BLOCK_COMMENT;
				statement.append(character);
				statement.append(nextCharacter);
				++i;

				continue;
			}
			break;

		case S_LITERAL:
		case S_IDENTIFIER:
			if (character == ((state == S_LITERAL) ? '\'' : '"')){
				// A doubled quote is an escaped one and stays inside
				if (nextCharacter == character){
					statement.append(character);
					++i;
				}
				else{
					state = S_CODE;
				}
			}
			break;

		case S_LINE_COMMENT:
			if (character == '\n'){
				state = S_CODE;
			}
			break;

		case S_BLOCK_COMMENT:
			if (character == '*' && nextCharacter == '/'){
				state = S_CODE;
				statement.append(character);
				statement.append(nextCharacter);
				++i;

				continue;
			}
			break;
		}

		statement.append(character);
	}

	if (!statement.trimmed().isEmpty()){
		statements.append(statement);
	}

	return statements;
}


QString QuoteIdentifier(const QString& identifier)
{
	QString escaped = identifier;

	return QStringLiteral(R"("%1")").arg(escaped.replace('"', QStringLiteral(R"("")")));
}


QByteArray VariantToByteArray(const QVariant& value)
{
	if (value.typeId() == QMetaType::QUuid){
		return value.value<QUuid>().toByteArray(QUuid::WithoutBraces);
	}

	return value.toByteArray();
}


QString SqlValue(const QString& value, bool useDefaultIfEmpty)
{
	if (value.isEmpty()){
		return useDefaultIfEmpty ? DEFAULT_DATA_LITERAL : NULL_DATA_LITERAL;
	}

	return SqlEncode(value).prepend('\'').append('\'');
}


QString SqlValue(int value, bool useDefaultIfEmpty)
{
	if (value == 0){
		return useDefaultIfEmpty ? DEFAULT_DATA_LITERAL : NULL_DATA_LITERAL;
	}

	return QString::number(value);
}


QString SqlValue(double value, bool useDefaultIfEmpty)
{
	if (value == 0.0){
		return useDefaultIfEmpty ? DEFAULT_DATA_LITERAL : NULL_DATA_LITERAL;
	}

	return QString::number(value);
}


static QDateTime AddTimeUnits(const QDateTime& time, imtbase::ITimeFilterParam::TimeUnit unit, int count)
{
	switch (unit){
	case imtbase::ITimeFilterParam::TU_HOUR:
		return time.addSecs(qint64(count) * 3600);
	case imtbase::ITimeFilterParam::TU_DAY:
		return time.addDays(count);
	case imtbase::ITimeFilterParam::TU_WEEK:
		return time.addDays(qint64(count) * 7);
	case imtbase::ITimeFilterParam::TU_MONTH:
		return time.addMonths(count);
	case imtbase::ITimeFilterParam::TU_YEAR:
		return time.addYears(count);
	default:
		return time;
	}
}


static QDateTime GetTimeUnitStart(const QDateTime& time, imtbase::ITimeFilterParam::TimeUnit unit)
{
	const QDate date = time.date();

	switch (unit){
	case imtbase::ITimeFilterParam::TU_HOUR:
		return QDateTime(date, QTime(time.time().hour(), 0), QTimeZone::UTC);
	case imtbase::ITimeFilterParam::TU_DAY:
		return QDateTime(date, QTime(0, 0), QTimeZone::UTC);
	case imtbase::ITimeFilterParam::TU_WEEK:
		return QDateTime(date.addDays(1 - date.dayOfWeek()), QTime(0, 0), QTimeZone::UTC);
	case imtbase::ITimeFilterParam::TU_MONTH:
		return QDateTime(QDate(date.year(), date.month(), 1), QTime(0, 0), QTimeZone::UTC);
	case imtbase::ITimeFilterParam::TU_YEAR:
		return QDateTime(QDate(date.year(), 1, 1), QTime(0, 0), QTimeZone::UTC);
	default:
		return time;
	}
}


void GetTimeFilterBounds(const imtbase::ITimeFilterParam& timeFilter, const QDateTime& now, QDateTime& begin, QDateTime& end)
{
	begin = QDateTime();
	end = QDateTime();

	const imtbase::ITimeFilterParam::TimeUnit unit = timeFilter.GetTimeUnit();
	if (unit == imtbase::ITimeFilterParam::TU_CUSTOM){
		const imtbase::CTimeRange timeRange = timeFilter.GetTimeRange();
		if (timeRange.GetBeginTime().isValid()){
			begin = QDateTime(timeRange.GetBeginTime().date(), QTime(0, 0), QTimeZone::UTC);
		}

		if (timeRange.GetEndTime().isValid()){
			end = QDateTime(timeRange.GetEndTime().date().addDays(1), QTime(0, 0), QTimeZone::UTC);
		}

		return;
	}

	switch (timeFilter.GetInterpretationMode()){
	case imtbase::ITimeFilterParam::IM_FOR:
		begin = AddTimeUnits(now, unit, -qMax(1, timeFilter.GetUnitMultiplier()));
		break;
	case imtbase::ITimeFilterParam::IM_CURRENT:
		begin = GetTimeUnitStart(now, unit);
		break;
	case imtbase::ITimeFilterParam::IM_LAST:
		end = GetTimeUnitStart(now, unit);
		begin = AddTimeUnits(end, unit, -1);
		break;
	}
}


bool AddColumnIfMissing(
			const IDatabaseEngine& databaseEngine,
			const QString& tableName,
			const QString& columnName,
			const QString& columnType,
			const QString& defaultValue)
{
	const QByteArray driverId = databaseEngine.GetDatabaseDriverId();
	const bool isSqlite = driverId.compare(QByteArrayLiteral("QSQLITE"), Qt::CaseInsensitive) == 0;

	// DuckDB takes no constraint in ADD COLUMN
	const bool isDuckDb = driverId.contains("DUCK");
	QString definition = columnType;
	if (!defaultValue.isEmpty()){
		definition += isDuckDb ? QStringLiteral(" DEFAULT %1").arg(defaultValue) : QStringLiteral(" NOT NULL DEFAULT %1").arg(defaultValue);
	}

	// SQLite has no ADD COLUMN IF NOT EXISTS
	if (isSqlite){
		QSqlError columnsError;
		QSqlQuery columnsQuery = databaseEngine.ExecSqlQuery(QStringLiteral("PRAGMA table_info(%1)").arg(tableName).toUtf8(), &columnsError);
		if (columnsError.type() != QSqlError::NoError || !columnsQuery.isActive()){
			return false;
		}

		bool hasColumn = false;
		while (columnsQuery.next()){
			hasColumn = hasColumn || columnsQuery.value(QStringLiteral("name")).toString() == columnName;
		}
		columnsQuery.finish();

		if (hasColumn){
			return true;
		}

		QSqlError alterError;
		databaseEngine.ExecSqlQuery(QStringLiteral(R"(ALTER TABLE %1 ADD COLUMN "%2" %3)").arg(tableName, columnName, definition).toUtf8(), &alterError);

		return alterError.type() == QSqlError::NoError;
	}

	QSqlError alterError;
	databaseEngine.ExecSqlQuery(QStringLiteral(R"(ALTER TABLE %1 ADD COLUMN IF NOT EXISTS "%2" %3)").arg(tableName, columnName, definition).toUtf8(), &alterError);

	return alterError.type() == QSqlError::NoError;
}


namespace
{


bool ExecUpgradeStatement(const IDatabaseEngine& databaseEngine, const QString& statement)
{
	QSqlError sqlError;
	databaseEngine.ExecSqlQuery(statement.toUtf8(), &sqlError);
	if (sqlError.type() != QSqlError::NoError){
		qWarning() << "Upgrade of the document shares failed:" << statement << sqlError.text();

		return false;
	}

	return true;
}


bool HasColumn(const IDatabaseEngine& databaseEngine, const QString& tableName, const QString& columnName, bool isSqlite)
{
	// SQLite takes a quoted name of no column for a text, so only its list of the columns tells
	if (isSqlite){
		QSqlError columnsError;
		QSqlQuery columnsQuery = databaseEngine.ExecSqlQuery(QStringLiteral("PRAGMA table_info(%1)").arg(tableName).toUtf8(), &columnsError);
		bool hasColumn = false;
		while (columnsError.type() == QSqlError::NoError && columnsQuery.next()){
			hasColumn = hasColumn || columnsQuery.value(QStringLiteral("name")).toString() == columnName;
		}
		columnsQuery.finish();

		return hasColumn;
	}

	QSqlError sqlError;
	QSqlQuery query = databaseEngine.ExecSqlQuery(QStringLiteral(R"(SELECT "%1" FROM %2 WHERE 1 = 0)").arg(columnName, tableName).toUtf8(), &sqlError);
	query.finish();

	return sqlError.type() == QSqlError::NoError;
}


// SQLite keeps the uniqueness of the table in its definition: the table is made anew from the current script
bool RebuildSqliteDocumentSharesTable(const IDatabaseEngine& databaseEngine, const QString& tableName)
{
	QString plainName = tableName;
	plainName.remove('"');

	QSqlError definitionError;
	QSqlQuery definitionQuery = databaseEngine.ExecSqlQuery(
				QStringLiteral("SELECT sql FROM sqlite_master WHERE type = 'table' AND name = '%1'").arg(SqlEncode(plainName)).toUtf8(), &definitionError);
	if (definitionError.type() != QSqlError::NoError || !definitionQuery.next()){
		return false;
	}

	QString definition = definitionQuery.value(0).toString();
	definitionQuery.finish();
	definition.remove(' ').remove('\t').remove('\n').remove('\r');
	if (!definition.contains(QStringLiteral(R"(UNIQUE("EntityId","TargetTenantId"))"))){
		return true;
	}

	QFile scriptFile(GetSqlResourcePath(databaseEngine, QStringLiteral("CreateDocumentSharesTable.sql")));
	if (!scriptFile.open(QFile::ReadOnly)){
		qWarning() << "Upgrade of the document shares failed: the creation script could not be read";

		return false;
	}

	QString script = QString::fromUtf8(scriptFile.readAll());
	script.replace(QStringLiteral(R"("DocumentShares")"), QStringLiteral(R"("%1")").arg(plainName));

	const QString oldTableName = QStringLiteral(R"("%1_Upgrade")").arg(plainName);
	const QString columns = QStringLiteral(
				R"("Id", "CollectionId", "EntityId", "EntityName", "OwnerTenantId", "OwnerTenantName", "TargetTenantId", "TargetTenantName", )"
				R"("TargetGroupIds", "DistributionMode", "ContractId", "AccessLevel", "Status", "ValidUntil", "Message", "CreatedByUserId", "CreatedAt", "UpdatedAt")");

	QStringList statements = {
		QStringLiteral(R"(DROP INDEX IF EXISTS "IX_DocumentShares_TargetTenantId_Status")"),
		QStringLiteral(R"(DROP INDEX IF EXISTS "IX_DocumentShares_OwnerTenantId")"),
		QStringLiteral(R"(ALTER TABLE "%1" RENAME TO %2)").arg(plainName, oldTableName)
	};

	for (const QString& statement : script.split(';')){
		if (!statement.trimmed().isEmpty()){
			statements << statement;
		}
	}

	statements << QStringLiteral(R"(INSERT INTO "%1" (%2) SELECT %2 FROM %3)").arg(plainName, columns, oldTableName);
	statements << QStringLiteral(R"(DROP TABLE %1)").arg(oldTableName);

	if (!databaseEngine.BeginTransaction()){
		return false;
	}

	for (const QString& statement : statements){
		if (!ExecUpgradeStatement(databaseEngine, statement)){
			databaseEngine.CancelTransaction();

			return false;
		}
	}

	return databaseEngine.FinishTransaction();
}


} // anonymous namespace


bool UpgradeDocumentSharesTable(const IDatabaseEngine& databaseEngine, const QString& tableName)
{
	const QByteArray driverId = databaseEngine.GetDatabaseDriverId();
	const bool isSqlite = driverId.compare(QByteArrayLiteral("QSQLITE"), Qt::CaseInsensitive) == 0;
	const bool isDuckDb = driverId.contains("DUCK");

	if (!AddColumnIfMissing(databaseEngine, tableName, QStringLiteral("ContractId"), QStringLiteral("TEXT"))){
		return false;
	}

	if (!HasColumn(databaseEngine, tableName, QStringLiteral("DistributionMode"), isSqlite)){
		// The shares made before the distribution: the target groups were the only restriction
		if (		!AddColumnIfMissing(databaseEngine, tableName, QStringLiteral("DistributionMode"), QStringLiteral("INTEGER"), QStringLiteral("1")) ||
					!ExecUpgradeStatement(databaseEngine, QStringLiteral(R"(UPDATE %1 SET "DistributionMode" = 2 WHERE "TargetGroupIds" <> '')").arg(tableName))){
			return false;
		}
	}

	if (isSqlite){
		return RebuildSqliteDocumentSharesTable(databaseEngine, tableName);
	}

	// DuckDB keeps the uniqueness the table was made with
	if (isDuckDb){
		return true;
	}

	// The index lives in the schema of its table
	return ExecUpgradeStatement(databaseEngine, QStringLiteral(R"(ALTER TABLE %1 DROP CONSTRAINT IF EXISTS "UQ_DocumentShares_Entity_Target")").arg(tableName))
				&& ExecUpgradeStatement(databaseEngine, QStringLiteral(R"(CREATE UNIQUE INDEX IF NOT EXISTS "UX_DocumentShares_Entity_Target_Contract" ON %1 ("EntityId", "TargetTenantId", COALESCE("ContractId", '')))").arg(tableName))
				&& ExecUpgradeStatement(databaseEngine, QStringLiteral(R"(CREATE INDEX IF NOT EXISTS "IX_DocumentShares_ContractId_EntityId" ON %1 ("ContractId", "EntityId"))").arg(tableName));
}


} // namespace imtdb