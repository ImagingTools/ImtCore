// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauthgql/CServerTokenControllerComp.h>


// Qt includes
#include <QtCore/QCryptographicHash>
#include <QtCore/QDateTime>
#include <QtCore/QMutexLocker>
#include <QtCore/QRegularExpression>
#include <QtCore/QSet>

// ACF includes
#include <ilog/CMessageContainer.h>

// ImtCore includes
#include <imtauth/CollectionSelection.h>
#include <imtauth/IPersonalAccessToken.h>
#include <imtauth/imtauth.h>
#include <imtauthgql/imtauthgql.h>
#include <imtauthgql/ServerInstanceRepresentation.h>
#include <imtbase/imtbase.h>
#include <imtgql/IGqlContext.h>
#include <imtlic/CProductInfo.h>

// Generated includes
#include <GeneratedFiles/imtauthsdl/SDL/1.0/CPP/ServerTokens.h>


namespace imtauthgql
{


namespace
{


// Copy a feature with its sub-features
void CopyFeature(const imtlic::IFeatureInfo& featureInfo, sdl::V1_0::imtauth::CServerFeature& feature)
{
	feature.featureId = featureInfo.GetFeatureId();
	feature.name = featureInfo.GetFeatureName();
	feature.description = featureInfo.GetFeatureDescription();
	feature.requirements.Emplace().FromList(featureInfo.GetRequirements());

	imtsdl::TElementList<sdl::V1_0::imtauth::CServerFeature> subFeatures;
	for (const imtlic::IFeatureInfo::FeatureInfoPtr& subFeaturePtr : featureInfo.GetSubFeatures()){
		if (subFeaturePtr.IsValid()){
			sdl::V1_0::imtauth::CServerFeature subFeature;
			CopyFeature(*subFeaturePtr, subFeature);
			subFeatures.append(subFeature);
		}
	}

	feature.subFeatures = subFeatures;
}


} // namespace


// protected methods

// reimplemented (sdl::V1_0::imtauth::CServerTokensGqlHandlerCompBase)

sdl::V1_0::imtauth::CServerInstanceList CServerTokenControllerComp::OnGetServerInstanceList(
			const sdl::V1_0::imtauth::CGetServerInstanceListGqlRequest& getServerInstanceListRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	sdl::V1_0::imtauth::CServerInstanceList response;

	if (!CheckSuperuserSession(gqlRequest, errorMessage) || !CheckInstanceCollection(errorMessage)){
		return response;
	}

	const auto arguments = getServerInstanceListRequest.GetRequestedArguments();
	const QByteArray clientProductId = arguments.input.has_value() && arguments.input->clientProductId ? QByteArray(*arguments.input->clientProductId) : QByteArray();

	bool isRead = true;
	QByteArrayList instanceIds;
	if (clientProductId.isEmpty()){
		ilog::CMessageContainer readErrors;
		instanceIds = m_instanceCollectionCompPtr->GetElementIds(0, -1, nullptr, &readErrors);
		isRead = readErrors.GetWorstCategory() < istd::IInformationProvider::IC_ERROR;
	}
	else{
		instanceIds = imtauth::CollectionSelection::SelectIds(
					*m_instanceCollectionCompPtr,
					imtauth::CollectionSelection::ColumnEquals("ClientProductId", clientProductId),
					{"ClientProductId"},
					&isRead);
	}
	if (!isRead){
		errorMessage = QStringLiteral("The registered servers could not be read");

		return response;
	}

	auto& instances = response.instances.Emplace();
	for (const QByteArray& instanceId : instanceIds){
		const InstancePtr instancePtr = GetInstance(instanceId);
		if (!instancePtr.IsValid()){
			errorMessage = QStringLiteral("Unable to read the registered server '%1'").arg(QString::fromUtf8(instanceId));

			return sdl::V1_0::imtauth::CServerInstanceList();
		}

		// A collection that does not know the filter returns every server
		if (!clientProductId.isEmpty() && instancePtr->GetClientProductId() != clientProductId){
			continue;
		}

		sdl::V1_0::imtauth::CServerInstance instance;
		CreateServerInstanceRepresentation(instanceId, *instancePtr, *m_tokenManagerCompPtr, instance);
		instances.append(instance);
	}

	return response;
}


sdl::V1_0::imtauth::CServerTokenReceiver CServerTokenControllerComp::OnGetServerTokenReceiver(
			const sdl::V1_0::imtauth::CGetServerTokenReceiverGqlRequest& /*getServerTokenReceiverRequest*/,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	sdl::V1_0::imtauth::CServerTokenReceiver response;

	if (!CheckSuperuserSession(gqlRequest, errorMessage)){
		return response;
	}

	imtlic::CProductInfo tree;
	BuildTokenTree(tree);

	imtsdl::TElementList<sdl::V1_0::imtauth::CPermissionGroup> groups;
	BuildPermissionGroups<sdl::V1_0::imtauth::CPermissionGroup, sdl::V1_0::imtauth::CPermissionEntry>(&tree, nullptr, groups, QByteArray(), nullptr);

	response.productId = GetOwnProductId();
	response.groups = groups;

	return response;
}


sdl::V1_0::imtauth::CServerFeatureList CServerTokenControllerComp::OnGetServerTokenFeatures(
			const sdl::V1_0::imtauth::CGetServerTokenFeaturesGqlRequest& /*getServerTokenFeaturesRequest*/,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	sdl::V1_0::imtauth::CServerFeatureList response;

	// The tree goes to the roles of a connected product; what reaches this server is bound by the token of the product
	const imtgql::IGqlContext* gqlContextPtr = gqlRequest.GetRequestContext();
	const bool isTokenless = m_receiverCompPtr.IsValid() && !m_receiverCompPtr->IsEnabled();
	if (gqlContextPtr == nullptr || (gqlContextPtr->GetServerProductId().isEmpty() && !isTokenless)){
		errorMessage = QStringLiteral("The permissions of %1 are given only to a product server with a valid server token").arg(QString::fromUtf8(GetOwnProductId()));

		return response;
	}

	auto& features = response.features.Emplace();
	const bool hasTree = VisitTreeFeatures([&features](const QByteArray& /*featureId*/, const imtlic::IFeatureInfo& featureInfo){
		sdl::V1_0::imtauth::CServerFeature feature;
		CopyFeature(featureInfo, feature);
		features.append(feature);
	});
	if (!hasTree){
		errorMessage = QStringLiteral("This server has no permission tree");

		return sdl::V1_0::imtauth::CServerFeatureList();
	}

	return response;
}


sdl::V1_0::imtauth::CRequestServerEnrollmentPayload CServerTokenControllerComp::OnRequestServerEnrollment(
			const sdl::V1_0::imtauth::CRequestServerEnrollmentGqlRequest& requestServerEnrollmentRequest,
			const ::imtgql::CGqlRequest& /*gqlRequest*/,
			QString& errorMessage) const
{
	sdl::V1_0::imtauth::CRequestServerEnrollmentPayload response;

	if (!CheckInstanceCollection(errorMessage)){
		return response;
	}

	const auto arguments = requestServerEnrollmentRequest.GetRequestedArguments();
	if (!arguments.input.has_value()){
		errorMessage = QStringLiteral("The input is missing");

		return response;
	}

	const QByteArray productId = arguments.input->productId ? QByteArray(*arguments.input->productId) : QByteArray();
	const QByteArray instanceId = arguments.input->instanceId ? QByteArray(*arguments.input->instanceId) : QByteArray();
	const QString instanceName = arguments.input->instanceName ? QString(*arguments.input->instanceName).trimmed() : QString();
	const QString productName = arguments.input->productName ? QString(*arguments.input->productName).left(128) : QString();
	const QString productVersion = arguments.input->productVersion ? QString(*arguments.input->productVersion).left(64) : QString();
	const QString hostName = arguments.input->hostName ? QString(*arguments.input->hostName).left(255) : QString();
	const QString secret = arguments.input->secret ? QString(*arguments.input->secret) : QString();
	const QByteArray heldTokenHash = arguments.input->tokenHash ? QString(*arguments.input->tokenHash).toLatin1().toLower() : QByteArray();

	// The product ID has no dash: <ProductId>-<InstanceName> names one installation only
	static const QRegularExpression s_productIdExpression(QStringLiteral("^[A-Za-z0-9_.]{1,64}$"));
	static const QRegularExpression s_clientIdExpression(QStringLiteral("^[A-Za-z0-9_.-]{1,64}$"));
	if (!s_productIdExpression.match(QString::fromUtf8(productId)).hasMatch()){
		errorMessage = QStringLiteral("The product ID consists of letters, digits, '_' and '.'");

		return response;
	}

	if (!imtbase::isValidUuid(instanceId)){
		errorMessage = QStringLiteral("The instance ID is not a UUID");

		return response;
	}

	if (instanceName.length() > 128){
		errorMessage = QStringLiteral("The name of the instance is too long");

		return response;
	}

	if (secret.length() < 32){
		errorMessage = QStringLiteral("The secret of the server is too short");

		return response;
	}

	QByteArray clientProductId = productId;
	if (*m_clientProductPerInstanceAttrPtr){
		if (!s_clientIdExpression.match(instanceName).hasMatch()){
			errorMessage = QStringLiteral("The name of the instance is its client ID: letters, digits, '_', '.' and '-'");

			return response;
		}

		clientProductId = productId + '-' + instanceName.toUtf8();
	}

	if (productId == GetOwnProductId() || clientProductId == GetOwnProductId()){
		errorMessage = QStringLiteral("A server token is issued to the server of another product");

		return response;
	}

	const QByteArray secretHash = QCryptographicHash::hash(secret.toUtf8(), QCryptographicHash::Sha256).toHex();
	const QDateTime now = QDateTime::currentDateTimeUtc();

	QMutexLocker locker(&m_instanceMutex);

	bool isRead = true;
	InstancePtr instancePtr = GetInstance(instanceId, &isRead);
	if (!isRead){
		errorMessage = QStringLiteral("The registered servers could not be read");

		return response;
	}

	const bool isNew = !instancePtr.IsValid();
	if (isNew){
		const int pendingCount = PurgePendingInstances();
		if (pendingCount < 0){
			errorMessage = QStringLiteral("The registered servers could not be read");

			return response;
		}

		if (pendingCount >= *m_maxPendingInstancesAttrPtr){
			errorMessage = QStringLiteral("Too many servers wait for the authorization. Try again later");

			return response;
		}

		// In a catalog of installations an entry is one server
		if (*m_clientProductPerInstanceAttrPtr){
			const QByteArrayList sameEntryIds = imtauth::CollectionSelection::SelectIds(
						*m_instanceCollectionCompPtr,
						imtauth::CollectionSelection::ColumnEquals("ClientProductId", clientProductId),
						{"ClientProductId"},
						&isRead);
			if (!isRead){
				errorMessage = QStringLiteral("The registered servers could not be read");

				return response;
			}

			for (const QByteArray& otherId : sameEntryIds){
				const InstancePtr otherPtr = GetInstance(otherId, &isRead);
				if (!isRead || (otherPtr.IsValid() && otherPtr->GetClientProductId() == clientProductId)){
					errorMessage = QStringLiteral("Another server is registered as '%1'. Choose another client ID").arg(QString::fromUtf8(clientProductId));

					return response;
				}
			}
		}

		instancePtr = m_instanceFactoryCompPtr.CreateInstance();
		if (!instancePtr.IsValid()){
			errorMessage = QStringLiteral("Unable to register the server");

			return response;
		}

		instancePtr->SetProductId(productId);
		instancePtr->SetClientProductId(clientProductId);
		instancePtr->SetInstanceName(instanceName);
		instancePtr->SetHostName(hostName);
		instancePtr->SetSecretHash(secretHash);
		instancePtr->SetStatus(imtauth::IServerInstance::S_PENDING);
		instancePtr->SetFirstSeenAt(now);
	}
	else if (instancePtr->GetSecretHash() != secretHash){
		errorMessage = QStringLiteral("Another server is registered with this instance ID");

		return response;
	}
	else if (instancePtr->GetProductId() != productId || instancePtr->GetClientProductId() != clientProductId){
		errorMessage = QStringLiteral("The server is registered as '%1'. Remove it there to register it anew").arg(QString::fromUtf8(instancePtr->GetClientProductId()));

		return response;
	}

	instancePtr->SetProductName(productName);
	instancePtr->SetProductVersion(productVersion);
	instancePtr->SetLastHostName(hostName);
	instancePtr->SetLastSeenAt(now);

	// A server of a product removed from the catalog waits for a new authorization
	if (instancePtr->GetStatus() == imtauth::IServerInstance::S_AUTHORIZED){
		const bool isListed = m_clientProductCatalogCompPtr->IsClientProduct(clientProductId, &isRead);
		if (!isRead){
			errorMessage = QStringLiteral("The client products of this server could not be read");

			return response;
		}

		if (!isListed){
			if (!RevokeInstanceToken(*instancePtr)){
				errorMessage = QStringLiteral("The token of the server could not be revoked");

				return response;
			}

			instancePtr->SetStatus(imtauth::IServerInstance::S_PENDING);
		}
	}

	// While this server takes servers without tokens, a token would be ignored and its sessions refused
	const bool areTokensEnabled = !m_receiverCompPtr.IsValid() || m_receiverCompPtr->IsEnabled();

	QByteArray token;
	if (areTokensEnabled && instancePtr->GetStatus() == imtauth::IServerInstance::S_AUTHORIZED){
		const TokenState tokenState = GetTokenState(*instancePtr);
		if (tokenState == TS_UNKNOWN){
			errorMessage = QStringLiteral("The token of the server could not be read");

			return response;
		}

		// A server that lost its token or holds another one (a restored database, a store shared by two servers) gets a new one, the old one is revoked
		bool isHeld = false;
		if (tokenState == TS_WORKING && !heldTokenHash.isEmpty()){
			const imtauth::IPersonalAccessTokenSharedPtr tokenPtr = m_tokenManagerCompPtr->GetToken(instancePtr->GetTokenId());
			isHeld = tokenPtr.IsValid() && tokenPtr->GetTokenHash() == heldTokenHash;
		}

		if (!isHeld){
			if (!RevokeInstanceToken(*instancePtr)){
				errorMessage = QStringLiteral("The former token of the server could not be revoked");

				return response;
			}

			token = IssueInstanceToken(*instancePtr, errorMessage);
			if (token.isEmpty()){
				return response;
			}
		}
	}

	if (!StoreInstance(instanceId, *instancePtr, isNew)){
		// The issued token is not given away: the server is not stored with it
		if (!token.isEmpty()){
			RevokeInstanceToken(*instancePtr);
		}

		errorMessage = QStringLiteral("The server could not be stored");

		return response;
	}

	response.status = imtauth::ToString(instancePtr->GetStatus());
	response.clientProductId = clientProductId;
	response.verificationCode = imtauth::GetVerificationCode(secretHash);
	response.serverTokensEnabled = areTokensEnabled;
	if (!token.isEmpty()){
		response.token = token;
	}

	if (areTokensEnabled && instancePtr->GetStatus() == imtauth::IServerInstance::S_AUTHORIZED){
		response.scopes.Emplace().FromList(instancePtr->GetScopes());
	}

	return response;
}


sdl::V1_0::imtauth::CServerInstanceScopesPayload CServerTokenControllerComp::OnAuthorizeServerInstance(
			const sdl::V1_0::imtauth::CAuthorizeServerInstanceGqlRequest& authorizeServerInstanceRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	sdl::V1_0::imtauth::CServerInstanceScopesPayload response;
	response.success = false;

	if (!CheckSuperuserSession(gqlRequest, errorMessage) || !CheckInstanceCollection(errorMessage)){
		return response;
	}

	const auto arguments = authorizeServerInstanceRequest.GetRequestedArguments();
	const QByteArray instanceId = arguments.input.has_value() && arguments.input->id ? QByteArray(*arguments.input->id) : QByteArray();
	QByteArrayList scopes = arguments.input.has_value() && arguments.input->scopes ? arguments.input->scopes->ToList() : QByteArrayList();
	if (!NormalizeScopes(scopes, errorMessage)){
		return response;
	}

	QMutexLocker locker(&m_instanceMutex);

	InstancePtr instancePtr = GetInstance(instanceId);
	if (!instancePtr.IsValid()){
		errorMessage = QStringLiteral("The server '%1' is not registered").arg(QString::fromUtf8(instanceId));

		return response;
	}

	if (instancePtr->GetStatus() == imtauth::IServerInstance::S_AUTHORIZED){
		errorMessage = QStringLiteral("The server is authorized already");

		return response;
	}

	const QString productName = instancePtr->GetProductName().isEmpty() ? QString::fromUtf8(instancePtr->GetProductId()) : instancePtr->GetProductName();
	const QString catalogName = *m_clientProductPerInstanceAttrPtr ? QStringLiteral("%1 (%2)").arg(productName, instancePtr->GetInstanceName()) : productName;
	if (!m_clientProductCatalogCompPtr->AddClientProduct(instancePtr->GetClientProductId(), catalogName, errorMessage)){
		return response;
	}

	// The token is issued at the next request of the server: only it knows the secret
	instancePtr->SetScopes(scopes);
	instancePtr->SetStatus(imtauth::IServerInstance::S_AUTHORIZED);
	if (!StoreInstance(instanceId, *instancePtr, false)){
		errorMessage = QStringLiteral("The authorization of the server could not be stored");

		return response;
	}

	response.success = true;
	response.scopes.Emplace().FromList(scopes);

	return response;
}


sdl::V1_0::imtauth::CServerInstanceScopesPayload CServerTokenControllerComp::OnUpdateServerInstanceScopes(
			const sdl::V1_0::imtauth::CUpdateServerInstanceScopesGqlRequest& updateServerInstanceScopesRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	sdl::V1_0::imtauth::CServerInstanceScopesPayload response;
	response.success = false;

	if (!CheckSuperuserSession(gqlRequest, errorMessage) || !CheckInstanceCollection(errorMessage)){
		return response;
	}

	const auto arguments = updateServerInstanceScopesRequest.GetRequestedArguments();
	const QByteArray instanceId = arguments.input.has_value() && arguments.input->id ? QByteArray(*arguments.input->id) : QByteArray();
	QByteArrayList scopes = arguments.input.has_value() && arguments.input->scopes ? arguments.input->scopes->ToList() : QByteArrayList();
	if (!NormalizeScopes(scopes, errorMessage)){
		return response;
	}

	QMutexLocker locker(&m_instanceMutex);

	InstancePtr instancePtr = GetInstance(instanceId);
	if (!instancePtr.IsValid()){
		errorMessage = QStringLiteral("The server '%1' is not registered").arg(QString::fromUtf8(instanceId));

		return response;
	}

	if (instancePtr->GetStatus() != imtauth::IServerInstance::S_AUTHORIZED){
		errorMessage = QStringLiteral("The server is not authorized");

		return response;
	}

	// The token first: the next request with it holds the new permissions
	const TokenState tokenState = GetTokenState(*instancePtr);
	if (tokenState == TS_UNKNOWN){
		errorMessage = QStringLiteral("The token of the server could not be read");

		return response;
	}

	if (tokenState == TS_WORKING && !m_tokenManagerCompPtr->SetTokenScopes(instancePtr->GetTokenId(), scopes)){
		errorMessage = QStringLiteral("Unable to change the permissions of the token of the server");

		return response;
	}

	instancePtr->SetScopes(scopes);
	if (!StoreInstance(instanceId, *instancePtr, false)){
		errorMessage = QStringLiteral("The permissions of the server could not be stored");

		return response;
	}

	response.success = true;
	response.scopes.Emplace().FromList(scopes);

	return response;
}


sdl::V1_0::imtauth::CServerInstanceChangePayload CServerTokenControllerComp::OnRejectServerInstance(
			const sdl::V1_0::imtauth::CRejectServerInstanceGqlRequest& rejectServerInstanceRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	sdl::V1_0::imtauth::CServerInstanceChangePayload response;
	response.success = false;

	if (!CheckSuperuserSession(gqlRequest, errorMessage) || !CheckInstanceCollection(errorMessage)){
		return response;
	}

	const auto arguments = rejectServerInstanceRequest.GetRequestedArguments();
	const QByteArray instanceId = arguments.input.has_value() && arguments.input->id ? QByteArray(*arguments.input->id) : QByteArray();

	QMutexLocker locker(&m_instanceMutex);

	InstancePtr instancePtr = GetInstance(instanceId);
	if (!instancePtr.IsValid()){
		errorMessage = QStringLiteral("The server '%1' is not registered").arg(QString::fromUtf8(instanceId));

		return response;
	}

	// A rejected server stops at once
	if (!RevokeInstanceToken(*instancePtr)){
		errorMessage = QStringLiteral("The token of the server could not be revoked");

		return response;
	}

	instancePtr->SetStatus(imtauth::IServerInstance::S_REJECTED);
	response.success = StoreInstance(instanceId, *instancePtr, false);
	if (!*response.success){
		errorMessage = QStringLiteral("The rejection of the server could not be stored");
	}

	return response;
}


sdl::V1_0::imtauth::CServerInstanceChangePayload CServerTokenControllerComp::OnRemoveServerInstance(
			const sdl::V1_0::imtauth::CRemoveServerInstanceGqlRequest& removeServerInstanceRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	sdl::V1_0::imtauth::CServerInstanceChangePayload response;
	response.success = false;

	if (!CheckSuperuserSession(gqlRequest, errorMessage) || !CheckInstanceCollection(errorMessage)){
		return response;
	}

	const auto arguments = removeServerInstanceRequest.GetRequestedArguments();
	const QByteArray instanceId = arguments.input.has_value() && arguments.input->id ? QByteArray(*arguments.input->id) : QByteArray();

	QMutexLocker locker(&m_instanceMutex);

	InstancePtr instancePtr = GetInstance(instanceId);
	if (!instancePtr.IsValid()){
		errorMessage = QStringLiteral("The server '%1' is not registered").arg(QString::fromUtf8(instanceId));

		return response;
	}

	if (!RevokeInstanceToken(*instancePtr)){
		errorMessage = QStringLiteral("The token of the server could not be revoked");

		return response;
	}

	response.success = m_instanceCollectionCompPtr->RemoveElements({instanceId});
	if (!*response.success){
		errorMessage = QStringLiteral("The server could not be removed");
	}

	return response;
}


// private methods

bool CServerTokenControllerComp::CheckSuperuserSession(const ::imtgql::CGqlRequest& gqlRequest, QString& errorMessage) const
{
	if (!IsSuperuserSessionRequest(gqlRequest)){
		errorMessage = QStringLiteral("The servers of products are managed by a superuser session");

		return false;
	}

	return true;
}


bool CServerTokenControllerComp::CheckInstanceCollection(QString& errorMessage) const
{
	if (!m_instanceCollectionCompPtr.IsValid() || !m_instanceFactoryCompPtr.IsValid()){
		errorMessage = QStringLiteral("%1 does not take servers of products").arg(QString::fromUtf8(GetOwnProductId()));

		return false;
	}

	return true;
}


QByteArray CServerTokenControllerComp::GetOwnProductId() const
{
	return m_permissionTreeCompPtr->GetProductId();
}


CServerTokenControllerComp::InstancePtr CServerTokenControllerComp::GetInstance(const QByteArray& instanceId, bool* isReadPtr) const
{
	if (isReadPtr != nullptr){
		*isReadPtr = true;
	}

	if (!imtbase::isValidUuid(instanceId)){
		return InstancePtr();
	}

	// Selected by the ID, so a failed read is told from an absent server
	bool isRead = true;
	const QByteArrayList ids = imtauth::CollectionSelection::SelectIds(
				*m_instanceCollectionCompPtr,
				imtauth::CollectionSelection::ColumnEquals("Id", instanceId),
				QByteArrayList(),
				&isRead);
	if (!isRead){
		if (isReadPtr != nullptr){
			*isReadPtr = false;
		}

		return InstancePtr();
	}

	if (!ids.contains(instanceId)){
		return InstancePtr();
	}

	imtbase::IObjectCollection::DataPtr dataPtr;
	const imtauth::IServerInstance* storedPtr = m_instanceCollectionCompPtr->GetObjectData(instanceId, dataPtr)
				? dynamic_cast<const imtauth::IServerInstance*>(dataPtr.GetPtr())
				: nullptr;
	InstancePtr instancePtr;
	if (storedPtr != nullptr){
		instancePtr = m_instanceFactoryCompPtr.CreateInstance();
	}
	if (!instancePtr.IsValid() || !instancePtr->CopyFrom(*storedPtr)){
		if (isReadPtr != nullptr){
			*isReadPtr = false;
		}

		return InstancePtr();
	}

	return instancePtr;
}


bool CServerTokenControllerComp::StoreInstance(const QByteArray& instanceId, const imtauth::IServerInstance& instance, bool isNew) const
{
	if (isNew){
		return m_instanceCollectionCompPtr->InsertNewObject(*m_instanceTypeIdAttrPtr, QString(), QString(), &instance, instanceId) == instanceId;
	}

	return m_instanceCollectionCompPtr->SetObjectData(instanceId, instance);
}


int CServerTokenControllerComp::PurgePendingInstances() const
{
	bool isRead = true;
	const QByteArrayList pendingIds = imtauth::CollectionSelection::SelectIds(
				*m_instanceCollectionCompPtr,
				imtauth::CollectionSelection::ColumnEquals("Status", imtauth::ToString(imtauth::IServerInstance::S_PENDING).toUtf8()),
				{"Status"},
				&isRead);
	if (!isRead){
		return -1;
	}

	const QDateTime oldest = QDateTime::currentDateTimeUtc().addSecs(-qint64(*m_pendingLifetimeAttrPtr));

	int pendingCount = 0;
	QByteArrayList staleIds;
	for (const QByteArray& instanceId : pendingIds){
		const InstancePtr instancePtr = GetInstance(instanceId, &isRead);
		if (!isRead){
			return -1;
		}

		// A collection that does not know the filter returns every server
		if (!instancePtr.IsValid() || instancePtr->GetStatus() != imtauth::IServerInstance::S_PENDING){
			continue;
		}

		// A pending server never had a token: nothing to revoke
		if (instancePtr->GetTokenId().isEmpty() && instancePtr->GetLastSeenAt().isValid() && instancePtr->GetLastSeenAt() < oldest){
			staleIds.append(instanceId);
		}
		else{
			++pendingCount;
		}
	}

	if (!staleIds.isEmpty() && !m_instanceCollectionCompPtr->RemoveElements(staleIds)){
		return -1;
	}

	return pendingCount;
}


CServerTokenControllerComp::TokenState CServerTokenControllerComp::GetTokenState(const imtauth::IServerInstance& instance) const
{
	const QByteArray tokenId = instance.GetTokenId();
	if (tokenId.isEmpty()){
		return TS_NONE;
	}

	const imtauth::IPersonalAccessTokenSharedPtr tokenPtr = m_tokenManagerCompPtr->GetToken(tokenId);
	if (tokenPtr.IsValid()){
		return tokenPtr->IsRevoked() ? TS_REVOKED : TS_WORKING;
	}

	// Not found, or not read: the list of the tokens of its product tells
	bool isRead = false;
	const QByteArrayList tokenIds = m_tokenManagerCompPtr->GetServerTokenIds(instance.GetClientProductId(), &isRead);
	if (!isRead || tokenIds.contains(tokenId)){
		return TS_UNKNOWN;
	}

	return TS_NONE;
}


bool CServerTokenControllerComp::RevokeInstanceToken(const imtauth::IServerInstance& instance) const
{
	switch (GetTokenState(instance)){
	case TS_WORKING:
		return m_tokenManagerCompPtr->RevokeToken(instance.GetTokenId());
	case TS_UNKNOWN:
		return false;
	default:
		return true;
	}
}


QByteArray CServerTokenControllerComp::IssueInstanceToken(imtauth::IServerInstance& instance, QString& errorMessage) const
{
	QByteArrayList scopes = instance.GetScopes();
	if (!NormalizeScopes(scopes, errorMessage)){
		return QByteArray();
	}

	const QString instanceName = instance.GetInstanceName().isEmpty() ? instance.GetHostName() : instance.GetInstanceName();

	// No expiration: it would stop a working server
	const imtauth::IPersonalAccessTokenManager::TokenCreationResult result = m_tokenManagerCompPtr->CreateToken(
				QByteArray(),
				GetOwnProductId(),
				instanceName.isEmpty() ? QString::fromUtf8(instance.GetProductId()) : instanceName,
				QStringLiteral("Issued to the authorized server of %1").arg(QString::fromUtf8(instance.GetClientProductId())),
				scopes,
				QDateTime(),
				instance.GetClientProductId());
	if (!result.success){
		errorMessage = QStringLiteral("Unable to create the token of the server");

		return QByteArray();
	}

	instance.SetTokenId(result.tokenId);

	return result.rawToken;
}


bool CServerTokenControllerComp::NormalizeScopes(QByteArrayList& scopes, QString& errorMessage) const
{
	imtlic::CProductInfo tree;
	BuildTokenTree(tree);

	// Only the permissions of the tree are held, in its order
	const QByteArrayList catalog = imtlic::CollectProductPermissions(tree);

	const QByteArrayList requested = scopes;

	// A group stands for the permissions in it
	QByteArrayList held;
	for (const QByteArray& permissionId : requested){
		bool isKnown = false;
		for (const QByteArray& catalogId : catalog){
			if (catalogId == imtauth::s_resetUserPasswordPermission
						? permissionId == catalogId : imtauth::HasPermission(QByteArrayList{catalogId}, permissionId)){
				held.append(catalogId);
				isKnown = true;
			}
		}

		if (!isKnown){
			errorMessage = QStringLiteral("The permission '%1' cannot be given to a server token").arg(QString::fromUtf8(permissionId));

			return false;
		}
	}

	held += imtlic::CollectImpliedPermissions(tree, held);
	if (!requested.contains(imtauth::s_resetUserPasswordPermission)){
		held.removeAll(imtauth::s_resetUserPasswordPermission);
	}

	const QSet<QByteArray> heldSet(held.cbegin(), held.cend());
	scopes.clear();
	for (const QByteArray& catalogId : catalog){
		if (heldSet.contains(catalogId)){
			scopes.append(catalogId);
		}
	}

	return true;
}


void CServerTokenControllerComp::BuildTokenTree(imtlic::CProductInfo& tree) const
{
	// The tree resolves the requirements
	tree.SetProductId(GetOwnProductId());

	// A product takes only an identifiable feature at its root
	auto addFeature = [this, &tree](const QByteArray& featureId, const imtlic::IFeatureInfo& sourceInfo){
		imtlic::CIdentifiableFeatureInfo featureInfo;
		if (featureInfo.imtlic::CFeatureInfo::CopyFrom(sourceInfo)){
			featureInfo.SetObjectUuid(featureId);
			// The configured provider supplements matching roots only. These scopes bound a
			// server token; they do not grant the caller a product or organization role.
			if (m_organizationPermissionsCompPtr.IsValid()){
				const auto scopeRootPtr = m_organizationPermissionsCompPtr->GetFeatureInfo(featureInfo.GetFeatureId());
				if (scopeRootPtr.IsValid()){
					imtlic::MergeSubFeatures(*scopeRootPtr, featureInfo);
				}
			}
			tree.AddFeature(featureId, featureInfo);
		}
	};

	VisitTreeFeatures(addFeature);
	if (*m_offerResetUserPasswordAttrPtr){
		const QByteArray featureId = imtauth::s_resetUserPasswordPermission.mid(1);
		imtlic::CIdentifiableFeatureInfo permission;
		const QByteArray objectId = QByteArrayLiteral("d4bfefbe-22f7-4050-88d3-24731eb243b6");
		permission.SetObjectUuid(objectId);
		permission.SetFeatureId(featureId);
		permission.SetFeatureName(QStringLiteral("Reset user passwords"));
		permission.SetFeatureDescription(QStringLiteral("Allow this server to forward a superuser's password reset for any account, including accounts shared across products."));
		permission.SetIsPermission(true);
		tree.AddFeature(objectId, permission);
	}
}


bool CServerTokenControllerComp::VisitTreeFeatures(const std::function<void(const QByteArray&, const imtlic::IFeatureInfo&)>& visitor) const
{
	imtbase::IObjectCollection* featureCollectionPtr = m_permissionTreeCompPtr->GetFeatures();
	if (featureCollectionPtr == nullptr){
		return false;
	}

	for (const imtbase::ICollectionInfo::Id& featureId : featureCollectionPtr->GetElementIds()){
		imtbase::IObjectCollection::DataPtr dataPtr;
		const imtlic::IFeatureInfo* featureInfoPtr = featureCollectionPtr->GetObjectData(featureId, dataPtr)
					? dynamic_cast<const imtlic::IFeatureInfo*>(dataPtr.GetPtr())
					: nullptr;
		if (featureInfoPtr != nullptr){
			visitor(featureId, *featureInfoPtr);
		}
	}

	return true;
}



} // namespace imtauthgql
