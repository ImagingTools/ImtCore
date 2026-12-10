// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauthdb/CUserConnectionDatabaseDelegateComp.h>


// Qt includes
#include <QtCore/QDateTime>

// ACF includes
#include <istd/TInterfacePtr.h>

// ImtCore includes
#include <imtdb/imtdb.h>


namespace imtauthdb
{


static const QString s_userIdColumn = QStringLiteral("UserId");
static const QString s_lastConnectionColumn = QStringLiteral("LastConnection");


// public methods

// reimplemented (imtdb::ISqlDatabaseObjectDelegate)

istd::IChangeableUniquePtr CUserConnectionDatabaseDelegateComp::CreateObjectFromRecord(const QSqlRecord& record, const iprm::IParamsSet* /*dataConfigurationPtr*/) const
{
	if (!m_userConnectionInfoFactCompPtr.IsValid() || !record.contains(s_userIdColumn)){
		return nullptr;
	}

	istd::TUniqueInterfacePtr<imtauth::IUserConnectionInfo> userConnectionInfoPtr = m_userConnectionInfoFactCompPtr.CreateInstance();
	if (!userConnectionInfoPtr.IsValid()){
		return nullptr;
	}

	userConnectionInfoPtr->SetUserId(imtdb::VariantToByteArray(record.value(s_userIdColumn)));

	// Stored as UTC without a time zone: PostgreSQL gives a date-time, SQLite the ISO text
	QDateTime lastConnection = record.value(s_lastConnectionColumn).toDateTime();
	lastConnection.setTimeSpec(Qt::UTC);
	userConnectionInfoPtr->SetLastConnection(lastConnection);

	return userConnectionInfoPtr;
}


imtdb::IDatabaseObjectDelegate::NewObjectQuery CUserConnectionDatabaseDelegateComp::CreateNewObjectQuery(
			const QByteArray& /*typeId*/,
			const QByteArray& proposedObjectId,
			const QString& /*objectName*/,
			const QString& /*objectDescription*/,
			const istd::IChangeable* valuePtr,
			const imtbase::IOperationContext* /*operationContextPtr*/) const
{
	NewObjectQuery retVal;
	if (valuePtr != nullptr){
		retVal.query = CreateUpsertQuery(proposedObjectId, *valuePtr);
	}

	return retVal;
}


QByteArray CUserConnectionDatabaseDelegateComp::CreateDeleteObjectsQuery(
			const imtbase::IObjectCollection& /*collection*/,
			const imtbase::ICollectionInfo::Ids& objectIds,
			const imtbase::IOperationContext* /*operationContextPtr*/) const
{
	if (objectIds.isEmpty()){
		return QByteArray();
	}

	QStringList quotedIds;
	for (const QByteArray& objectId : objectIds){
		quotedIds << QStringLiteral("'%1'").arg(SqlEncode(QString::fromUtf8(objectId)));
	}

	return QStringLiteral(R"(DELETE FROM %1 WHERE "%2" IN (%3);)")
				.arg(imtdb::QuoteIdentifier(QString::fromUtf8(GetTableName())), s_userIdColumn, quotedIds.join(QStringLiteral(", ")))
				.toUtf8();
}


QByteArray CUserConnectionDatabaseDelegateComp::CreateDeleteObjectSetQuery(
			const imtbase::IObjectCollection& /*collection*/,
			const iprm::IParamsSet* /*paramsPtr*/,
			const imtbase::IOperationContext* /*operationContextPtr*/) const
{
	return QByteArray();
}


QByteArray CUserConnectionDatabaseDelegateComp::CreateUpdateObjectQuery(
			const imtbase::IObjectCollection& /*collection*/,
			const QByteArray& objectId,
			const istd::IChangeable& object,
			const imtbase::IOperationContext* /*operationContextPtr*/,
			bool /*useExternDelegate*/) const
{
	return CreateUpsertQuery(objectId, object);
}


QByteArray CUserConnectionDatabaseDelegateComp::CreateRenameObjectQuery(
			const imtbase::IObjectCollection& /*collection*/,
			const QByteArray& /*objectId*/,
			const QString& /*newObjectName*/,
			const imtbase::IOperationContext* /*operationContextPtr*/) const
{
	return QByteArray();
}


QByteArray CUserConnectionDatabaseDelegateComp::CreateDescriptionObjectQuery(
			const imtbase::IObjectCollection& /*collection*/,
			const QByteArray& /*objectId*/,
			const QString& /*description*/,
			const imtbase::IOperationContext* /*operationContextPtr*/) const
{
	return QByteArray();
}


// protected methods

QByteArray CUserConnectionDatabaseDelegateComp::CreateUpsertQuery(const QByteArray& objectId, const istd::IChangeable& object) const
{
	const imtauth::IUserConnectionInfo* userConnectionInfoPtr = dynamic_cast<const imtauth::IUserConnectionInfo*>(&object);
	if (userConnectionInfoPtr == nullptr){
		return QByteArray();
	}

	const QByteArray userId = userConnectionInfoPtr->GetUserId().isEmpty() ? objectId : userConnectionInfoPtr->GetUserId();
	if (userId.isEmpty()){
		return QByteArray();
	}

	const QString tableName = imtdb::QuoteIdentifier(QString::fromUtf8(GetTableName()));

	return QStringLiteral(R"(
				INSERT INTO %1 ("%2", "%3") VALUES ('%4', '%5')
				ON CONFLICT ("%2") DO UPDATE SET "%3" = EXCLUDED."%3"
				WHERE EXCLUDED."%3" > %1."%3";)")
				.arg(
					/*1*/ tableName,
					/*2*/ s_userIdColumn,
					/*3*/ s_lastConnectionColumn,
					/*4*/ SqlEncode(QString::fromUtf8(userId)),
					/*5*/ userConnectionInfoPtr->GetLastConnection().toUTC().toString(Qt::ISODateWithMs))
				.toUtf8();
}


} // namespace imtauthdb


