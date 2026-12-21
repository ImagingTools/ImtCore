// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QByteArray>
#include <QtCore/QByteArrayList>
#include <QtCore/QDateTime>
#include <QtCore/QSet>
#include <QtCore/QString>
#include <QtCore/QTimeZone>
#include <QtCore/QUuid>
#include <QtCore/QVariant>
#include <QtSql/QSqlRecord>

// ImtCore includes
#include <imtdb/imtdb.h>


/**
	Small pieces of SQL that work the same in PostgreSQL and SQLite: UUID IDs are UUIDs in PostgreSQL and text in SQLite,
	times are UTC without a zone.
*/
namespace imtdb::sql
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


} // namespace imtdb::sql


