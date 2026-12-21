// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QByteArray>
#include <QtCore/QDateTime>
#include <QtCore/QSet>
#include <QtCore/QString>
#include <QtCore/QTimeZone>
#include <QtCore/QUuid>
#include <QtCore/QVariant>
#include <QtSql/QSqlRecord>

// ImtCore includes
#include <imtauth/ContractState.h>
#include <imtdb/imtdb.h>


/**
	Pieces of the SQL the tables of the users and the organizations share in PostgreSQL and SQLite:
	their IDs are UUIDs in PostgreSQL and text in SQLite, their times UTC without a zone.
*/
namespace imtauthdb::authsql
{


/// The time of a column as ISO text with milliseconds, or the stored text when it is not a time
inline QString RecordDateTimeToString(const QSqlRecord& record, const char* field)
{
	if (!record.contains(field)){
		return QString();
	}

	const QVariant value = record.value(field);
	const QDateTime dateTime = value.toDateTime();

	return dateTime.isValid() ? dateTime.toString(Qt::ISODateWithMs) : value.toString();
}


/// A quoted SQL literal, or NULL for an empty text
inline QString NullableSqlText(const QString& value)
{
	if (value.isEmpty()){
		return imtdb::NULL_DATA_LITERAL;
	}

	return QStringLiteral("'%1'").arg(imtdb::EscapeSql(value));
}


inline bool IsUuid(const QByteArray& id)
{
	return !QUuid::fromString(QString::fromUtf8(id)).isNull();
}


inline QString Table(const QByteArray& tableName)
{
	return QStringLiteral(R"("%1")").arg(QString::fromUtf8(tableName));
}


/// A UUID column as text, to compare with the text IDs of the other tables
inline QString AsText(const QString& column, bool isPostgres)
{
	return isPostgres ? column + QStringLiteral("::text") : column;
}


/**
	The key a list of names is sorted by. PostgreSQL compares the lower-case text by its code points: the linguistic
	collation of the database costs several times more on a list of 100 000 names, and the order differs only in letters
	outside the alphabetic order of their code points, e.g. the Russian "ё".
*/
inline QString NameSortKey(const QString& textExpression, bool isPostgres)
{
	return isPostgres ? QStringLiteral(R"(lower(%1) COLLATE "C")").arg(textExpression) : QStringLiteral("lower(%1)").arg(textExpression);
}


/**
	The name of a user as the lists of users show it, read from its current row: the name of an active user, the ID of
	a user without a name or of a removed one. The alias names the row of the table of the users; without one the columns
	are named alone, as in the index on the table.
*/
inline QString UserName(const QString& alias, bool isPostgres)
{
	const QString prefix = alias.isEmpty() ? QString() : alias + QStringLiteral(".");
	const QString userId = AsText(prefix + QStringLiteral(R"("DocumentId")"), isPostgres);

	return QStringLiteral(R"(CASE WHEN %1"State" = 'Active' THEN COALESCE(NULLIF(%1"Name", ''), %2) ELSE %2 END)").arg(prefix, userId);
}


/**
	The key a list of users is sorted by. The table of the users keeps an index on it for its current rows, active or
	removed (CUserDatabaseDelegateComp): a list sorted so reads its portion along the index instead of sorting every row.
*/
inline QString UserNameKey(const QString& alias, bool isPostgres)
{
	return NameSortKey(UserName(alias, isPostgres), isPostgres);
}


/// A text column as a UUID; a text that is no UUID gives NULL instead of failing the whole query
inline QString AsUuid(const QString& textColumn, bool isPostgres)
{
	if (!isPostgres){
		return textColumn;
	}

	return QStringLiteral(R"((CASE WHEN %1 ~* '^[0-9a-f]{8}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{12}$' THEN CAST(%1 AS uuid) END))").arg(textColumn);
}


inline QString TimeLiteral(const QDateTime& time)
{
	return imtdb::SqlLiteral(time.toUTC().toString(Qt::ISODateWithMs));
}


/// The IDs once each, in their order and without empty ones: a list can have tens of thousands of them
inline QByteArrayList UniqueIds(const QByteArrayList& ids)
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


inline QString Literal(const QByteArray& value)
{
	return imtdb::SqlLiteral(QString::fromUtf8(value));
}


/// LIMIT and OFFSET of a portion; a count below 0 reads to the end
inline QString Portion(int offset, int count, bool isPostgres)
{
	offset = qMax(0, offset);
	if (count > 0){
		return QStringLiteral(" LIMIT %1 OFFSET %2").arg(count).arg(offset);
	}

	if (offset > 0){
		// SQLite takes no OFFSET without a LIMIT
		return isPostgres ? QStringLiteral(" OFFSET %1").arg(offset) : QStringLiteral(" LIMIT -1 OFFSET %1").arg(offset);
	}

	return QString();
}


/// A time as PostgreSQL gives it, without a zone, or as SQLite keeps the text it was written as: both are UTC
inline QDateTime ReadTime(const QVariant& value)
{
	if (value.isNull()){
		return QDateTime();
	}

	QDateTime retVal = (value.metaType().id() == QMetaType::QDateTime)
				? value.toDateTime()
				: QDateTime::fromString(value.toString(), Qt::ISODateWithMs);
	if (!retVal.isValid()){
		retVal = QDateTime::fromString(value.toString(), Qt::ISODate);
	}

	if (retVal.isValid() && retVal.timeSpec() == Qt::LocalTime){
		retVal.setTimeZone(QTimeZone::UTC);
	}

	return retVal;
}


/**
	The state of a contract at a time, from the columns of the table of the contracts: the stored state is the one of
	its last change, the schedule saved with it tells what its dates made of it since. A row without a schedule keeps
	its stored state.
	\param alias		The table with its dot, e.g. "contract.", or empty.
	\param timeLiteral	The time as TimeLiteral gives it.
*/
inline QString ContractStateAt(const QString& alias, const QString& timeLiteral)
{
	const QString signedState = QString::number(int(imtauth::CS_SIGNED));
	const QString activeState = QString::number(int(imtauth::CS_ACTIVE));

	return QStringLiteral(
				R"((CASE WHEN %1"State" NOT IN (%2, %3) THEN %1"State" )"
				R"(WHEN %1"EndsAt" IS NOT NULL AND %1"EndsAt" <= %4 THEN %1"EndState" )"
				R"(WHEN %1"StartsAt" IS NULL THEN %1"State" WHEN %1"StartsAt" > %4 THEN %2 ELSE %3 END))")
				.arg(alias, signedState, activeState, timeLiteral);
}


/// The states of the list, for an IN condition
inline QString StateList(std::initializer_list<imtauth::ContractState> states)
{
	QStringList values;
	for (imtauth::ContractState state : states){
		values.append(QString::number(int(state)));
	}

	return values.join(QStringLiteral(", "));
}


} // namespace imtauthdb::authsql


