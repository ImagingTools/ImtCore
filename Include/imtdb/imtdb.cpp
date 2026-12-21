// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtdb/imtdb.h>


// Qt includes
#include <QtCore/QDateTime>
#include <QtCore/QRegularExpression>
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


QString CreateContainsIgnoringCaseCondition(const QString& columnExpression, const QString& text)
{
	QString pattern = text.toLower();
	pattern.replace('!', QStringLiteral("!!"));
	pattern.replace('%', QStringLiteral("!%"));
	pattern.replace('_', QStringLiteral("!_"));

	// A condition is selected by, never split: a ';' stays as it is, the quotes only are escaped
	return QStringLiteral("LOWER(%1) LIKE '%%2%' ESCAPE '!'").arg(columnExpression, EscapeSql(pattern));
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


QString RedactSqlForLog(const QString& sqlQuery)
{
	static const QRegularExpression s_hexExpression(QStringLiteral("[0-9a-fA-F]{32,}"));

	QString retVal;
	retVal.reserve(sqlQuery.length());

	const int length = sqlQuery.length();
	int i = 0;
	while (i < length){
		const QChar character = sqlQuery.at(i);

		// An identifier is copied as it is, so a quote in it does not start a literal
		if (character == '"'){
			const int end = sqlQuery.indexOf('"', i + 1);
			const int next = (end < 0) ? length : end + 1;
			retVal.append(sqlQuery.mid(i, next - i));
			i = next;

			continue;
		}

		if (character != '\''){
			retVal.append(character);
			++i;

			continue;
		}

		// A literal; a doubled quote is an escaped one and stays inside
		QString literal;
		int index = i + 1;
		while (index < length){
			if (sqlQuery.at(index) == '\''){
				if (index + 1 < length && sqlQuery.at(index + 1) == '\''){
					literal.append('\'');
					index += 2;

					continue;
				}

				break;
			}

			literal.append(sqlQuery.at(index));
			++index;
		}

		const bool isSensitive = literal.length() > 40 || literal.contains('$') || s_hexExpression.match(literal).hasMatch();
		if (isSensitive){
			retVal.append(QStringLiteral("'<redacted: %1 chars>'").arg(literal.length()));
		}
		else{
			retVal.append(sqlQuery.mid(i, qMin(index + 1, length) - i));
		}

		i = index + 1;
	}

	return retVal;
}


QString QuoteIdentifier(const QString& identifier)
{
	QString escaped = identifier;

	return QStringLiteral(R"("%1")").arg(escaped.replace('"', QStringLiteral(R"("")")));
}


QByteArray VariantToByteArray(const QVariant& value)
{
	// A NULL column is no value, whatever its type: a NULL uuid would read as the zero UUID
	if (value.isNull()){
		return QByteArray();
	}

	if (value.typeId() == QMetaType::QUuid){
		const QUuid uuid = value.value<QUuid>();
		return uuid.isNull() ? QByteArray() : uuid.toByteArray(QUuid::WithoutBraces);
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


QString SqlLiteral(const QString& value)
{
	return EscapeSql(value).prepend('\'').append('\'');
}


QString SqlLiteralOrNull(const QString& value)
{
	return value.isEmpty() ? NULL_DATA_LITERAL : SqlLiteral(value);
}


QString SqlValueList(const QByteArrayList& values)
{
	QStringList literals;
	literals.reserve(values.size());
	for (const QByteArray& value : values){
		literals.append(SqlLiteral(QString::fromUtf8(value)));
	}

	return literals.join(',');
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


} // namespace imtdb
