// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtchatdb/CMessageStatusDbDelegateComp.h>

// Qt includes
#include <QtCore/QUuid>
#include <QtSql/QSqlRecord>

// ImtCore includes
#include <imtdb/CDatabaseEngineComp.h>
#include <imtdb/imtdb.h>


namespace imtchatdb
{


istd::IChangeableUniquePtr CMessageStatusDbDelegateComp::CreateObjectFromRecord(
		const QSqlRecord& /*record*/,
		const iprm::IParamsSet* /*dataConfigurationPtr*/) const
{
	// MessageStatus records are not directly mapped to domain objects.
	return nullptr;
}


imtdb::IDatabaseObjectDelegate::NewObjectQuery CMessageStatusDbDelegateComp::CreateNewObjectQuery(
		const QByteArray& /*typeId*/,
		const QByteArray& /*proposedObjectId*/,
		const QString& /*objectName*/,
		const QString& /*objectDescription*/,
		const istd::IChangeable* /*valuePtr*/,
		const imtbase::IOperationContext* /*operationContextPtr*/) const
{
	return NewObjectQuery();
}


QByteArray CMessageStatusDbDelegateComp::CreateUpsertStatusQuery(
		const QByteArray& messageId,
		const QByteArray& userId,
		int status) const
{
	if (messageId.isEmpty() || userId.isEmpty()){
		return QByteArray();
	}

	if (IsSqliteDriver()){
		// SQLite uses INSERT OR REPLACE with a generated ID
		const QString newId = QUuid::createUuid().toString(QUuid::WithoutBraces);
		return QString(
			"INSERT OR REPLACE INTO \"MessageStatus\" (\"Id\", \"MessageId\", \"UserId\", \"Status\") "
			"VALUES('%1', '%2', '%3', %4);")
			.arg(
						newId,
						imtdb::EscapeSql(QString::fromUtf8(messageId)),
						imtdb::EscapeSql(QString::fromUtf8(userId)),
						QString::number(status))
			.toUtf8();
	}

	// PostgreSQL upsert via ON CONFLICT
	return QString(
		"INSERT INTO \"MessageStatus\" (\"MessageId\", \"UserId\", \"Status\") "
		"VALUES('%1', '%2', %3) "
		"ON CONFLICT (\"MessageId\", \"UserId\") DO UPDATE SET \"Status\"=%3, \"UpdatedAt\"=NOW();")
		.arg(
					imtdb::EscapeSql(QString::fromUtf8(messageId)),
					imtdb::EscapeSql(QString::fromUtf8(userId)),
					QString::number(status))
		.toUtf8();
}


} // namespace imtchatdb
