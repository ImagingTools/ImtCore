// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QByteArray>
#include <QtCore/QDateTime>
#include <QtCore/QString>
#include <QtCore/QTimeZone>
#include <QtCore/QUuid>
#include <QtCore/QVariant>

// ImtCore includes
#include <imtdb/imtdb.h>


/**
	Pieces of the SQL the tables of the users and the organizations share in PostgreSQL and SQLite:
	their IDs are UUIDs in PostgreSQL and text in SQLite, their times UTC without a zone.
*/
namespace imtauthdb::authsql
{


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


} // namespace imtauthdb::authsql


