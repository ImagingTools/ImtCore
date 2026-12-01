// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauthdb/CPersonalAccessTokenDatabaseDelegateComp.h>
#include <imtauthdb/CPersonalAccessTokenSqlPersistence.h>

// Qt includes
#include <QtCore/QDateTime>
#include <QtCore/QUuid>
#include <QtSql/QSqlRecord>

// ACF includes
#include <imod/TModelWrap.h>

// ImtCore includes
#include <imtauth/CPersonalAccessTokenMetaInfoCreatorComp.h>
#include <imtauth/IPersonalAccessToken.h>
#include <imtdb/CDatabaseEngineComp.h>
#include <imtdb/imtdb.h>


namespace imtauthdb
{


bool CPersonalAccessTokenDatabaseDelegateComp::CreateTableIfNeeded()
{
	m_isSchemaReady = false;
	if (!BaseClass::CreateTableIfNeeded() || !m_databaseEngineCompPtr.IsValid()){
		return false;
	}
	CPersonalAccessTokenSqlPersistence persistence(*m_databaseEngineCompPtr);
	m_isSchemaReady = persistence.EnsureSchema();
	if (!m_isSchemaReady){
		SendErrorMessage(0, persistence.GetErrorMessage(), "Token schema migration");
	}

	return m_isSchemaReady;
}


bool CPersonalAccessTokenDatabaseDelegateComp::CheckSchema() const
{
	if (!m_isSchemaReady){
		SendErrorMessage(0, "The token schema is not ready", "PersonalAccessTokenDatabaseDelegate");
		return false;
	}
	return true;
}


QByteArray CPersonalAccessTokenDatabaseDelegateComp::GetSelectionQuery(
			const QByteArray& objectId, int offset, int count, const iprm::IParamsSet* paramsPtr) const
{
	if (!CheckSchema()){
		return QByteArray();
	}

	return BaseClass::GetSelectionQuery(objectId, offset, count, paramsPtr);
}


bool CPersonalAccessTokenDatabaseDelegateComp::RevokeToken(const QByteArray& tokenId)
{
	if (!CheckSchema()){
		return false;
	}
	CPersonalAccessTokenSqlPersistence persistence(*m_databaseEngineCompPtr);
	const bool result = persistence.RevokeToken(tokenId);
	if (!result){
		SendErrorMessage(0, persistence.GetErrorMessage(), "RevokeToken");
	}
	return result;
}


bool CPersonalAccessTokenDatabaseDelegateComp::SetTokenScopes(const QByteArray& tokenId, const QByteArrayList& scopes)
{
	if (!CheckSchema()){
		return false;
	}
	CPersonalAccessTokenSqlPersistence persistence(*m_databaseEngineCompPtr);
	const bool result = persistence.SetTokenScopes(tokenId, scopes);
	if (!result){
		SendErrorMessage(0, persistence.GetErrorMessage(), "SetTokenScopes");
	}
	return result;
}


bool CPersonalAccessTokenDatabaseDelegateComp::UpdateLastUsedAt(const QByteArray& tokenId, const QDateTime& usedAt)
{
	if (!CheckSchema()){
		return false;
	}
	CPersonalAccessTokenSqlPersistence persistence(*m_databaseEngineCompPtr);
	const bool result = persistence.UpdateLastUsedAt(tokenId, usedAt);
	if (!result){
		SendErrorMessage(0, persistence.GetErrorMessage(), "UpdateLastUsedAt");
	}
	return result;
}


imtauth::IPersonalAccessTokenManager::DeletionResult CPersonalAccessTokenDatabaseDelegateComp::DeleteActiveToken(const QByteArray& tokenId)
{
	if (!CheckSchema()){
		return imtauth::IPersonalAccessTokenManager::DR_FAILED;
	}
	CPersonalAccessTokenSqlPersistence persistence(*m_databaseEngineCompPtr);
	const imtauth::IPersonalAccessTokenManager::DeletionResult result = persistence.DeleteActiveToken(tokenId);
	if (result == imtauth::IPersonalAccessTokenManager::DR_FAILED){
		SendErrorMessage(0, persistence.GetErrorMessage(), "DeleteActiveToken");
	}
	return result;
}


istd::IChangeableUniquePtr CPersonalAccessTokenDatabaseDelegateComp::CreateObjectFromRecord(
		const QSqlRecord& record,
		const iprm::IParamsSet* /*dataConfigurationPtr*/) const
{
	if (!CheckSchema() || !m_databaseEngineCompPtr.IsValid()){
		return nullptr;
	}

	if (!m_tokenFactCompPtr.IsValid()){
		return nullptr;
	}

	istd::TUniqueInterfacePtr<imtauth::IPersonalAccessToken> tokenPtr = m_tokenFactCompPtr.CreateInstance();
	if (!tokenPtr.IsValid()){
		return nullptr;
	}

	if (record.contains("Id")){
		const QByteArray tokenId = imtdb::VariantToByteArray(record.value("Id"));
		tokenPtr->SetId(tokenId);
	}

	if (record.contains("UserId")){
		const QByteArray userId = imtdb::VariantToByteArray(record.value("UserId"));
		tokenPtr->SetUserId(userId);
	}

	if (record.contains("ClientProductId")){
		tokenPtr->SetClientProductId(imtdb::VariantToByteArray(record.value("ClientProductId")));
	}

	if (record.contains("TenantId")){
		tokenPtr->SetTenantId(imtdb::VariantToByteArray(record.value("TenantId")));
	}

	if (record.contains("ProductId")){
		const QByteArray productId = imtdb::VariantToByteArray(record.value("ProductId"));
		tokenPtr->SetProductId(productId);
	}

	if (record.contains("Name")){
		const QString name = record.value("Name").toString();
		tokenPtr->SetName(name);
	}

	if (record.contains("Description")){
		const QString description = record.value("Description").toString();
		tokenPtr->SetDescription(description);
	}

	if (record.contains("TokenHash")){
		const QByteArray tokenHash = record.value("TokenHash").toByteArray();
		tokenPtr->SetTokenHash(tokenHash);
	}

	if (record.contains("Scopes")){
		const QString scopesStr = record.value("Scopes").toString();
		QByteArrayList scopes;
		if (!scopesStr.isEmpty()){
			const QStringList scopeList = scopesStr.split(',');
			for (const QString& scope : scopeList){
				scopes.append(scope.toUtf8());
			}
		}
		tokenPtr->SetScopes(scopes);
	}

	if (record.contains("CreatedAt")){
		QDateTime createdAt = QDateTime::fromString(record.value("CreatedAt").toString(), Qt::ISODate);
		// Ensure the datetime is properly converted to UTC when read from database
		if (createdAt.isValid()){
			createdAt = createdAt.toUTC();
		}
		tokenPtr->SetCreatedAt(createdAt);
	}

	if (record.contains("LastUsedAt")){
		QDateTime lastUsedAt = record.value("LastUsedAt").toDateTime();
		if (lastUsedAt.isValid()){
			// Ensure the datetime is properly converted to UTC when read from database
			lastUsedAt = lastUsedAt.toUTC();
			tokenPtr->SetLastUsedAt(lastUsedAt);
		}
	}

	if (record.contains("ExpiresAt")) {
		QDateTime expiresAt = record.value("ExpiresAt").toDateTime();
		if (expiresAt.isValid()){
			// Ensure the datetime is properly converted to UTC when read from database
			expiresAt = expiresAt.toUTC();
			tokenPtr->SetExpiresAt(expiresAt);
		}
	}

	if (record.contains("Revoked")){
		const bool revoked = record.value("Revoked").toBool();
		tokenPtr->SetRevoked(revoked);
	}

	return tokenPtr;
}


imtdb::IDatabaseObjectDelegate::NewObjectQuery CPersonalAccessTokenDatabaseDelegateComp::CreateNewObjectQuery(
			const QByteArray& typeId,
			const QByteArray& proposedObjectId,
			const QString& objectName,
			const QString& objectDescription,
			const istd::IChangeable* valuePtr,
			const imtbase::IOperationContext* /*operationContextPtr*/) const
{
	if (!CheckSchema() || typeId.isEmpty() || (typeId != "PersonalAccessToken")){
		return NewObjectQuery();
	}

	const imtauth::IPersonalAccessToken* tokenPtr = dynamic_cast<const imtauth::IPersonalAccessToken*>(valuePtr);
	if (tokenPtr == nullptr){
		return NewObjectQuery();
	}

	QByteArray tokenId = proposedObjectId;
	if (tokenId.isEmpty()){
		tokenId = QUuid::createUuid().toByteArray(QUuid::WithoutBraces);
	}

	QString name = tokenPtr->GetName();
	QString description = tokenPtr->GetDescription();
	QString userId = QString::fromUtf8(tokenPtr->GetUserId());
	QString productId = QString::fromUtf8(tokenPtr->GetProductId());
	QString tokenHash = QString::fromUtf8(tokenPtr->GetTokenHash());
	QString scopesStr;
	QString createdAt = tokenPtr->GetCreatedAt().toUTC().toString(Qt::ISODate);
	QString lastUsedAt = tokenPtr->GetLastUsedAt().isValid() ? tokenPtr->GetLastUsedAt().toUTC().toString(Qt::ISODate) : "";
	QString expiresAt = tokenPtr->GetExpiresAt().isValid() ? tokenPtr->GetExpiresAt().toUTC().toString(Qt::ISODate) : "";
	bool revoked = tokenPtr->IsRevoked();

	const QByteArrayList scopes = tokenPtr->GetScopes();
	for (int i = 0; i < scopes.size(); ++i){
		if (i > 0){
			scopesStr += ",";
		}
		scopesStr += QString::fromUtf8(scopes[i]);
	}

	if (name.isEmpty()){
		name = objectName;
	}

	if (description.isEmpty()){
		description = objectDescription;
	}

	const QString createdAtSql = createdAt.isEmpty() ? "NULL" : QStringLiteral("'%1'").arg(createdAt);
	const QString lastUsedAtSql = lastUsedAt.isEmpty() ? "NULL" : QStringLiteral("'%1'").arg(lastUsedAt);
	const QString expiresAtSql = expiresAt.isEmpty() ? "NULL" : QStringLiteral("'%1'").arg(expiresAt);
	const QString productIdSql = productId.isEmpty() ? "NULL" : QStringLiteral("'%1'").arg(SqlEncode(productId));
	const QString clientProductId = QString::fromUtf8(tokenPtr->GetClientProductId());
	const QString clientProductIdSql = clientProductId.isEmpty() ? "NULL" : QStringLiteral("'%1'").arg(SqlEncode(clientProductId));
	const QString userIdSql = userId.isEmpty() ? "NULL" : QStringLiteral("'%1'").arg(SqlEncode(userId));
	const QString revokedSql = revoked ? "TRUE" : "FALSE";
	const QString tenantId = QString::fromUtf8(tokenPtr->GetTenantId());
	const QString tenantIdSql = tenantId.isEmpty() ? "NULL" : QStringLiteral("'%1'").arg(SqlEncode(tenantId));

	NewObjectQuery retVal;

	// The organization of a token is set once, here: an update never changes it
	retVal.query = QString(
			"INSERT INTO \"PersonalAccessTokens\""
			"(\"Id\", \"Name\", \"Description\", \"UserId\", \"ProductId\", \"TokenHash\", \"Scopes\", \"CreatedAt\", \"LastUsedAt\", \"ExpiresAt\", \"Revoked\", \"ClientProductId\", \"TenantId\") "
			"VALUES('%1', '%2', '%3', %4, %5, '%6', '%7', %8, %9, %10, %11, %12, %13);")
		.arg(SqlEncode(QString::fromUtf8(tokenId)))
		.arg(SqlEncode(name))
		.arg(SqlEncode(description))
		.arg(userIdSql)
		.arg(productIdSql)
		.arg(SqlEncode(tokenHash))
		.arg(SqlEncode(scopesStr))
		.arg(createdAtSql)
		.arg(lastUsedAtSql)
		.arg(expiresAtSql)
		.arg(revokedSql)
		.arg(clientProductIdSql)
		.arg(tenantIdSql)
		.toUtf8();

	return retVal;
}


QByteArray CPersonalAccessTokenDatabaseDelegateComp::CreateUpdateObjectQuery(
	const imtbase::IObjectCollection& /*collection*/,
	const QByteArray& objectId,
	const istd::IChangeable& object,
	const imtbase::IOperationContext* /*operationContextPtr*/,
	bool /*useExternDelegate*/) const
{
	if (!CheckSchema()){
		return QByteArray();
	}
	const imtauth::IPersonalAccessToken* tokenPtr = dynamic_cast<const imtauth::IPersonalAccessToken*>(&object);
	if (tokenPtr == nullptr){
		return QByteArray();
	}

	const QString name = tokenPtr->GetName();
	const QString description = tokenPtr->GetDescription();
	const QString userId = QString::fromUtf8(tokenPtr->GetUserId());
	const QString productId = QString::fromUtf8(tokenPtr->GetProductId());
	const QString tokenHash = QString::fromUtf8(tokenPtr->GetTokenHash());

	QString scopesStr;
	const QByteArrayList scopes = tokenPtr->GetScopes();
	for (int i = 0; i < scopes.size(); ++i){
		if (i > 0){
			scopesStr += ",";
		}
		scopesStr += QString::fromUtf8(scopes[i]);
	}

	const QString lastUsedAt = tokenPtr->GetLastUsedAt().isValid()
		? tokenPtr->GetLastUsedAt().toUTC().toString(Qt::ISODate)
		: "";

	const QString expiresAt = tokenPtr->GetExpiresAt().isValid()
		? tokenPtr->GetExpiresAt().toUTC().toString(Qt::ISODate)
		: "";

	const bool revoked = tokenPtr->IsRevoked();

	const QString lastUsedAtSql = lastUsedAt.isEmpty() ? "NULL" : QStringLiteral("'%1'").arg(lastUsedAt);
	const QString expiresAtSql = expiresAt.isEmpty() ? "NULL" : QStringLiteral("'%1'").arg(expiresAt);
	const QString productIdSql = productId.isEmpty() ? "NULL" : QStringLiteral("'%1'").arg(SqlEncode(productId));
	const QString clientProductId = QString::fromUtf8(tokenPtr->GetClientProductId());
	const QString clientProductIdSql = clientProductId.isEmpty() ? "NULL" : QStringLiteral("'%1'").arg(SqlEncode(clientProductId));
	const QString userIdSql = userId.isEmpty() ? "NULL" : QStringLiteral("'%1'").arg(SqlEncode(userId));
	const QString revokedSql = revoked ? "TRUE" : "FALSE";

	// A revocation stays: a writer that read the token before it must not undo it
	const QByteArray retVal = QString(
		"UPDATE \"PersonalAccessTokens\" SET "
		"\"Name\"='%1', "
		"\"Description\"='%2', "
		"\"UserId\"=%3, "
		"\"ProductId\"=%4, "
		"\"TokenHash\"='%5', "
		"\"Scopes\"='%6', "
		"\"LastUsedAt\"=%7, "
		"\"ExpiresAt\"=%8, "
		"\"Revoked\"=(\"Revoked\" OR %9), "
		"\"ClientProductId\"=%10 "
		"WHERE \"Id\"='%11';")
		.arg(SqlEncode(name))
		.arg(SqlEncode(description))
		.arg(userIdSql)
		.arg(productIdSql)
		.arg(SqlEncode(tokenHash))
		.arg(SqlEncode(scopesStr))
		.arg(lastUsedAtSql)
		.arg(expiresAtSql)
		.arg(revokedSql)
		.arg(clientProductIdSql)
		.arg(SqlEncode(QString::fromUtf8(objectId)))
		.toUtf8();

	return retVal;
}


QByteArray CPersonalAccessTokenDatabaseDelegateComp::CreateDeleteObjectsQuery(
			const imtbase::IObjectCollection& /*collection*/,
			const QByteArrayList& objectIds,
			const imtbase::IOperationContext* /*operationContextPtr*/) const
{
	if (!CheckSchema() || objectIds.isEmpty()){
		return QByteArray();
	}

	QString idsStr;
	for (int i = 0; i < objectIds.size(); ++i){
		if (i > 0){
			idsStr += ", ";
		}
		idsStr += QStringLiteral("'%1'").arg(SqlEncode(QString::fromUtf8(objectIds[i])));
	}

	const QByteArray retVal = QStringLiteral(R"(DELETE FROM "PersonalAccessTokens" WHERE "Id" IN (%1);)")
		.arg(idsStr)
		.toUtf8();

	return retVal;
}


QByteArray CPersonalAccessTokenDatabaseDelegateComp::CreateDeleteObjectSetQuery(
			const imtbase::IObjectCollection& /*collection*/,
			const iprm::IParamsSet* /*paramsPtr*/,
			const imtbase::IOperationContext* /*operationContextPtr*/) const
{
	return QByteArray();
}


QByteArray CPersonalAccessTokenDatabaseDelegateComp::CreateRenameObjectQuery(
			const imtbase::IObjectCollection& /*collection*/,
			const QByteArray& objectId,
			const QString& newObjectName,
			const imtbase::IOperationContext* /*operationContextPtr*/) const
{
	if (!CheckSchema() || objectId.isEmpty() || newObjectName.isEmpty()){
		return QByteArray();
	}

	// For PersonalAccessToken, "rename" maps to changing the "Name" column.
	return QString(
			"UPDATE \"PersonalAccessTokens\" SET "
			"\"Name\"='%1' "
			"WHERE \"Id\"='%2';")
		.arg(SqlEncode(newObjectName))
		.arg(SqlEncode(QString::fromUtf8(objectId)))
		.toUtf8();
}


QByteArray CPersonalAccessTokenDatabaseDelegateComp::CreateDescriptionObjectQuery(
	const imtbase::IObjectCollection& /*collection*/,
	const QByteArray& objectId,
	const QString& description,
	const imtbase::IOperationContext* /*operationContextPtr*/) const
{
	if (!CheckSchema() || objectId.isEmpty()){
		return QByteArray();
	}

	// For PersonalAccessToken, "description" maps to changing the "Description" column.
	return QString(
			"UPDATE \"PersonalAccessTokens\" SET "
			"\"Description\"='%1' "
			"WHERE \"Id\"='%2';")
		.arg(SqlEncode(description))
		.arg(SqlEncode(QString::fromUtf8(objectId)))
		.toUtf8();
}


idoc::MetaInfoPtr CPersonalAccessTokenDatabaseDelegateComp::CreateObjectMetaInfo(const QByteArray& typeId) const
{
	return BaseClass::CreateObjectMetaInfo(typeId);
}


bool CPersonalAccessTokenDatabaseDelegateComp::SetObjectMetaInfoFromRecord(
	const QSqlRecord& record,
	idoc::IDocumentMetaInfo& metaInfo) const
{
	if (!BaseClass::SetObjectMetaInfoFromRecord(record, metaInfo)){
		return false;
	}

	// No extra meta fields for PersonalAccessToken beyond BaseClass at the moment.
	Q_UNUSED(record);
	Q_UNUSED(metaInfo);

	return true;
}

} // namespace imtauthdb
