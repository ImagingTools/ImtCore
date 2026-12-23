// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauthdb/CTenantConnectionCodeDbDelegateComp.h>

// Qt includes
#include <QtCore/QDateTime>
#include <QtSql/QSqlRecord>

// ImtCore includes
#include <imtdb/CDatabaseEngineComp.h>
#include <imtdb/imtdb.h>


namespace imtauthdb
{


istd::IChangeableUniquePtr CTenantConnectionCodeDbDelegateComp::CreateObjectFromRecord(
		const QSqlRecord& record,
		const iprm::IParamsSet* /*dataConfigurationPtr*/) const
{
	if (!m_codeFactCompPtr.IsValid()){
		return nullptr;
	}

	istd::TUniqueInterfacePtr<imtauth::ITenantConnectionCodeInfo> codePtr = m_codeFactCompPtr.CreateInstance();
	if (!codePtr.IsValid()){
		return nullptr;
	}

	if (record.contains("TenantId")){
		codePtr->SetTenantId(imtdb::VariantToByteArray(record.value("TenantId")));
	}
	if (record.contains("ConnectionCode")){
		codePtr->SetConnectionCode(record.value("ConnectionCode").toString());
	}
	if (record.contains("AllowConnectionsByCode")){
		codePtr->SetAllowConnectionsByCode(record.value("AllowConnectionsByCode").toBool());
	}
	if (record.contains("CreatedAt")){
		QDateTime dt = record.value("CreatedAt").toDateTime();
		codePtr->SetCreatedAt(dt.isValid() ? dt.toString(Qt::ISODateWithMs) : record.value("CreatedAt").toString());
	}

	return codePtr;
}


CTenantConnectionCodeDbDelegateComp::NewObjectQuery CTenantConnectionCodeDbDelegateComp::CreateNewObjectQuery(
			const QByteArray& /*typeId*/,
			const QByteArray& proposedObjectId,
			const QString& /*objectName*/,
			const QString& /*objectDescription*/,
			const istd::IChangeable* valuePtr,
			const imtbase::IOperationContext* /*operationContextPtr*/) const
{
	NewObjectQuery result;

	const imtauth::ITenantConnectionCodeInfo* codePtr = dynamic_cast<const imtauth::ITenantConnectionCodeInfo*>(valuePtr);
	if (codePtr == nullptr){
		return result;
	}

	QByteArray tenantId = !proposedObjectId.isEmpty() ? proposedObjectId : codePtr->GetTenantId();
	QString id = imtdb::EscapeSql(QString::fromUtf8(tenantId));
	QString connectionCode = imtdb::EscapeSql(codePtr->GetConnectionCode());
	QString allowBool = codePtr->GetAllowConnectionsByCode() ? "TRUE" : "FALSE";
	QString createdAt = !codePtr->GetCreatedAt().isEmpty() ? imtdb::EscapeSql(codePtr->GetCreatedAt()) : imtdb::UtcNow();

	result.query = QString(
	"INSERT INTO \"%1\" (\"TenantId\", \"ConnectionCode\", \"AllowConnectionsByCode\", \"CreatedAt\") "
	"VALUES ('%2', '%3', %4, '%5');")
	.arg(
				*m_tableNameAttrPtr,
				id,
				connectionCode,
				allowBool,
				createdAt).toUtf8();

	return result;
}


QByteArray CTenantConnectionCodeDbDelegateComp::CreateUpdateObjectQuery(
		const imtbase::IObjectCollection& /*collection*/,
		const QByteArray& objectId,
		const istd::IChangeable& object,
		const imtbase::IOperationContext* /*operationContextPtr*/,
		bool /*useExternDelegate*/) const
{
	const imtauth::ITenantConnectionCodeInfo* codePtr = dynamic_cast<const imtauth::ITenantConnectionCodeInfo*>(&object);
	if (codePtr == nullptr){
		return QByteArray();
	}

	return QString(
	"UPDATE \"%1\" SET "
	"\"ConnectionCode\"='%2', "
	"\"AllowConnectionsByCode\"=%3 "
	"WHERE \"TenantId\"='%4';")
	.arg(
				*m_tableNameAttrPtr,
				imtdb::EscapeSql(codePtr->GetConnectionCode()),
				codePtr->GetAllowConnectionsByCode() ? QStringLiteral("TRUE") : QStringLiteral("FALSE"),
				imtdb::EscapeSql(QString::fromUtf8(objectId))).toUtf8();
}


} // namespace imtauthdb
