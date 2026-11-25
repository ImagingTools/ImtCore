// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauthgql/CConnectedProductCollectionControllerComp.h>


// Qt includes
#include <QtCore/QUuid>

// ImtCore includes
#include <imtauth/CConnectedProduct.h>
#include <imtauth/CConnectedProductDocumentValidatorComp.h>
#include <imtauth/CProductPermissionSnapshot.h>
#include <imtauthgql/imtauthgql.h>
#include <imtauthgql/CConnectedProductRepresentation.h>
#include <imtbase/IObjectCollectionIterator.h>
#include <imtauth/imtauth.h>
#include <imtservergql/imtservergql.h>
#include <GeneratedFiles/imtauthsdl/SDL/1.0/CPP/ConnectedProducts.h>
#include <GeneratedFiles/imtbasesdl/SDL/1.0/CPP/ImtCollection.h>


namespace imtauthgql
{


// A server with a token reports at least every few minutes: it publishes and its subscriptions are checked
static const qint64 s_onlineSeconds = 10 * 60;

// A stored tree holds the whole permission tree of a product, the list of products needs only its version


// reimplemented (sdl::V1_0::imtauth::CConnectedProductCollectionControllerCompBase)

bool CConnectedProductCollectionControllerComp::CreateRepresentationFromObject(
			const imtbase::IObjectCollectionIterator& objectCollectionIterator,
			const sdl::V1_0::imtauth::CConnectedProductsListGqlRequest& listRequest,
			sdl::V1_0::imtauth::CConnectedProductItemData& representationObject,
			QString& errorMessage) const
{
	imtbase::IObjectCollection::DataPtr dataPtr;
	const imtauth::IConnectedProduct* productPtr = objectCollectionIterator.GetObjectData(dataPtr) ? dynamic_cast<const imtauth::IConnectedProduct*>(dataPtr.GetPtr()) : nullptr;
	if (productPtr == nullptr){
		errorMessage = QStringLiteral("Unable to read the product '%1'").arg(QString::fromUtf8(objectCollectionIterator.GetObjectId()));

		return false;
	}

	const auto requestInfo = listRequest.GetRequestInfo();
	if (requestInfo.items.isIdRequested){
		representationObject.id = objectCollectionIterator.GetObjectId();
	}
	if (requestInfo.items.isTypeIdRequested){
		representationObject.typeId = objectCollectionIterator.GetObjectTypeId();
	}
	if (requestInfo.items.isProductIdRequested){
		representationObject.productId = productPtr->GetProductId();
	}
	if (requestInfo.items.isProductNameRequested){
		representationObject.productName = productPtr->GetProductName();
	}
	if (requestInfo.items.isProductDescriptionRequested){
		representationObject.productDescription = productPtr->GetProductDescription();
	}
	if (requestInfo.items.isBaseProductIdRequested || requestInfo.items.isClientIdRequested){
		QByteArray baseProductId;
		QByteArray clientId;
		CConnectedProductRepresentation::SplitCatalogId(productPtr->GetProductId(), m_enrollmentStoreCompPtr.GetPtr(), baseProductId, clientId);
		representationObject.baseProductId = baseProductId;
		representationObject.clientId = clientId;
	}
	if (requestInfo.items.isLocationRequested){
		representationObject.location = productPtr->GetLocation();
	}
	if (requestInfo.items.isAccessUrlRequested){
		representationObject.accessUrl = productPtr->GetAccessUrl();
	}
	if (requestInfo.items.isProjectIdRequested){
		representationObject.projectId = productPtr->GetProjectId();
	}
	if (requestInfo.items.isIsOnlineRequested){
		representationObject.isOnline = m_statusProviderCompPtr.IsValid() && m_statusProviderCompPtr->IsProductConnected(productPtr->GetProductId());
	}
	if (requestInfo.items.isLastConnectedAtRequested){
		representationObject.lastConnectedAt = CConnectedProductRepresentation::GetLastConnectedAt(productPtr->GetProductId(), m_statusProviderCompPtr.GetPtr());
	}
	FillServerState(productPtr->GetProductId(), listRequest, representationObject);
	if (requestInfo.items.isAddedRequested){
		representationObject.added = objectCollectionIterator.GetElementInfo("Added").toDateTime().toUTC().toLocalTime().toString("dd.MM.yyyy hh:mm:ss");
	}
	if (requestInfo.items.isLastModifiedRequested){
		representationObject.lastModified = objectCollectionIterator.GetElementInfo("LastModified").toDateTime().toUTC().toLocalTime().toString("dd.MM.yyyy hh:mm:ss");
	}

	return true;
}


istd::IChangeableUniquePtr CConnectedProductCollectionControllerComp::CreateObjectFromRepresentation(
			const sdl::V1_0::imtauth::CConnectedProductData& representation,
			QByteArray& newObjectId,
			QString& errorMessage) const
{
	const QByteArray productId = representation.productId ? QByteArray(*representation.productId) : QByteArray();
	QString name = representation.name ? QString(*representation.name) : QString();
	if (name.isEmpty()){
		// An installed product is named by its catalog ID <ProductId>-<ClientId>
		name = QString::fromUtf8(productId);
	}
	if (name.isEmpty()){
		errorMessage = QStringLiteral("Product name can't be empty!");

		return nullptr;
	}

	if (!imtauth::CConnectedProductDocumentValidatorComp::CheckProductIdUnique(*m_objectCollectionCompPtr, QByteArray(), productId, errorMessage)){
		return nullptr;
	}

	QByteArray objectId = representation.id ? QByteArray(*representation.id) : QByteArray();
	if (objectId.isEmpty()){
		objectId = QUuid::createUuid().toString(QUuid::WithoutBraces).toUtf8();
	}

	imtauth::IConnectedProductUniquePtr instancePtr = CreateProductEntry(
				objectId,
				productId,
				name,
				representation.description ? QString(*representation.description) : QString());
	if (!instancePtr.IsValid()){
		errorMessage = QStringLiteral("Unable to create a product entry");

		return nullptr;
	}

	if (!CConnectedProductRepresentation::ApplyRepresentation(representation, m_secretProtectorCompPtr.GetPtr(), *instancePtr, errorMessage)){
		return nullptr;
	}

	newObjectId = objectId;

	return instancePtr;
}


bool CConnectedProductCollectionControllerComp::CreateRepresentationFromObject(
			const istd::IChangeable& data,
			const sdl::V1_0::imtauth::CConnectedProductItemGqlRequest& /*itemRequest*/,
			sdl::V1_0::imtauth::CConnectedProductData& representationPayload,
			QString& errorMessage) const
{
	const imtauth::CIdentifiableConnectedProduct* productPtr = dynamic_cast<const imtauth::CIdentifiableConnectedProduct*>(&data);
	if (productPtr == nullptr){
		errorMessage = QStringLiteral("Unable to read the product entry");

		return false;
	}

	representationPayload.id = productPtr->GetObjectUuid();
	representationPayload.productId = productPtr->GetProductId();
	representationPayload.name = productPtr->GetProductName();
	representationPayload.description = productPtr->GetProductDescription();
	CConnectedProductRepresentation::FillRepresentation(*productPtr, m_enrollmentStoreCompPtr.GetPtr(), m_statusProviderCompPtr.GetPtr(), representationPayload);

	return true;
}


bool CConnectedProductCollectionControllerComp::UpdateObjectFromRepresentationRequest(
			const ::imtgql::CGqlRequest& /*rawGqlRequest*/,
			const sdl::V1_0::imtauth::CConnectedProductUpdateGqlRequest& updateRequest,
			istd::IChangeable& object,
			QString& errorMessage) const
{
	const auto arguments = updateRequest.GetRequestedArguments();
	imtauth::IConnectedProduct* productPtr = dynamic_cast<imtauth::IConnectedProduct*>(&object);
	if (productPtr == nullptr || !arguments.input.has_value() || !arguments.input->item.has_value()){
		errorMessage = QStringLiteral("Unable to update the product entry");

		return false;
	}

	// The tokens, the roles and the permission tree refer to the product by this ID
	const sdl::V1_0::imtauth::CConnectedProductData& representation = *arguments.input->item;
	if (representation.productId && *representation.productId != productPtr->GetProductId()){
		errorMessage = QStringLiteral("The product ID cannot be changed");

		return false;
	}

	const QString name = representation.name ? QString(*representation.name) : productPtr->GetProductName();
	if (name.isEmpty()){
		errorMessage = QStringLiteral("Product name can't be empty!");

		return false;
	}

	productPtr->SetProductName(name);
	if (representation.description){
		productPtr->SetProductDescription(*representation.description);
	}

	return CConnectedProductRepresentation::ApplyRepresentation(representation, m_secretProtectorCompPtr.GetPtr(), *productPtr, errorMessage);
}


// reimplemented (imtservergql::CObjectCollectionControllerCompBase)

bool CConnectedProductCollectionControllerComp::OnBeforeRemoveElements(const QByteArrayList& elementIds, const ::imtgql::CGqlRequest& gqlRequest, QString& errorMessage) const
{
	for (const QByteArray& elementId : elementIds){
		imtbase::IObjectCollection::DataPtr dataPtr;
		const imtauth::IConnectedProduct* productPtr = m_objectCollectionCompPtr->GetObjectData(elementId, dataPtr) ? dynamic_cast<const imtauth::IConnectedProduct*>(dataPtr.GetPtr()) : nullptr;
		if (productPtr == nullptr){
			errorMessage = QStringLiteral("Unable to read the product '%1'").arg(QString::fromUtf8(elementId));

			return false;
		}

		if (!GetOwnProductId().isEmpty() && productPtr->GetProductId() == GetOwnProductId()){
			errorMessage = QStringLiteral("This server cannot be removed from its own catalog");

			return false;
		}

		// A removed product keeps no working server; a failed revocation keeps the product to repeat the removal
		bool isRead = false;
		const QByteArrayList tokenIds = m_tokenManagerCompPtr->GetServerTokenIds(productPtr->GetProductId(), &isRead);
		if (!isRead){
			errorMessage = QStringLiteral("The tokens of the product '%1' could not be read. Try again.").arg(QString::fromUtf8(productPtr->GetProductId()));

			return false;
		}

		for (const QByteArray& tokenId : tokenIds){
			imtauth::IPersonalAccessTokenSharedPtr tokenPtr = m_tokenManagerCompPtr->GetToken(tokenId);
			if (!tokenPtr.IsValid() || (!tokenPtr->IsRevoked() && !m_tokenManagerCompPtr->RevokeToken(tokenId))){
				errorMessage = QStringLiteral("Unable to revoke the token '%1' of the product").arg(QString::fromUtf8(tokenId));

				return false;
			}
		}
	}

	return BaseClass::OnBeforeRemoveElements(elementIds, gqlRequest, errorMessage);
}


// reimplemented (imtservergql::CPermissibleGqlRequestHandlerComp)

bool CConnectedProductCollectionControllerComp::CheckPermissions(const imtgql::CGqlRequest& gqlRequest, QString& errorMessage) const
{
	if (IsSuperuserSessionRequest(gqlRequest)){
		return true;
	}

	// With the command permissions and their checker the permissions of a user decide on every command.
	// A superuser coming with a personal token (no session of its own) is not let through by them.
	if (m_commandPermissionsCompPtr.IsValid() && m_checkPermissionCompPtr.IsValid() && !IsSuperuserRequest(gqlRequest)){
		return BaseClass::CheckPermissions(gqlRequest, errorMessage);
	}

	// The list carries no secrets: a user holding the permission may read it, e.g. to choose a product.
	// A collection view needs the column headers and the visual status (name) of an entry as well.
	const QByteArray listPermissionId = m_listPermissionIdAttrPtr.IsValid() ? *m_listPermissionIdAttrPtr : QByteArray();
	const imtgql::IGqlContext* contextPtr = gqlRequest.GetRequestContext();
	if (listPermissionId.isEmpty() || contextPtr == nullptr){
		return false;
	}

	const QByteArray commandId = gqlRequest.GetCommandId();
	const bool isListReading =
				commandId == QByteArrayLiteral("ConnectedProductsList") ||
				commandId == sdl::V1_0::imtbase::CGetCollectionHeadersGqlRequest::GetCommandId() ||
				commandId == sdl::V1_0::imtbase::CGetObjectVisualStatusGqlRequest::GetCommandId();
	if (!isListReading){
		return false;
	}

	return imtauth::HasPermission(imtservergql::GetUserPermissions(*contextPtr), listPermissionId);
}


QJsonObject CConnectedProductCollectionControllerComp::CreateInternalResponse(const imtgql::CGqlRequest& gqlRequest, QString& errorMessage) const
{
	// With the first request: at the start of the server the database may not be there yet
	EnsureOwnProduct();

	return BaseClass::CreateInternalResponse(gqlRequest, errorMessage);
}


// private methods

void CConnectedProductCollectionControllerComp::EnsureOwnProduct() const
{
	const QByteArray productId = GetOwnProductId();
	if (productId.isEmpty()){
		return;
	}

	QMutexLocker locker(&m_ownProductMutex);
	if (m_isOwnProductEnsured){
		return;
	}

	if (!m_clientProductCatalogCompPtr.IsValid()){
		return;
	}

	// The catalog keeps this server as well; it is told apart by its product ID
	const QString name = m_ownProductCompPtr->GetName().isEmpty() ? QString::fromUtf8(productId) : m_ownProductCompPtr->GetName();
	QString errorMessage;
	m_isOwnProductEnsured = m_clientProductCatalogCompPtr->AddClientProduct(productId, name, errorMessage);
}


imtauth::IConnectedProductUniquePtr CConnectedProductCollectionControllerComp::CreateProductEntry(
			const QByteArray& objectId,
			const QByteArray& productId,
			const QString& name,
			const QString& description) const
{
	imtauth::IConnectedProductUniquePtr instancePtr = m_productFactCompPtr.CreateInstance();
	imtauth::CIdentifiableConnectedProduct* productPtr = dynamic_cast<imtauth::CIdentifiableConnectedProduct*>(instancePtr.GetPtr());
	if (productPtr == nullptr){
		return nullptr;
	}

	productPtr->SetObjectUuid(objectId);
	productPtr->SetProductId(productId);
	productPtr->SetProductName(name);
	productPtr->SetProductDescription(description);

	return instancePtr;
}


QByteArray CConnectedProductCollectionControllerComp::GetOwnProductId() const
{
	return m_ownProductCompPtr.IsValid() ? m_ownProductCompPtr->GetProductId() : QByteArray();
}


QString CConnectedProductCollectionControllerComp::GetPublishedVersion(const QByteArray& productId) const
{
	if (!m_snapshotCollectionCompPtr.IsValid()){
		return QString();
	}

	imtbase::IObjectCollection::DataPtr dataPtr;
	const imtauth::CProductPermissionSnapshot* snapshotPtr = imtauth::GetProductPermissionSnapshot(*m_snapshotCollectionCompPtr, productId, dataPtr);

	return snapshotPtr != nullptr ? snapshotPtr->GetProductVersion() : QString();
}


void CConnectedProductCollectionControllerComp::FillServerState(
			const QByteArray& productId,
			const sdl::V1_0::imtauth::CConnectedProductsListGqlRequest& listRequest,
			sdl::V1_0::imtauth::CConnectedProductItemData& representationObject) const
{
	const auto requestInfo = listRequest.GetRequestInfo();

	if (requestInfo.items.isProductVersionRequested){
		representationObject.productVersion = GetPublishedVersion(productId);
	}

	if (!requestInfo.items.isStatusRequested && !requestInfo.items.isTokenCreatedAtRequested && !requestInfo.items.isLastUsedAtRequested && !requestInfo.items.isEnrollmentStatusRequested){
		return;
	}

	imtauth::IServerEnrollmentStore::Enrollment enrollment;
	const bool isEnrolled = m_enrollmentStoreCompPtr.IsValid() && m_enrollmentStoreCompPtr->GetEnrollment(productId, enrollment);
	if (requestInfo.items.isEnrollmentStatusRequested && isEnrolled){
		representationObject.enrollmentStatus = imtauth::ToString(enrollment.status);
	}

	QDateTime oldestTokenTime;
	QDateTime lastUsedTime;
	bool hasActiveToken = false;
	bool areTokensRead = false;
	for (const QByteArray& tokenId : m_tokenManagerCompPtr->GetServerTokenIds(productId, &areTokensRead)){
		imtauth::IPersonalAccessTokenSharedPtr tokenPtr = m_tokenManagerCompPtr->GetToken(tokenId);
		if (!tokenPtr.IsValid() || tokenPtr->IsRevoked()){
			continue;
		}

		hasActiveToken = true;
		if (!oldestTokenTime.isValid() || tokenPtr->GetCreatedAt() < oldestTokenTime){
			oldestTokenTime = tokenPtr->GetCreatedAt();
		}
		if (tokenPtr->GetLastUsedAt().isValid() && (!lastUsedTime.isValid() || tokenPtr->GetLastUsedAt() > lastUsedTime)){
			lastUsedTime = tokenPtr->GetLastUsedAt();
		}
	}

	if (requestInfo.items.isTokenCreatedAtRequested && oldestTokenTime.isValid()){
		representationObject.tokenCreatedAt = oldestTokenTime.toLocalTime().toString("dd.MM.yyyy");
	}
	if (requestInfo.items.isLastUsedAtRequested && lastUsedTime.isValid()){
		representationObject.lastUsedAt = lastUsedTime.toLocalTime().toString("dd.MM.yyyy hh:mm:ss");
	}
	if (requestInfo.items.isStatusRequested){
		QString status;
		if (!GetOwnProductId().isEmpty() && productId == GetOwnProductId()){
			status = QStringLiteral("This server");
		}
		else if (isEnrolled && enrollment.status == imtauth::IServerEnrollmentStore::ES_PENDING){
			status = QStringLiteral("Waiting for approval");
		}
		else if (isEnrolled && enrollment.status == imtauth::IServerEnrollmentStore::ES_REJECTED){
			status = QStringLiteral("Rejected");
		}
		else if (!areTokensRead){
			status = QStringLiteral("Unknown");
		}
		else if (!hasActiveToken){
			status = QStringLiteral("No token");
		}
		else if (m_statusProviderCompPtr.IsValid()){
			status = CConnectedProductRepresentation::GetConnectionStatus(productId, m_statusProviderCompPtr.GetPtr());
		}
		else if (!lastUsedTime.isValid()){
			status = QStringLiteral("Never connected");
		}
		else{
			status = lastUsedTime.secsTo(QDateTime::currentDateTimeUtc()) < s_onlineSeconds ? QStringLiteral("Online") : QStringLiteral("Offline");
		}

		representationObject.status = status;
	}
}


} // namespace imtauthgql
