// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauthdb/CTenantInvitationDbDelegateComp.h>

// Qt includes
#include <QtCore/QDateTime>
#include <QtSql/QSqlError>
#include <QtSql/QSqlQuery>
#include <QtSql/QSqlRecord>

// ImtCore includes
#include <imtdb/CDatabaseEngineComp.h>
#include <imtdb/imtdb.h>
#include <imtbase/imtbase.h>


namespace imtauthdb
{


istd::IChangeableUniquePtr CTenantInvitationDbDelegateComp::CreateObjectFromRecord(
		const QSqlRecord& record,
		const iprm::IParamsSet* /*dataConfigurationPtr*/) const
{
	if (!m_invitationFactCompPtr.IsValid()){
		return nullptr;
	}

	istd::TUniqueInterfacePtr<imtauth::ITenantInvitation> invitationPtr = m_invitationFactCompPtr.CreateInstance();
	if (!invitationPtr.IsValid()){
		return nullptr;
	}

	if (record.contains("Id")){
		invitationPtr->SetInvitationId(imtdb::VariantToByteArray(record.value("Id")));
	}
	if (record.contains("UserId")){
		invitationPtr->SetUserId(imtdb::VariantToByteArray(record.value("UserId")));
	}
	if (record.contains("TenantId")){
		invitationPtr->SetTenantId(imtdb::VariantToByteArray(record.value("TenantId")));
	}
	if (record.contains("Status")){
		invitationPtr->SetStatus(static_cast<imtauth::ITenantInvitation::TenantInvitationStatus>(record.value("Status").toInt()));
	}
	if (record.contains("InvitedByUserId")){
		invitationPtr->SetInvitedByUserId(imtdb::VariantToByteArray(record.value("InvitedByUserId")));
	}
	if (record.contains("RevokedByUserId")){
		invitationPtr->SetRevokedByUserId(imtdb::VariantToByteArray(record.value("RevokedByUserId")));
	}

	invitationPtr->SetCreatedAt(imtdb::RecordDateTimeToString(record, "CreatedAt"));
	invitationPtr->SetUpdatedAt(imtdb::RecordDateTimeToString(record, "UpdatedAt"));
	invitationPtr->SetExpiresAt(imtdb::RecordDateTimeToString(record, "ExpiresAt"));
	invitationPtr->SetAcceptedAt(imtdb::RecordDateTimeToString(record, "AcceptedAt"));
	invitationPtr->SetRejectedAt(imtdb::RecordDateTimeToString(record, "RejectedAt"));
	invitationPtr->SetRevokedAt(imtdb::RecordDateTimeToString(record, "RevokedAt"));
	invitationPtr->SetLastSentAt(imtdb::RecordDateTimeToString(record, "LastSentAt"));

	return invitationPtr;
}


CTenantInvitationDbDelegateComp::NewObjectQuery CTenantInvitationDbDelegateComp::CreateNewObjectQuery(
		const QByteArray& /*typeId*/,
		const QByteArray& proposedObjectId,
		const QString& /*objectName*/,
		const QString& /*objectDescription*/,
		const istd::IChangeable* valuePtr,
		const imtbase::IOperationContext* /*operationContextPtr*/) const
{
	NewObjectQuery result;

	const imtauth::ITenantInvitation* invitationPtr = dynamic_cast<const imtauth::ITenantInvitation*>(valuePtr);
	if (invitationPtr == nullptr){
		return result;
	}

	QString id = imtdb::EscapeSql(QString::fromUtf8(!proposedObjectId.isEmpty() ? proposedObjectId : invitationPtr->GetInvitationId()));
	QString userId = imtdb::EscapeSql(QString::fromUtf8(invitationPtr->GetUserId()));
	QString tenantId = imtdb::EscapeSql(QString::fromUtf8(invitationPtr->GetTenantId()));
	QString invitedByUserId = imtdb::EscapeSql(QString::fromUtf8(invitationPtr->GetInvitedByUserId()));
	QString revokedByUserId = imtdb::SqlLiteralOrNull(QString::fromUtf8(invitationPtr->GetRevokedByUserId()));
	int status = static_cast<int>(invitationPtr->GetStatus());
	QString createdAt = !invitationPtr->GetCreatedAt().isEmpty() ? imtdb::EscapeSql(invitationPtr->GetCreatedAt()) : imtdb::UtcNow();
	QString updatedAt = !invitationPtr->GetUpdatedAt().isEmpty() ? imtdb::EscapeSql(invitationPtr->GetUpdatedAt()) : createdAt;
	QString expiresAt = imtdb::EscapeSql(invitationPtr->GetExpiresAt());
	QString acceptedAt = imtdb::SqlLiteralOrNull(invitationPtr->GetAcceptedAt());
	QString rejectedAt = imtdb::SqlLiteralOrNull(invitationPtr->GetRejectedAt());
	QString revokedAt = imtdb::SqlLiteralOrNull(invitationPtr->GetRevokedAt());
	QString lastSentAt = imtdb::EscapeSql(invitationPtr->GetLastSentAt());

	result.query = QString(
		"INSERT INTO \"%1\" (\"Id\", \"UserId\", \"TenantId\", \"Status\", \"InvitedByUserId\", \"CreatedAt\", \"UpdatedAt\", \"ExpiresAt\", \"AcceptedAt\", \"RejectedAt\", \"RevokedAt\", \"RevokedByUserId\", \"LastSentAt\") "
		"VALUES ('%2', '%3', '%4', %5, '%6', '%7', '%8', '%9', %10, %11, %12, %13, '%14');")
		.arg(
					*m_tableNameAttrPtr,
					id,
					userId,
					tenantId,
					QString::number(status),
					invitedByUserId,
					createdAt,
					updatedAt,
					expiresAt,
					acceptedAt,
					rejectedAt,
					revokedAt,
					revokedByUserId,
					lastSentAt).toUtf8();

	return result;
}


QByteArray CTenantInvitationDbDelegateComp::CreateUpdateObjectQuery(
		const imtbase::IObjectCollection& /*collection*/,
		const QByteArray& objectId,
		const istd::IChangeable& object,
		const imtbase::IOperationContext* /*operationContextPtr*/,
		bool /*useExternDelegate*/) const
{
	const imtauth::ITenantInvitation* invitationPtr = dynamic_cast<const imtauth::ITenantInvitation*>(&object);
	if (invitationPtr == nullptr){
		return QByteArray();
	}

	return QString(
		"UPDATE \"%1\" SET "
		"\"Status\"=%2, "
		"\"UpdatedAt\"='%3', "
		"\"ExpiresAt\"='%4', "
		"\"AcceptedAt\"=%5, "
		"\"RejectedAt\"=%6, "
		"\"RevokedAt\"=%7, "
		"\"RevokedByUserId\"=%8, "
		"\"LastSentAt\"='%9' "
		"WHERE \"Id\"='%10';")
		.arg(
					*m_tableNameAttrPtr,
					QString::number(static_cast<int>(invitationPtr->GetStatus())),
					imtdb::EscapeSql(invitationPtr->GetUpdatedAt()),
					imtdb::EscapeSql(invitationPtr->GetExpiresAt()),
					imtdb::SqlLiteralOrNull(invitationPtr->GetAcceptedAt()),
					imtdb::SqlLiteralOrNull(invitationPtr->GetRejectedAt()),
					imtdb::SqlLiteralOrNull(invitationPtr->GetRevokedAt()),
					imtdb::SqlLiteralOrNull(QString::fromUtf8(invitationPtr->GetRevokedByUserId())),
					imtdb::EscapeSql(invitationPtr->GetLastSentAt()),
					imtdb::EscapeSql(QString::fromUtf8(objectId))).toUtf8();
}


bool CTenantInvitationDbDelegateComp::SetCollectionItemMetaInfoFromRecord(const QSqlRecord& record, idoc::IDocumentMetaInfo& metaInfo) const
{
	if (record.contains("CreatedAt")){
		metaInfo.SetMetaInfo(idoc::IDocumentMetaInfo::MIT_CREATION_TIME, record.value("CreatedAt").toDateTime());
	}
	if (record.contains("UpdatedAt")){
		metaInfo.SetMetaInfo(idoc::IDocumentMetaInfo::MIT_MODIFICATION_TIME, record.value("UpdatedAt").toDateTime());
	}
	return true;
}


// protected methods

// reimplemented (imtdb::CSqlDatabaseObjectDelegateCompBase)

bool CTenantInvitationDbDelegateComp::CreateTableIfNeeded()
{
	if (!BaseClass::CreateTableIfNeeded()){
		return false;
	}

	const QString tableName = QString::fromUtf8(*m_tableNameAttrPtr);
	if (!m_databaseEngineCompPtr.IsValid() || !TableExists(tableName)){
		return true;
	}

	// Until July 2026 an invitation named a role. The column is mandatory: with it no invitation could be stored
	const QString quotedTableName = QStringLiteral(R"("%1")").arg(tableName);
	bool hasRole = false;
	if (!imtdb::HasColumn(*m_databaseEngineCompPtr, quotedTableName, QStringLiteral("Role"), hasRole)){
		return false;
	}

	if (hasRole){
		QSqlError error;
		m_databaseEngineCompPtr->ExecSqlQuery(QStringLiteral(R"(ALTER TABLE %1 DROP COLUMN "Role")").arg(quotedTableName).toUtf8(), &error);
		if (error.type() != QSqlError::NoError){
			SendErrorMessage(0, QStringLiteral("The roles of the invitations could not be removed: %1").arg(error.text()));

			return false;
		}
	}

	return true;
}


} // namespace imtauthdb
