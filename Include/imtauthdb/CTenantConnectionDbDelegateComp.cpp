// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauthdb/CTenantConnectionDbDelegateComp.h>

// Qt includes
#include <QtCore/QDateTime>
#include <QtSql/QSqlRecord>

// ImtCore includes
#include <imtauthdb/AuthSql.h>
#include <imtdb/CDatabaseEngineComp.h>
#include <imtdb/imtdb.h>


namespace imtauthdb
{


istd::IChangeableUniquePtr CTenantConnectionDbDelegateComp::CreateObjectFromRecord(
		const QSqlRecord& record,
		const iprm::IParamsSet* /*dataConfigurationPtr*/) const
{
	if (!m_connectionFactCompPtr.IsValid()){
		return nullptr;
	}

	istd::TUniqueInterfacePtr<imtauth::ITenantConnectionInfo> connPtr = m_connectionFactCompPtr.CreateInstance();
	if (!connPtr.IsValid()){
		return nullptr;
	}

	if (record.contains("Id")){
		connPtr->SetConnectionId(imtdb::VariantToByteArray(record.value("Id")));
	}
	if (record.contains("TenantAId")){
		connPtr->SetTenantAId(imtdb::VariantToByteArray(record.value("TenantAId")));
	}
	if (record.contains("TenantBId")){
		connPtr->SetTenantBId(imtdb::VariantToByteArray(record.value("TenantBId")));
	}
	if (record.contains("Status")){
		connPtr->SetStatus(static_cast<imtauth::ITenantConnectionInfo::ConnectionStatus>(record.value("Status").toInt()));
	}
	connPtr->SetCreatedAt(authsql::RecordDateTimeToString(record, "CreatedAt"));
	connPtr->SetUpdatedAt(authsql::RecordDateTimeToString(record, "UpdatedAt"));

	return connPtr;
}


CTenantConnectionDbDelegateComp::NewObjectQuery CTenantConnectionDbDelegateComp::CreateNewObjectQuery(
		const QByteArray& /*typeId*/,
		const QByteArray& proposedObjectId,
		const QString& /*objectName*/,
		const QString& /*objectDescription*/,
		const istd::IChangeable* valuePtr,
		const imtbase::IOperationContext* /*operationContextPtr*/) const
{
	NewObjectQuery result;

	const imtauth::ITenantConnectionInfo* connPtr = dynamic_cast<const imtauth::ITenantConnectionInfo*>(valuePtr);
	if (connPtr == nullptr){
		return result;
	}

	QString id = imtdb::EscapeSql(QString::fromUtf8(!proposedObjectId.isEmpty() ? proposedObjectId : connPtr->GetConnectionId()));
	QString tenantAId = imtdb::EscapeSql(QString::fromUtf8(connPtr->GetTenantAId()));
	QString tenantBId = imtdb::EscapeSql(QString::fromUtf8(connPtr->GetTenantBId()));
	int status = static_cast<int>(connPtr->GetStatus());
	QString createdAt = !connPtr->GetCreatedAt().isEmpty() ? imtdb::EscapeSql(connPtr->GetCreatedAt()) : imtdb::UtcNow();
	QString updatedAt = imtdb::SqlLiteralOrNull(connPtr->GetUpdatedAt());

	result.query = QString(
		"INSERT INTO \"%1\" (\"Id\", \"TenantAId\", \"TenantBId\", \"Status\", \"CreatedAt\", \"UpdatedAt\") "
		"VALUES ('%2', '%3', '%4', %5, '%6', %7);")
		.arg(*m_tableNameAttrPtr)
		.arg(id)
		.arg(tenantAId)
		.arg(tenantBId)
		.arg(QString::number(status))
		.arg(createdAt)
		.arg(updatedAt).toUtf8();

	return result;
}


QByteArray CTenantConnectionDbDelegateComp::CreateUpdateObjectQuery(
		const imtbase::IObjectCollection& /*collection*/,
		const QByteArray& objectId,
		const istd::IChangeable& object,
		const imtbase::IOperationContext* /*operationContextPtr*/,
		bool /*useExternDelegate*/) const
{
	const imtauth::ITenantConnectionInfo* connPtr = dynamic_cast<const imtauth::ITenantConnectionInfo*>(&object);
	if (connPtr == nullptr){
		return QByteArray();
	}

	return QString(
		"UPDATE \"%1\" SET "
		"\"Status\"=%2, "
		"\"UpdatedAt\"=%3 "
		"WHERE \"Id\"='%4';")
		.arg(*m_tableNameAttrPtr)
		.arg(QString::number(static_cast<int>(connPtr->GetStatus())))
		.arg(imtdb::SqlLiteralOrNull(connPtr->GetUpdatedAt()))
		.arg(imtdb::EscapeSql(QString::fromUtf8(objectId))).toUtf8();
}


} // namespace imtauthdb
