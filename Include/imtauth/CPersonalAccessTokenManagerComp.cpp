// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauth/CPersonalAccessTokenManagerComp.h>


// Qt includes
#include <QtCore/QCryptographicHash>
#include <QtCore/QRandomGenerator>
#include <QtCore/QUuid>
#include <QtCore/QMutexLocker>

// ACF includes
#include <istd/CChangeNotifier.h>

// ImtCore includes
#include <imtauth/CollectionSelection.h>
#include <imtauth/IPersonalAccessToken.h>
#include <imtauth/SecurityAudit.h>
#include <imtauth/imtauth.h>


namespace imtauth
{


static const qint64 s_lastUsedPrecisionSeconds = 60;


// public methods

// reimplemented (imtauth::IPersonalAccessTokenManager)

IPersonalAccessTokenManager::TokenCreationResult CPersonalAccessTokenManagerComp::CreateToken(
			const QByteArray& userId,
			const QByteArray& productId,
			const QString& name,
			const QString& description,
			const QByteArrayList& scopes,
			const QDateTime& expiresAt,
			const QByteArray& clientProductId,
			const QByteArray& tenantId)
{
	const TokenCreationResult result = CreateTokenUnaudited(userId, productId, name, description, scopes, expiresAt, clientProductId, tenantId);

	// The token itself never reaches the trail, only its ID. The owner is not the actor: an administrator may issue it.
	ReportSecurityEvent(
				m_securityAuditLogCompPtr.GetPtr(),
				SecurityAuditEvents::s_tokenIssued,
				result.success ? ISecurityAuditLog::O_SUCCESS : ISecurityAuditLog::O_FAILURE,
				QByteArray(),
				result.tokenId,
				QStringLiteral("Personal access token '%1' of the user %2, scopes: %3").arg(name, QString::fromUtf8(userId), QString::fromUtf8(scopes.join(", "))),
				productId);

	return result;
}


bool CPersonalAccessTokenManagerComp::RevokeToken(const QByteArray& tokenId)
{
	const bool result = RevokeTokenUnaudited(tokenId);

	ReportSecurityEvent(
				m_securityAuditLogCompPtr.GetPtr(),
				SecurityAuditEvents::s_tokenRevoked,
				result ? ISecurityAuditLog::O_SUCCESS : ISecurityAuditLog::O_FAILURE,
				QByteArray(),
				tokenId,
				QStringLiteral("Personal access token revoked"));

	return result;
}


bool CPersonalAccessTokenManagerComp::DeleteToken(const QByteArray& tokenId)
{
	const bool result = DeleteTokenUnaudited(tokenId);

	ReportSecurityEvent(
				m_securityAuditLogCompPtr.GetPtr(),
				SecurityAuditEvents::s_tokenRevoked,
				result ? ISecurityAuditLog::O_SUCCESS : ISecurityAuditLog::O_FAILURE,
				QByteArray(),
				tokenId,
				QStringLiteral("Personal access token deleted"));

	return result;
}


IPersonalAccessTokenManager::DeletionResult CPersonalAccessTokenManagerComp::DeleteActiveToken(const QByteArray& tokenId)
{
	const DeletionResult result = DeleteActiveTokenUnaudited(tokenId);

	// A revoked or missing token is kept as it is: no event
	if (result == DR_DELETED || result == DR_FAILED){
		ReportSecurityEvent(
					m_securityAuditLogCompPtr.GetPtr(),
					SecurityAuditEvents::s_tokenRevoked,
					(result == DR_DELETED) ? ISecurityAuditLog::O_SUCCESS : ISecurityAuditLog::O_FAILURE,
					QByteArray(),
					tokenId,
					QStringLiteral("Personal access token deleted"));
	}

	return result;
}


// private methods

IPersonalAccessTokenManager::TokenCreationResult CPersonalAccessTokenManagerComp::CreateTokenUnaudited(
			const QByteArray& userId,
			const QByteArray& productId,
			const QString& name,
			const QString& description,
			const QByteArrayList& scopes,
			const QDateTime& expiresAt,
			const QByteArray& clientProductId,
			const QByteArray& tenantId)
{
	QMutexLocker locker(&m_tokensMutex);
	TokenCreationResult result;
	result.success = false;

	if (!CheckStorageConfiguration() || !m_tokenFactoryCompPtr.IsValid()){
		SendErrorMessage(0, "Token collection or factory not configured", "CPersonalAccessTokenManagerComp");
		return result;
	}

	// The token of a server identifies the server, which works in no organization of its own
	if (!clientProductId.isEmpty() && !tenantId.isEmpty()){
		SendErrorMessage(0, "The token of a server cannot be bound to an organization", "CPersonalAccessTokenManagerComp");
		return result;
	}

	// Generate unique token ID
	QByteArray tokenId = QUuid::createUuid().toByteArray(QUuid::WithoutBraces);
	istd::IChangeable::ChangeSet changeSet(CF_TOKEN_CHANGED);
	changeSet.SetChangeInfo(CN_TOKEN_ID, tokenId);
	istd::CChangeNotifier changeNotifier(this, &changeSet);

	// Generate random token value
	// The token of a server is told from a personal one by its prefix
	QByteArray rawToken = GenerateRandomToken(clientProductId.isEmpty() ? QByteArrayLiteral("imt_pat_") : s_serverTokenPrefix);

	// Compute token hash
	QByteArray tokenHash = HashToken(rawToken);

	// Create token object
	IPersonalAccessTokenUniquePtr tokenPtr = m_tokenFactoryCompPtr.CreateInstance();
	if (!tokenPtr.IsValid()){
		SendErrorMessage(0, "Failed to create token object", "CPersonalAccessTokenManagerComp");
		changeNotifier.Abort();
		return result;
	}

	tokenPtr->SetId(tokenId);
	tokenPtr->SetUserId(userId);
	tokenPtr->SetProductId(productId);
	tokenPtr->SetClientProductId(clientProductId);
	tokenPtr->SetTenantId(tenantId);
	tokenPtr->SetName(name);
	tokenPtr->SetDescription(description);
	tokenPtr->SetTokenHash(tokenHash);
	tokenPtr->SetScopes(scopes);
	tokenPtr->SetCreatedAt(QDateTime::currentDateTimeUtc());
	tokenPtr->SetExpiresAt(expiresAt);
	tokenPtr->SetRevoked(false);

	// Store in collection
	QByteArray retVal = m_tokenCollectionCompPtr->InsertNewObject("PersonalAccessToken", name, description, tokenPtr.GetPtr(), tokenId);
	if (retVal.isEmpty()){
		SendErrorMessage(0, "Failed to store token in collection", "CPersonalAccessTokenManagerComp");
		changeNotifier.Abort();
		return result;
	}

	// Return the raw token (only time it's shown)
	result.tokenId = tokenId;
	result.rawToken = rawToken;
	result.success = true;

	SendInfoMessage(0, QStringLiteral("Created personal access token '%1' for user '%2'").arg(name, userId), QStringLiteral("CPersonalAccessTokenManagerComp"));

	return result;
}


bool CPersonalAccessTokenManagerComp::ValidateToken(
			const QByteArray& rawToken,
			QByteArray& userId,
			QByteArray& tokenId,
			QByteArrayList& scopes,
			QByteArray* productIdPtr,
			QByteArray* clientProductIdPtr,
			bool* isCheckFailedPtr,
			QByteArray* tenantIdPtr) const
{
	QMutexLocker locker(m_tokenPersistenceCompPtr.IsValid() ? nullptr : &m_tokensMutex);
	if (isCheckFailedPtr != nullptr){
		*isCheckFailedPtr = false;
	}

	if (!m_tokenCollectionCompPtr.IsValid()){
		SendErrorMessage(0, "Token collection not configured", "CPersonalAccessTokenManagerComp");
		if (isCheckFailedPtr != nullptr){
			*isCheckFailedPtr = true;
		}
		return false;
	}

	// Hash the provided token
	QByteArray tokenHash = HashToken(rawToken);

	// Find token by hash: the database selects the candidates, the comparison below decides
	bool isRead = false;
	const imtbase::ICollectionInfo::Ids tokenIds = CollectionSelection::SelectIds(
				*m_tokenCollectionCompPtr, CollectionSelection::ColumnEquals("TokenHash", tokenHash), {"TokenHash"}, &isRead);
	if (!isRead){
		if (isCheckFailedPtr != nullptr){
			*isCheckFailedPtr = true;
		}
		return false;
	}

	for (const QByteArray& currentTokenId : std::as_const(tokenIds)){
		imtbase::IObjectCollection::DataPtr dataPtr;
		if (!m_tokenCollectionCompPtr->GetObjectData(currentTokenId, dataPtr)){
			if (isCheckFailedPtr != nullptr){
				*isCheckFailedPtr = true;
			}
			return false;
		}

		IPersonalAccessToken* tokenPtr = dynamic_cast<IPersonalAccessToken*>(dataPtr.GetPtr());
		if (!tokenPtr){
			continue;
		}

		// Check if hash matches (constant-time comparison to prevent timing attacks)
		QByteArray storedHash = tokenPtr->GetTokenHash();
		if (storedHash.size() != tokenHash.size()){
			continue;
		}

		// Constant-time comparison
		int diff = 0;
		for (int i = 0; i < storedHash.size(); ++i){
			diff |= (storedHash[i] ^ tokenHash[i]);
		}

		if (diff != 0){
			continue;
		}

		// Check if token is valid
		if (!tokenPtr->IsValid()){
			SendWarningMessage(0, QStringLiteral("Token '%1' is not valid (revoked or expired)").arg(currentTokenId), QStringLiteral("CPersonalAccessTokenManagerComp"));
			return false;
		}

		// Token is valid
		userId = tokenPtr->GetUserId();
		tokenId = tokenPtr->GetId();
		scopes = tokenPtr->GetScopes();
		if (productIdPtr != nullptr){
			*productIdPtr = tokenPtr->GetProductId();
		}
		if (clientProductIdPtr != nullptr){
			*clientProductIdPtr = tokenPtr->GetClientProductId();
		}
		if (tenantIdPtr != nullptr){
			*tenantIdPtr = tokenPtr->GetTenantId();
		}

		return true;
	}

	SendWarningMessage(0, "Token validation failed: token not found", "CPersonalAccessTokenManagerComp");

	return false;
}


QByteArrayList CPersonalAccessTokenManagerComp::GetServerTokenIds(const QByteArray& clientProductId, bool* isReadPtr) const
{
	QMutexLocker locker(m_tokenPersistenceCompPtr.IsValid() ? nullptr : &m_tokensMutex);
	if (isReadPtr != nullptr){
		*isReadPtr = m_tokenCollectionCompPtr.IsValid();
	}

	if (!m_tokenCollectionCompPtr.IsValid() || clientProductId.isEmpty()){
		return QByteArrayList();
	}

	const imtbase::ICollectionInfo::Ids tokenIds = CollectionSelection::SelectIds(
				*m_tokenCollectionCompPtr, CollectionSelection::ColumnEquals("ClientProductId", clientProductId), {"ClientProductId"}, isReadPtr);

	return QByteArrayList(tokenIds.cbegin(), tokenIds.cend());
}


QByteArrayList CPersonalAccessTokenManagerComp::GetTokenIds(const QByteArray& userId) const
{
	QMutexLocker locker(m_tokenPersistenceCompPtr.IsValid() ? nullptr : &m_tokensMutex);
	QByteArrayList result;

	if (!m_tokenCollectionCompPtr.IsValid()){
		SendErrorMessage(0, "Token collection not configured", "CPersonalAccessTokenManagerComp");
		return result;
	}

	const imtbase::ICollectionInfo::Ids tokenIds = CollectionSelection::SelectIds(*m_tokenCollectionCompPtr, CollectionSelection::ColumnEquals("UserId", userId));
	for (const QByteArray& tokenId : tokenIds){
		imtbase::IObjectCollection::DataPtr dataPtr;
		if (!m_tokenCollectionCompPtr->GetObjectData(tokenId, dataPtr)){
			continue;
		}

		IPersonalAccessToken* tokenPtr = dynamic_cast<IPersonalAccessToken*>(dataPtr.GetPtr());
		if (tokenPtr && tokenPtr->GetUserId() == userId){
			result.append(tokenId);
		}
	}

	return result;
}


IPersonalAccessTokenSharedPtr CPersonalAccessTokenManagerComp::GetToken(const QByteArray& tokenId) const
{
	QMutexLocker locker(m_tokenPersistenceCompPtr.IsValid() ? nullptr : &m_tokensMutex);
	if (!m_tokenCollectionCompPtr.IsValid()){
		SendErrorMessage(0, "Token collection not configured", "CPersonalAccessTokenManagerComp");
		return nullptr;
	}

	imtbase::IObjectCollection::DataPtr dataPtr;
	if (!m_tokenCollectionCompPtr->GetObjectData(tokenId, dataPtr)){
		return nullptr;
	}

	const IPersonalAccessToken* tokenPtr = dynamic_cast<const IPersonalAccessToken*>(dataPtr.GetPtr());
	if (tokenPtr == nullptr){
		return nullptr;
	}

	// Clone via IChangeable interface (preferred, keeps logic in the token implementation).
	istd::TUniqueInterfacePtr<IPersonalAccessToken> clonedToken = m_tokenFactoryCompPtr.CreateInstance();
	if (!clonedToken.IsValid()){
		return nullptr;
	}

	if (!clonedToken->CopyFrom(*tokenPtr)){
		return nullptr;
	}

	return IPersonalAccessTokenSharedPtr(clonedToken.PopInterfacePtr());
}


bool CPersonalAccessTokenManagerComp::RevokeTokenUnaudited(const QByteArray& tokenId)
{
	QMutexLocker locker(&m_tokensMutex);
	if (!CheckStorageConfiguration()){
		return false;
	}
	istd::IChangeable::ChangeSet changeSet(CF_TOKEN_CHANGED);
	changeSet.SetChangeInfo(CN_TOKEN_ID, tokenId);
	istd::CChangeNotifier changeNotifier(this, &changeSet);
	if (m_tokenPersistenceCompPtr.IsValid()){
		const bool result = m_tokenPersistenceCompPtr->RevokeToken(tokenId);
		if (!result){
			changeNotifier.Abort();
		}
		return result;
	}

	if (!m_tokenCollectionCompPtr.IsValid()){
		SendErrorMessage(0, "Token collection not configured", "CPersonalAccessTokenManagerComp");
		return false;
	}

	imtbase::IObjectCollection::DataPtr dataPtr;
	if (!m_tokenCollectionCompPtr->GetObjectData(tokenId, dataPtr)){
		SendErrorMessage(0, QStringLiteral("Token '%1' not found").arg(tokenId), "CPersonalAccessTokenManagerComp");
		changeNotifier.Abort();
		return false;
	}

	IPersonalAccessToken* tokenPtr = dynamic_cast<IPersonalAccessToken*>(dataPtr.GetPtr());
	if (!tokenPtr){
		SendErrorMessage(0, "Invalid token object", "CPersonalAccessTokenManagerComp");
		changeNotifier.Abort();
		return false;
	}

	tokenPtr->SetRevoked(true);

	if (!m_tokenCollectionCompPtr->SetObjectData(tokenId, *tokenPtr)){
		SendErrorMessage(0, QStringLiteral("Failed to update token '%1'").arg(tokenId), "CPersonalAccessTokenManagerComp");
		changeNotifier.Abort();
		return false;
	}

	SendInfoMessage(0, QStringLiteral("Revoked token '%1'").arg(tokenId), "CPersonalAccessTokenManagerComp");

	return true;
}


bool CPersonalAccessTokenManagerComp::SetTokenScopes(const QByteArray& tokenId, const QByteArrayList& scopes)
{
	QMutexLocker locker(&m_tokensMutex);
	if (!CheckStorageConfiguration()){
		return false;
	}
	istd::IChangeable::ChangeSet changeSet(CF_TOKEN_CHANGED);
	changeSet.SetChangeInfo(CN_TOKEN_ID, tokenId);
	istd::CChangeNotifier changeNotifier(this, &changeSet);
	if (m_tokenPersistenceCompPtr.IsValid()){
		const bool result = m_tokenPersistenceCompPtr->SetTokenScopes(tokenId, scopes);
		if (!result){
			changeNotifier.Abort();
		}
		return result;
	}

	if (!m_tokenCollectionCompPtr.IsValid()){
		SendErrorMessage(0, "Token collection not configured", "CPersonalAccessTokenManagerComp");
		return false;
	}

	imtbase::IObjectCollection::DataPtr dataPtr;
	IPersonalAccessToken* tokenPtr = m_tokenCollectionCompPtr->GetObjectData(tokenId, dataPtr) ? dynamic_cast<IPersonalAccessToken*>(dataPtr.GetPtr()) : nullptr;
	if (tokenPtr == nullptr){
		SendErrorMessage(0, QStringLiteral("Token '%1' not found").arg(QString::fromUtf8(tokenId)), "CPersonalAccessTokenManagerComp");
		changeNotifier.Abort();
		return false;
	}

	if (tokenPtr->IsRevoked()){
		SendErrorMessage(0, "A revoked token cannot change permissions", "SetTokenScopes");
		changeNotifier.Abort();
		return false;
	}

	tokenPtr->SetScopes(scopes);

	if (!m_tokenCollectionCompPtr->SetObjectData(tokenId, *tokenPtr)){
		SendErrorMessage(0, QStringLiteral("Failed to update token '%1'").arg(QString::fromUtf8(tokenId)), "CPersonalAccessTokenManagerComp");
		changeNotifier.Abort();
		return false;
	}

	SendInfoMessage(0, QStringLiteral("Changed the permissions of token '%1'").arg(QString::fromUtf8(tokenId)), "CPersonalAccessTokenManagerComp");

	return true;
}


bool CPersonalAccessTokenManagerComp::UpdateLastUsedAt(const QByteArray& tokenId)
{
	QMutexLocker locker(&m_tokensMutex);
	if (!CheckStorageConfiguration()){
		return false;
	}

	if (!m_tokenCollectionCompPtr.IsValid()){
		SendErrorMessage(0, "Token collection not configured", "CPersonalAccessTokenManagerComp");
		return false;
	}

	imtbase::IObjectCollection::DataPtr dataPtr;
	if (!m_tokenCollectionCompPtr->GetObjectData(tokenId, dataPtr)){
		SendErrorMessage(0, "Token could not be read", "UpdateLastUsedAt");
		return false;
	}

	IPersonalAccessToken* tokenPtr = dynamic_cast<IPersonalAccessToken*>(dataPtr.GetPtr());
	if (!tokenPtr){
		SendErrorMessage(0, "Invalid token object", "UpdateLastUsedAt");
		return false;
	}

	// Every check of a working server comes here: a minute is exact enough and saves the writes
	const QDateTime now = QDateTime::currentDateTimeUtc();
	if (tokenPtr->GetLastUsedAt().isValid() && tokenPtr->GetLastUsedAt().secsTo(now) < s_lastUsedPrecisionSeconds){
		return true;
	}

	if (m_tokenPersistenceCompPtr.IsValid()){
		return m_tokenPersistenceCompPtr->UpdateLastUsedAt(tokenId, now);
	}

	tokenPtr->SetLastUsedAt(now);

	if (!m_tokenCollectionCompPtr->SetObjectData(tokenId, *tokenPtr)){
		SendErrorMessage(0, "Token usage could not be updated", "UpdateLastUsedAt");
		return false;
	}
	return true;
}


bool CPersonalAccessTokenManagerComp::CheckStorageConfiguration() const
{
	if (!m_tokenCollectionCompPtr.IsValid()){
		SendErrorMessage(0, "Token collection not configured", "CPersonalAccessTokenManagerComp");
		return false;
	}
	if (!m_tokenPersistenceCompPtr.IsValid() && (!m_inMemoryUpdatesAttrPtr.IsValid() || !*m_inMemoryUpdatesAttrPtr)){
		SendErrorMessage(0, "Atomic token persistence is required for a persistent collection", "CPersonalAccessTokenManagerComp");
		return false;
	}
	return true;
}


bool CPersonalAccessTokenManagerComp::DeleteTokenUnaudited(const QByteArray& tokenId)
{
	QMutexLocker locker(&m_tokensMutex);
	if (!m_tokenCollectionCompPtr.IsValid()){
		SendErrorMessage(0, "Token collection not configured", "CPersonalAccessTokenManagerComp");
		return false;
	}

	// Notify observers that the manager state will change
	istd::IChangeable::ChangeSet changeSet(CF_TOKEN_CHANGED);
	changeSet.SetChangeInfo(CN_TOKEN_ID, tokenId);
	istd::CChangeNotifier changeNotifier(this, &changeSet);

	if (!m_tokenCollectionCompPtr->RemoveElements({tokenId})){
		SendErrorMessage(0, QStringLiteral("Failed to delete token '%1'").arg(tokenId), "CPersonalAccessTokenManagerComp");
		changeNotifier.Abort();
		return false;
	}

	SendInfoMessage(0, QStringLiteral("Deleted token '%1'").arg(tokenId), "CPersonalAccessTokenManagerComp");

	return true;
}


IPersonalAccessTokenManager::DeletionResult CPersonalAccessTokenManagerComp::DeleteActiveTokenUnaudited(const QByteArray& tokenId)
{
	QMutexLocker locker(&m_tokensMutex);
	if (!CheckStorageConfiguration()){
		return DR_FAILED;
	}

	istd::IChangeable::ChangeSet changeSet(CF_TOKEN_CHANGED);
	changeSet.SetChangeInfo(CN_TOKEN_ID, tokenId);
	istd::CChangeNotifier changeNotifier(this, &changeSet);

	DeletionResult result = DR_FAILED;
	if (m_tokenPersistenceCompPtr.IsValid()){
		result = m_tokenPersistenceCompPtr->DeleteActiveToken(tokenId);
	}
	else{
		// In-memory tokens: the revocation takes the same lock
		imtbase::IObjectCollection::DataPtr dataPtr;
		if (!m_tokenCollectionCompPtr->GetObjectData(tokenId, dataPtr)){
			result = m_tokenCollectionCompPtr->GetElementIds().contains(tokenId) ? DR_FAILED : DR_NOT_FOUND;
		}
		else{
			const IPersonalAccessToken* tokenPtr = dynamic_cast<const IPersonalAccessToken*>(dataPtr.GetPtr());
			if (tokenPtr == nullptr){
				result = DR_FAILED;
			}
			else if (tokenPtr->IsRevoked()){
				result = DR_REVOKED;
			}
			else{
				result = m_tokenCollectionCompPtr->RemoveElements({tokenId}) ? DR_DELETED : DR_FAILED;
			}
		}
	}

	if (result != DR_DELETED){
		changeNotifier.Abort();
	}
	if (result == DR_FAILED){
		SendErrorMessage(0, QStringLiteral("Failed to delete token '%1'").arg(tokenId), "CPersonalAccessTokenManagerComp");
	}
	else if (result == DR_DELETED){
		SendInfoMessage(0, QStringLiteral("Deleted token '%1'").arg(tokenId), "CPersonalAccessTokenManagerComp");
	}

	return result;
}


// reimplemented (imtbase::IObjectCollectionProvider)

const imtbase::IObjectCollection* CPersonalAccessTokenManagerComp::GetObjectCollection() const
{
	return m_tokenCollectionCompPtr.GetPtr();
}


// reimplemented (iser::ISerializable)

bool CPersonalAccessTokenManagerComp::Serialize(iser::IArchive& /*archive*/)
{
	return true;
}


// private methods

QByteArray CPersonalAccessTokenManagerComp::GenerateRandomToken(const QByteArray& prefix) const
{
	// Generate a cryptographically secure random token
	// Format: pat_<base64url_encoded_random_data>
	// The token should be long enough to be secure (32 bytes = 256 bits of entropy)

	QByteArray randomData;
	randomData.resize(32);

	// Use cryptographically secure random number generator
	// Note: QRandomGenerator::system() is cryptographically secure on most platforms
	// For critical applications, consider using platform-specific secure RNG
	QRandomGenerator* rng = QRandomGenerator::system();

	for (int i = 0; i < randomData.size(); ++i){
		randomData[i] = static_cast<char>(rng->generate() & 0xFF);
	}

	// Convert to base64url for safe transmission
	QByteArray token = prefix + randomData.toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals);

	return token;
}


QByteArray CPersonalAccessTokenManagerComp::HashToken(const QByteArray& rawToken) const
{
	// Use SHA-256 to hash the token
	return QCryptographicHash::hash(rawToken, QCryptographicHash::Sha256).toHex();
}


} // namespace imtauth
