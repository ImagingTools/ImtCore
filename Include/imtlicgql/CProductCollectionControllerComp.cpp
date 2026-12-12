// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtlicgql/CProductCollectionControllerComp.h>

// std includes
#include <algorithm>
#include <memory>

// Qt includes
#include <QtCore/QCryptographicHash>
#include <QtCore/QDataStream>
#include <QtCore/QIODevice>
#include <QtCore/QMap>
#include <QtCore/QUuid>

// ACF includes
#include <istd/TDelPtr.h>
#include <ilog/CMessageContainer.h>
#include <iprm/CParamsSet.h>
#include <idoc/IDocumentMetaInfo.h>

// ImtCore includes
#include <GeneratedFiles/imtbasesdl/SDL/1.0/CPP/ImtCollection.h>
#include <GeneratedFiles/imtlicsdl/SDL/1.0/CPP/Products.h>
#include <imtauth/CTenantFilterParam.h>
#include <imtbase/CComplexCollectionFilter.h>
#include <imtcol/imtcol.h>
#include <imtcol/CDocumentIdFilter.h>
#include <imtlic/CLicenseDefinition.h>
#include <imtlic/CProductInfo.h>
#include <imtlic/IFeatureInfo.h>
#include <imtlicgql/imtlicgql.h>
#include <imtgql/imtgql.h>
#include <imtlicgql/ProductRepresentation.h>
#include <imtservergql/DocumentSharing.h>
#include <imtservergql/CTagInfoRepresentation.h>
#include <imtservergql/imtservergql.h>
#include <imttaggql/imttaggql.h>


namespace imtlicgql
{


// protected methods


sdl::V1_0::imtbase::CImportObjectPayload CProductCollectionControllerComp::OnImportObject(
			const sdl::V1_0::imtbase::CImportObjectGqlRequest& importObjectRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	sdl::V1_0::imtbase::CImportObjectPayload response;
	response.success = false;
	const auto arguments = importObjectRequest.GetRequestedArguments();
	if (!arguments.input){
		errorMessage = QStringLiteral("Import parameters are missing");
		return response;
	}

	const auto& input = *arguments.input;
	const bool preview = input.preview.value_or(false);
	const QString expectedPreview = input.expectedPreview.value_or(QString());
	const bool needsPlan = preview || !expectedPreview.isEmpty();
	const auto* contextPtr = gqlRequest.GetRequestContext();
	if (needsPlan && (contextPtr == nullptr || contextPtr->GetPrincipalKind() != imtgql::IGqlContext::PK_USER || contextPtr->GetUserId().isEmpty())){
		errorMessage = QStringLiteral("An import preview requires an authenticated user");
		return response;
	}

	PreparedObjectImport prepared;
	const QByteArray data = QByteArray::fromBase64(input.fileData.value_or(QByteArray()));
	// Preview checks the uploaded UUID only against the request space in BuildImportPreview.
	const auto idCheck = preview ? ImportIdCheck::DeferToCaller : ImportIdCheck::RequireUnused;
	if (!PrepareObjectImport(input, data, gqlRequest, idCheck, prepared, errorMessage)){
		return sdl::V1_0::imtbase::CImportObjectPayload();
	}

	if (needsPlan){
		QList<sdl::V1_0::imtbase::CImportPreviewChange> featureChanges;
		if (!BuildImportPreview(gqlRequest, prepared.objectId, *prepared.objectPtr.GetPtr(), featureChanges, errorMessage)){
			return response;
		}

		// A consistency check, not an authorization token. Apply still checks all permissions.
		imtbase::TenantType tenantType = imtbase::TT_ORGANIZATION;
		const QByteArray tenantId = imtgql::GetDataTenantId(*contextPtr, tenantType);
		QByteArray canonicalPlan;
		QDataStream planStream(&canonicalPlan, QIODevice::WriteOnly);
		planStream << contextPtr->GetUserId() << contextPtr->GetProductId() << tenantId << int(tenantType)
			<< input.collectionId.value_or(QByteArray()) << prepared.typeId << prepared.name << prepared.description
			<< input.mimeType.value_or(QString()) << QCryptographicHash::hash(data, QCryptographicHash::Sha256);
		for (const auto& featureChange : std::as_const(featureChanges)){
			planStream << featureChange.name.value_or(QString()) << featureChange.replacesExisting.value_or(false);
		}
		const QString previewToken = QString::fromLatin1(QCryptographicHash::hash(canonicalPlan, QCryptographicHash::Sha256).toHex());
		if (preview){
			response.objectId = prepared.objectId;
			response.success = true;
			response.previewToken = previewToken;
			response.previewChanges.Emplace().FromList(featureChanges);
			return response;
		}
		if (previewToken != expectedPreview){
			errorMessage = QStringLiteral("The import plan has changed. Choose the file again to review the updated plan");
			return response;
		}
	}

	if (!InsertPreparedObjectImport(prepared, gqlRequest, errorMessage)){
		return sdl::V1_0::imtbase::CImportObjectPayload();
	}

	response.objectId = prepared.objectId;
	response.success = true;
	if (!WriteImportedFeatures(prepared.objectId, gqlRequest)){
		// The product write already completed. Do not report the whole operation as
		// successful or imply that a retry of the same file will fix the partial import.
		response.success = false;
		errorMessage = QStringLiteral("The product was added, but some catalog features could not be saved. Check the product and feature catalog before retrying");
	}
	return response;
}


bool CProductCollectionControllerComp::PrepareImportedObject(const imtgql::CGqlRequest& gqlRequest, istd::IChangeable& object, QString& errorMessage) const
{
	imtlic::IProductInfo* productInfoPtr = dynamic_cast<imtlic::IProductInfo*>(&object);
	const auto* permissionsProviderPtr = m_commandPermissionsCompPtr.GetPtr();
	auto* permissionCheckerPtr = m_checkPermissionCompPtr.GetPtr();
	// Legacy catalog assemblies without a command policy use their existing authorization.
	// An assembly that configures any import permission capability must have both policy
	// dependencies; a partial configuration must not fall back to the legacy path.
	const bool hasImportPolicy = permissionsProviderPtr != nullptr || permissionCheckerPtr != nullptr ||
				m_importFeaturePermissionsAttrPtr.GetCount() > 0;
	if (!hasImportPolicy && productInfoPtr == nullptr){
		return true;
	}
	if (hasImportPolicy){
		const QByteArray categoryId = productInfoPtr != nullptr ? productInfoPtr->GetCategoryId() : QByteArray();
		QByteArray permission;
		if (categoryId == QByteArrayLiteral("Software")){
			permission = QByteArrayLiteral("/ProductManagement/Edit/Add");
		}
		else if (categoryId == QByteArrayLiteral("Hardware")){
			permission = QByteArrayLiteral("/HardwareManagement/Edit/Add");
		}
		else{
			errorMessage = QStringLiteral("The file contains an unsupported product category");
			return false;
		}

		// The collection declares its import rights; the decoded object, not the
		// request headers or the caller's choice of page, determines which right is required.
		if (permissionsProviderPtr == nullptr || permissionCheckerPtr == nullptr ||
				!permissionsProviderPtr->GetCommandPermissions(gqlRequest.GetCommandId()).contains(permission) ||
				!imtservergql::CheckPermissions(gqlRequest, permissionCheckerPtr, {permission})){
			errorMessage = QStringLiteral("The product category is not permitted for this import");
			return false;
		}
	}

	const QString readErrorMessage = QStringLiteral("The product catalog could not be read, the product is not imported");

	// One product id names one product of the tenant: the import creates products, it does not replace them.
	const std::unique_ptr<imtauth::CTenantFilterParam> requestFilterPtr(CreateTenantFilterParam(gqlRequest));
	imtauth::CTenantFilterParam ownedFilter;
	iprm::CParamsSet scopedParams;

	if (requestFilterPtr){
		const auto* contextPtr = gqlRequest.GetRequestContext();
		if (contextPtr == nullptr){
			errorMessage = readErrorMessage;
			return false;
		}

		imtbase::TenantType tenantType = imtbase::TT_ORGANIZATION;
		const QByteArray tenantId = imtgql::GetDataTenantId(*contextPtr, tenantType);
		ownedFilter.SetTenantId(tenantId);
		ownedFilter.SetTenantType(tenantType);
		scopedParams.SetEditableParameter("TenantFilter", &ownedFilter);
	}

	const QByteArray productId = productInfoPtr->GetProductId();
	{
		imtbase::CComplexCollectionFilter productFilter;
		imtbase::IComplexCollectionFilter::FilterExpression expression;
		expression.fieldFilters.append(imtbase::IComplexCollectionFilter::FieldFilter(
			QByteArrayLiteral("ProductId"), QString::fromUtf8(productId)));
		productFilter.SetFilterExpression(expression);

		iprm::CParamsSet productParams;
		productParams.SetSlaveSet(&scopedParams);
		productParams.SetEditableParameter("ComplexFilter", &productFilter);

		std::unique_ptr<imtbase::IObjectCollectionIterator> iteratorPtr(
			m_objectCollectionCompPtr->CreateObjectCollectionIterator(QByteArray(), 0, -1, &productParams));
		if (!iteratorPtr || iteratorPtr->GetElementsCount() < 0){
			errorMessage = readErrorMessage;
			return false;
		}

		while (iteratorPtr->Next()){
			imtbase::IObjectCollection::DataPtr dataPtr;
			if (iteratorPtr->GetObjectData(dataPtr)){
				const imtlic::IProductInfo* tenantProductInfoPtr = dynamic_cast<const imtlic::IProductInfo*>(dataPtr.GetPtr());
				if (tenantProductInfoPtr != nullptr && tenantProductInfoPtr->GetProductId() == productId){
					errorMessage = QStringLiteral("The product '%1' already exists").arg(QString::fromUtf8(productId));
					return false;
				}
			}
		}
	}

	imtbase::IObjectCollection* featureCollectionPtr = productInfoPtr->GetFeatures();
	const QByteArrayList featureUuids = featureCollectionPtr != nullptr ? featureCollectionPtr->GetElementIds() : QByteArrayList();
	if (featureUuids.isEmpty()){
		return true;
	}

	if (m_importFeaturePermissionsAttrPtr.GetCount() > 0){
		const auto* contextPtr = gqlRequest.GetRequestContext();
		const auto* userInfoPtr = contextPtr != nullptr ? contextPtr->GetUserInfo() : nullptr;
		if (userInfoPtr == nullptr){
			errorMessage = QStringLiteral("The import has no authenticated user context");
			return false;
		}
		if (!userInfoPtr->IsAdmin()){
			const auto held = imtservergql::GetUserPermissions(*contextPtr);
			for (int i = 0; i < m_importFeaturePermissionsAttrPtr.GetCount(); ++i){
				const QByteArray& permission = m_importFeaturePermissionsAttrPtr[i];
				if (!imtauth::HasPermission(held, permission) || (contextPtr->HasPermissionBoundary() &&
						!imtauth::IsPermissionPathDeclared(contextPtr->GetPermissionBoundary(), permission))){
					errorMessage = QStringLiteral("Importing products with features requires permission to add and update catalog features");
					return false;
				}
			}
		}
	}

	QMap<QByteArray, QByteArray> featureKeys;
	if (!MapFeatureKeys(featureUuids, gqlRequest, featureKeys)){
		errorMessage = readErrorMessage;

		return false;
	}

	// A root feature already in the catalog of the tenant under another key would give two features one path.
	QMap<QByteArray, QByteArray> catalogRootKeys;
	{
		std::unique_ptr<imtbase::IObjectCollectionIterator> iteratorPtr(
			m_featureCollectionCompPtr->CreateObjectCollectionIterator(QByteArray(), 0, -1, &scopedParams));
		if (!iteratorPtr || iteratorPtr->GetElementsCount() < 0){
			errorMessage = readErrorMessage;
			return false;
		}

		while (iteratorPtr->Next()){
			imtbase::IObjectCollection::DataPtr dataPtr;
			if (iteratorPtr->GetObjectData(dataPtr)){
				const imtlic::IFeatureInfo* featureInfoPtr = dynamic_cast<const imtlic::IFeatureInfo*>(dataPtr.GetPtr());
				if (featureInfoPtr != nullptr){
					catalogRootKeys.insert(featureInfoPtr->GetFeatureId(), iteratorPtr->GetObjectId());
				}
			}
		}
	}

	QStringList conflicts;
	for (const QByteArray& featureUuid : featureUuids){
		imtbase::IObjectCollection::DataPtr dataPtr;
		if (!featureCollectionPtr->GetObjectData(featureUuid, dataPtr)){
			continue;
		}

		const imtlic::IFeatureInfo* featureInfoPtr = dynamic_cast<const imtlic::IFeatureInfo*>(dataPtr.GetPtr());
		const QByteArray catalogKey = featureInfoPtr != nullptr ? catalogRootKeys.value(featureInfoPtr->GetFeatureId()) : QByteArray();
		if (!catalogKey.isEmpty() && catalogKey != featureKeys.value(featureUuid)){
			conflicts << QString::fromUtf8(featureInfoPtr->GetFeatureId());
		}
	}

	if (!conflicts.isEmpty()){
		errorMessage = QStringLiteral("The feature catalog already has these root features under another uuid: %1").arg(conflicts.join(QStringLiteral(", ")));

		return false;
	}

	// The product refers to its features by their keys in the catalog of the tenant; each feature keeps its public uuid
	imtlic::IProductInfo::OptionalFeatureInfos optionalFeatures = productInfoPtr->GetOptionalFeatures();
	for (imtlic::IProductInfo::OptionalFeatureInfo& optionalFeature : optionalFeatures){
		optionalFeature.featureId = featureKeys.value(optionalFeature.featureId, optionalFeature.featureId);
	}

	for (const QByteArray& featureUuid : featureUuids){
		const QByteArray featureKey = featureKeys.value(featureUuid);
		if (featureKey == featureUuid){
			continue;
		}

		imtbase::IObjectCollection::DataPtr dataPtr;
		const imtlic::IFeatureInfo* featureInfoPtr = featureCollectionPtr->GetObjectData(featureUuid, dataPtr) ? dynamic_cast<const imtlic::IFeatureInfo*>(dataPtr.GetPtr()) : nullptr;
		if (featureInfoPtr == nullptr || !productInfoPtr->RemoveFeature(featureUuid) || !productInfoPtr->AddFeature(featureKey, *featureInfoPtr)){
			errorMessage = QStringLiteral("The feature '%1' of the product could not be keyed for the organization").arg(QString::fromUtf8(featureUuid));

			return false;
		}
	}

	productInfoPtr->SetOptionalFeatures(optionalFeatures);

	return true;
}


bool CProductCollectionControllerComp::BuildImportPreview(
			const imtgql::CGqlRequest& gqlRequest,
			const QByteArray& objectId,
			istd::IChangeable& object,
			QList<sdl::V1_0::imtbase::CImportPreviewChange>& featureChanges,
			QString& errorMessage) const
{
	const std::unique_ptr<imtauth::CTenantFilterParam> tenantFilter(CreateTenantFilterParam(gqlRequest));
	if (!tenantFilter){
		errorMessage = QStringLiteral("An import preview requires a scoped catalog");
		return false;
	}

	QByteArrayList existingProducts;
	if (!objectId.isEmpty() && !SelectElementIds(*m_objectCollectionCompPtr, {objectId}, &gqlRequest, existingProducts, true)){
		errorMessage = QStringLiteral("The product catalog could not be read");
		return false;
	}
	if (!existingProducts.isEmpty()){
		errorMessage = QStringLiteral("This product already exists in the catalog");
		return false;
	}

	auto* productInfoPtr = dynamic_cast<imtlic::IProductInfo*>(&object);
	const auto* featureCollectionPtr = productInfoPtr != nullptr ? productInfoPtr->GetFeatures() : nullptr;
	if (featureCollectionPtr == nullptr){
		return true;
	}

	const QByteArrayList featureIds = featureCollectionPtr->GetElementIds();
	if (featureIds.isEmpty()){
		return true;
	}

	QByteArrayList existingFeatures;
	if (!SelectElementIds(*m_featureCollectionCompPtr, featureIds, &gqlRequest, existingFeatures, true)){
		errorMessage = QStringLiteral("The feature catalog could not be read");
		return false;
	}

	for (const QByteArray& featureId : featureIds){
		imtbase::IObjectCollection::DataPtr featureDataPtr;
		const auto* featureInfoPtr = featureCollectionPtr->GetObjectData(featureId, featureDataPtr)
			? dynamic_cast<const imtlic::IFeatureInfo*>(featureDataPtr.GetPtr()) : nullptr;
		if (featureInfoPtr == nullptr){
			errorMessage = QStringLiteral("The file contains a feature that could not be read");
			return false;
		}

		const QString featurePath = QString::fromUtf8(featureInfoPtr->GetFeatureId());
		const QString featureName = featureInfoPtr->GetFeatureName();
		sdl::V1_0::imtbase::CImportPreviewChange featureChange;
		featureChange.name = featureName.isEmpty() || featureName == featurePath
			? featurePath : QStringLiteral("%1 (%2)").arg(featureName, featurePath);
		featureChange.replacesExisting = existingFeatures.contains(featureId);
		featureChanges << featureChange;
	}

	// Sort by labels from the uploaded file, not database keys derived during tenant mapping.
	std::sort(featureChanges.begin(), featureChanges.end(), [](const auto& a, const auto& b){
		const auto aName = a.name.value_or(QString());
		const auto bName = b.name.value_or(QString());
		return aName == bName
			? a.replacesExisting.value_or(false) < b.replacesExisting.value_or(false)
			: aName < bName;
	});

	return true;
}


bool CProductCollectionControllerComp::WriteImportedFeatures(const QByteArray& objectId, const ::imtgql::CGqlRequest& gqlRequest) const
{
	imtbase::IObjectCollection::DataPtr dataPtr;
	imtlic::IProductInfo* productInfoPtr = nullptr;
	if (m_objectCollectionCompPtr->GetObjectData(objectId, dataPtr)){
		productInfoPtr = dynamic_cast<imtlic::IProductInfo*>(dataPtr.GetPtr());
	}

	if (productInfoPtr == nullptr){
		SendErrorMessage(0, QStringLiteral("Unable to read back the imported product '%1'").arg(objectId), "CProductCollectionControllerComp");
		return false;
	}

	imtbase::IObjectCollection* featureCollectionPtr = productInfoPtr->GetFeatures();
	if (featureCollectionPtr == nullptr){
		return true;
	}

	const imtbase::ICollectionInfo::Ids productFeatureIds = featureCollectionPtr->GetElementIds();
	if (productFeatureIds.isEmpty()){
		return true;
	}

	QByteArrayList catalogFeatureIds;
	if (!SelectElementIds(*m_featureCollectionCompPtr, productFeatureIds, &gqlRequest, catalogFeatureIds, true)){
		SendErrorMessage(0, QStringLiteral("Unable to read the feature catalog, the features of the product '%1' are not written").arg(QString::fromUtf8(objectId)), "CProductCollectionControllerComp");

		return false;
	}

	bool allSaved = true;
	for (const imtbase::ICollectionInfo::Id& productFeatureId : productFeatureIds){
		imtbase::IObjectCollection::DataPtr productFeatureDataPtr;
		if (!featureCollectionPtr->GetObjectData(productFeatureId, productFeatureDataPtr)){
			allSaved = false;
			continue;
		}

		const imtlic::IFeatureInfo* featureInfoPtr = dynamic_cast<const imtlic::IFeatureInfo*>(productFeatureDataPtr.GetPtr());
		if (featureInfoPtr == nullptr){
			allSaved = false;
			continue;
		}

		if (!catalogFeatureIds.contains(productFeatureId)){
			// The new feature belongs to the tenant importing the product
			istd::TDelPtr<imtbase::IOperationContext> operationContextPtr(imtservergql::CreateRequestOperationContext(gqlRequest));
			if (m_featureCollectionCompPtr->InsertNewObject(QByteArrayLiteral("Feature"), "", "", featureInfoPtr, productFeatureId, nullptr, nullptr, operationContextPtr.GetPtr()).isEmpty()){
				allSaved = false;
				SendWarningMessage(0, QStringLiteral("Unable to insert new feature with ID '%1' from product serialization").arg(productFeatureId), "CProductCollectionControllerComp");
			}
		}
		else if (!m_featureCollectionCompPtr->SetObjectData(productFeatureId, *featureInfoPtr)){
			allSaved = false;
			SendWarningMessage(0, QStringLiteral("Unable to update feature with ID '%1' from product serialization").arg(productFeatureId), "CProductCollectionControllerComp");
		}
	}

	return allSaved;
}


bool CProductCollectionControllerComp::MapFeatureKeys(
			const QByteArrayList& featureUuids,
			const ::imtgql::CGqlRequest& gqlRequest,
			QMap<QByteArray, QByteArray>& featureKeys) const
{
	QByteArray tenantId;
	const imtgql::IGqlContext* requestContextPtr = gqlRequest.GetRequestContext();
	if (requestContextPtr != nullptr){
		imtbase::TenantType tenantType = imtbase::TT_ORGANIZATION;
		tenantId = imtgql::GetDataTenantId(*requestContextPtr, tenantType);
	}

	QMap<QByteArray, QByteArray> derivedKeys;
	QByteArrayList candidateKeys = featureUuids;
	for (const QByteArray& featureUuid : featureUuids){
		const QByteArray derivedKey = tenantId.isEmpty()
					? featureUuid
					: QUuid::createUuidV5(QUuid(), tenantId + '/' + featureUuid).toByteArray(QUuid::WithoutBraces);
		derivedKeys.insert(featureUuid, derivedKey);
		candidateKeys << derivedKey;
	}

	QByteArrayList tenantKeys;
	QByteArrayList usedUuids;
	if (		!SelectElementIds(*m_featureCollectionCompPtr, candidateKeys, &gqlRequest, tenantKeys, true) ||
				!SelectElementIds(*m_featureCollectionCompPtr, featureUuids, nullptr, usedUuids)){
		return false;
	}

	featureKeys.clear();
	for (const QByteArray& featureUuid : featureUuids){
		const QByteArray derivedKey = derivedKeys.value(featureUuid);
		if (tenantKeys.contains(featureUuid)){
			featureKeys.insert(featureUuid, featureUuid);
		}
		else if (tenantKeys.contains(derivedKey)){
			featureKeys.insert(featureUuid, derivedKey);
		}
		else{
			featureKeys.insert(featureUuid, usedUuids.contains(featureUuid) ? derivedKey : featureUuid);
		}
	}

	return true;
}


bool CProductCollectionControllerComp::SelectElementIds(
			const imtbase::IObjectCollection& collection,
			const QByteArrayList& objectIds,
			const ::imtgql::CGqlRequest* tenantRequestPtr,
			QByteArrayList& selectedIds,
			bool ownedOnly) const
{
	iprm::CParamsSet filterParams;

	if (tenantRequestPtr != nullptr){
		std::unique_ptr<imtauth::CTenantFilterParam> tenantFilterPtr(CreateTenantFilterParam(*tenantRequestPtr));
		if (tenantFilterPtr && ownedOnly){
			// A personal-space superuser search can include other users' documents, and
			// received documents may also be listed. Catalog writes and previews use only
			// the space receiving the import, not the broader list/search view.
			const auto* contextPtr = tenantRequestPtr->GetRequestContext();
			if (contextPtr == nullptr){
				return false;
			}
			imtbase::TenantType tenantType = imtbase::TT_ORGANIZATION;
			const QByteArray tenantId = imtgql::GetDataTenantId(*contextPtr, tenantType);
			tenantFilterPtr = std::make_unique<imtauth::CTenantFilterParam>();
			tenantFilterPtr->SetTenantId(tenantId);
			tenantFilterPtr->SetTenantType(tenantType);
		}
		if (tenantFilterPtr){
			filterParams.SetEditableParameter("TenantFilter", tenantFilterPtr.release(), true);
		}
	}

	if (!objectIds.isEmpty()){
		imtcol::CDocumentIdFilter* documentIdFilterPtr = new imtcol::CDocumentIdFilter();
		documentIdFilterPtr->SetConditionType(imtcol::IDocumentIdFilter::CT_IN);
		documentIdFilterPtr->SetDocumentIds(objectIds);
		filterParams.SetEditableParameter("DocumentIdFilter", documentIdFilterPtr, true);
	}

	ilog::CMessageContainer readErrors;
	selectedIds = collection.GetElementIds(0, -1, &filterParams, &readErrors);

	return readErrors.GetWorstCategory() < istd::IInformationProvider::IC_ERROR;
}


void CProductCollectionControllerComp::OnAfterSetObjectName(
			const QByteArray& objectId,
			const QString& /*oldName*/,
			const QString& newName,
			const imtgql::CGqlRequest& /*gqlRequest*/) const
{
	imtbase::IObjectCollection::DataPtr dataPtr;
	if (m_objectCollectionCompPtr->GetObjectData(objectId, dataPtr)){
		imtlic::CIdentifiableProductInfo* productInfoPtr = dynamic_cast<imtlic::CIdentifiableProductInfo*>(dataPtr.GetPtr());
		if (productInfoPtr != nullptr){
			productInfoPtr->SetName(newName);
			QByteArray newId = newName.toUtf8();
			newId.replace(" ", "");
			productInfoPtr->SetProductId(newId);

			istd::TDelPtr<imtbase::IOperationContext> operationContextPtr =  nullptr;
			if (m_operationContextControllerCompPtr.IsValid()){
				operationContextPtr = m_operationContextControllerCompPtr->CreateOperationContext("Update", objectId, productInfoPtr);
			}

			m_objectCollectionCompPtr->SetObjectData(objectId, *productInfoPtr, istd::IChangeable::CM_WITHOUT_REFS, operationContextPtr.GetPtr());
		}
	}
}


// reimplemented (sdl::V1_0::imtlic::CProductCollectionControllerCompBase)

bool CProductCollectionControllerComp::CreateRepresentationFromObject(
			const imtbase::IObjectCollectionIterator& objectCollectionIterator,
			const sdl::V1_0::imtlic::CProductsListGqlRequest& productsListRequest,
			sdl::V1_0::imtlic::CProductItem& representationObject,
			QString& errorMessage) const
{
	if (!m_objectCollectionCompPtr.IsValid()){
		errorMessage = QStringLiteral("Unable to create representation from object. Error: Attribute 'm_objectCollectionCompPtr' was not set");
		SendErrorMessage(0, errorMessage, "CProductCollectionControllerComp");

		return false;
	}

	QByteArray objectId = objectCollectionIterator.GetObjectId();

	imtlic::CIdentifiableProductInfo* productInfoPtr = nullptr;
	imtbase::IObjectCollection::DataPtr dataPtr;
	if (objectCollectionIterator.GetObjectData(dataPtr)){
		productInfoPtr = dynamic_cast<imtlic::CIdentifiableProductInfo*>(dataPtr.GetPtr());
	}

	if (productInfoPtr == nullptr){
		errorMessage = QStringLiteral("Unable to create representation from object '%1'").arg(objectId);
		SendErrorMessage(0, errorMessage, "CProductCollectionControllerComp");

		return false;
	}

	idoc::MetaInfoPtr metaInfo = objectCollectionIterator.GetDataMetaInfo();

	sdl::V1_0::imtlic::ProductsListRequestInfo requestInfo = productsListRequest.GetRequestInfo();

	if (requestInfo.items.isIdRequested){
		representationObject.id = QByteArray(objectId);
	}

	if (requestInfo.items.isTypeIdRequested){
		QByteArray typeId = objectCollectionIterator.GetObjectTypeId();
		if (typeId.isEmpty()){
			typeId = m_objectCollectionCompPtr->GetObjectTypeId(objectId);
		}

		representationObject.typeId = typeId;
	}

	if (requestInfo.items.isProductIdRequested){
		representationObject.productId = QByteArray(productInfoPtr->GetProductId());
	}

	if (requestInfo.items.isNameRequested){
		representationObject.name = QString(productInfoPtr->GetName());
	}

	if (requestInfo.items.isProductNameRequested){
		representationObject.productName = QString(productInfoPtr->GetName());
	}

	if (requestInfo.items.isDescriptionRequested){
		// Same lookup order as the collection's EIT_DESCRIPTION, but from the already fetched record
		QString description;
		idoc::MetaInfoPtr collectionMetaInfoPtr = objectCollectionIterator.GetCollectionMetaInfo();
		if (collectionMetaInfoPtr.IsValid()){
			description = collectionMetaInfoPtr->GetMetaInfo(idoc::IDocumentMetaInfo::MIT_DESCRIPTION).toString();
		}

		if (description.isEmpty() && metaInfo.IsValid()){
			description = metaInfo->GetMetaInfo(idoc::IDocumentMetaInfo::MIT_DESCRIPTION).toString();
		}

		representationObject.description = description;
	}

	if (requestInfo.items.isCategoryIdRequested){
		representationObject.categoryId = QByteArray(productInfoPtr->GetCategoryId());
	}

	if (requestInfo.items.isFeaturesRequested){
		representationObject.features = QByteArray(productInfoPtr->GetFeatures()->GetElementIds().toList().join(';'));
	}

	if (requestInfo.items.isOptionalFeaturesRequested){
		representationObject.optionalFeatures = CreateOptionalFeaturesRepresentation(*productInfoPtr);
	}

	if (requestInfo.items.isLicensesRequested){
		imtsdl::TElementList<sdl::V1_0::imtlic::CLicenseData> licenseDataList;

		if (m_licenseCollectionCompPtr.IsValid()){
			imtbase::IComplexCollectionFilter::FieldFilter fieldFilter;
			fieldFilter.fieldId = "ProductId";
			fieldFilter.filterValue = objectId;

			imtbase::IComplexCollectionFilter::FilterExpression groupFilter;
			groupFilter.fieldFilters << fieldFilter;

			imtbase::CComplexCollectionFilter complexFilter;
			complexFilter.SetFilterExpression(groupFilter);

			iprm::CParamsSet filterParam;
			filterParam.SetEditableParameter("ComplexFilter", &complexFilter);

			imtbase::ICollectionInfo::Ids licenseCollectionIds = m_licenseCollectionCompPtr->GetElementIds(0, -1, &filterParam);

			for (const imtbase::ICollectionInfo::Id& licenseCollectionId : licenseCollectionIds){
				imtbase::IObjectCollection::DataPtr licenseDataPtr;
				if (m_licenseCollectionCompPtr->GetObjectData(licenseCollectionId, licenseDataPtr)){
					const imtlic::CLicenseDefinition* licenseInfoPtr = dynamic_cast<const imtlic::CLicenseDefinition*>(licenseDataPtr.GetPtr());
					if (licenseInfoPtr != nullptr){
						sdl::V1_0::imtlic::CLicenseData licenseData;

						licenseData.id = QByteArray(licenseCollectionId);
						licenseData.licenseId = QByteArray(licenseInfoPtr->GetLicenseId());
						licenseData.licenseName = QString(licenseInfoPtr->GetLicenseName());
						licenseData.name = licenseData.licenseName;

						licenseDataList << licenseData;
					}
				}
			}
		}

		representationObject.licenses = std::move(licenseDataList);
	}

	if (requestInfo.items.isAddedRequested){
		representationObject.added = imtcol::CCollectionRepresentationConverter::ToIsoUtcText(imtcol::CCollectionRepresentationConverter::GetElementTime(objectCollectionIterator, "Added"));
	}

	if (requestInfo.items.isTimeStampRequested){
		representationObject.timeStamp = imtcol::CCollectionRepresentationConverter::ToIsoUtcText(imtcol::CCollectionRepresentationConverter::GetElementTime(objectCollectionIterator, "TimeStamp"));
	}

	if (requestInfo.items.isTagsRequested && imttaggql::CanViewTags(productsListRequest.GetRequestContext())){
		imtservergql::CTagInfoRepresentation::FillTags(objectCollectionIterator, representationObject.tags);
	}

	return true;
}


istd::IChangeableUniquePtr CProductCollectionControllerComp::CreateObjectFromRepresentation(
			const sdl::V1_0::imtlic::CProductData& productDataRepresentation,
			QByteArray& newObjectId,
			QString& errorMessage) const
{
	if (!m_productInfoFactCompPtr.IsValid()){
		errorMessage = QStringLiteral("Unable to create object from representation. Error: Attribute 'm_productInfoFactCompPtr' was not set");
		SendErrorMessage(0, errorMessage, "CProductCollectionControllerComp");

		return nullptr;
	}

	imtlic::IProductInfoUniquePtr productInstancePtr = m_productInfoFactCompPtr.CreateInstance();
	if (!productInstancePtr.IsValid()){
		errorMessage = QStringLiteral("Unable to create product instance. Error: Invalid object");
		SendErrorMessage(0, errorMessage, "CProductCollectionControllerComp");

		return nullptr;
	}

	if (!FillObjectFromRepresentation(productDataRepresentation, *productInstancePtr, newObjectId, errorMessage)){
		errorMessage = QStringLiteral("Unable to create product instance from representation. Error: '%1'").arg(errorMessage);
		SendErrorMessage(0, errorMessage, "CProductCollectionControllerComp");

		return nullptr;
	}

	return productInstancePtr;
}


bool CProductCollectionControllerComp::CreateRepresentationFromObject(
			const istd::IChangeable& data,
			const sdl::V1_0::imtlic::CProductItemGqlRequest& productItemRequest,
			sdl::V1_0::imtlic::CProductData& representationPayload,
			QString& errorMessage) const
{
	imtlic::CIdentifiableProductInfo* productInfoPtr = const_cast<imtlic::CIdentifiableProductInfo*>(dynamic_cast<const imtlic::CIdentifiableProductInfo*>(&data));
	if (productInfoPtr == nullptr){
		errorMessage = QStringLiteral("Unable to create representation from object. Error: Object is invalid");
		SendErrorMessage(0, errorMessage, "CProductCollectionControllerComp");

		return false;
	}

	sdl::V1_0::imtlic::ProductItemRequestArguments arguments = productItemRequest.GetRequestedArguments();

	QByteArray id;
	if (arguments.input->id){
		id = *arguments.input->id;
	}
	representationPayload.id = QByteArray(id);

	FillRepresentationFromProduct(*productInfoPtr, representationPayload);

	return true;
}


bool CProductCollectionControllerComp::UpdateObjectFromRepresentationRequest(
			const imtgql::CGqlRequest& /*rawGqlRequest*/,
			const sdl::V1_0::imtlic::CProductUpdateGqlRequest& productUpdateRequest,
			istd::IChangeable& object,
			QString& errorMessage) const
{
	imtlic::CIdentifiableProductInfo* productInfoPtr = dynamic_cast<imtlic::CIdentifiableProductInfo*>(&object);
	if (productInfoPtr == nullptr){
		errorMessage = QStringLiteral("Unable to update object from representation. Error: Object is invalid");
		SendErrorMessage(0, errorMessage, "CProductCollectionControllerComp");

		return false;
	}

	sdl::V1_0::imtlic::ProductUpdateRequestArguments arguments = productUpdateRequest.GetRequestedArguments();
	QByteArray objectId;
	if (arguments.input->id){
		objectId = *productUpdateRequest.GetRequestedArguments().input->id;
	}

	sdl::V1_0::imtlic::CProductData productData;
	if (arguments.input->item){
		productData = *productUpdateRequest.GetRequestedArguments().input->item;
	}

	productInfoPtr->ResetData();

	productInfoPtr->SetObjectUuid(objectId);

	if (!FillObjectFromRepresentation(productData, *productInfoPtr, objectId, errorMessage)){
		errorMessage = QStringLiteral("Unable to update product from representation. Error: '%1'").arg(errorMessage);
		SendErrorMessage(0, errorMessage, "CProductCollectionControllerComp");

		return false;
	}

	return true;
}


QString CProductCollectionControllerComp::GetExtensionFromMimeType(const imtbase::CMimeType& mimeType) const
{
	if (mimeType.GetSubType() == "xml"){
		return mimeType.GetSubType();
	}

	if (mimeType.GetSubType() == "x-c"){
		return QStringLiteral("h");
	}

	return QString();
}


QString CProductCollectionControllerComp::GetExportFileName(const QByteArray& objectId) const
{
	imtbase::IObjectCollection::DataPtr dataPtr;
	if (m_objectCollectionCompPtr->GetObjectData(objectId, dataPtr)){
		imtlic::IProductInfo* productInfoPtr = dynamic_cast<imtlic::IProductInfo*>(dataPtr.GetPtr());
		if (productInfoPtr != nullptr){
			return productInfoPtr->GetProductId() + "Features";
		}
	}

	return QString();
}


// private methods

bool CProductCollectionControllerComp::FillObjectFromRepresentation(
			const sdl::V1_0::imtlic::CProductData& productDataRepresentation,
			istd::IChangeable& object,
			QByteArray& objectId,
			QString& errorMessage) const
{
	imtlic::CIdentifiableProductInfo* productInfoPtr = dynamic_cast<imtlic::CIdentifiableProductInfo*>(&object);
	if (productInfoPtr == nullptr){
		errorMessage = QStringLiteral("Unable to cast product instance to identifable object. Error: Invalid object");
		SendErrorMessage(0, errorMessage, "CProductCollectionControllerComp");

		return false;
	}

	if (productDataRepresentation.id){
		objectId = *productDataRepresentation.id;
	}
	if (objectId.isEmpty()){
		objectId = QUuid::createUuid().toString(QUuid::WithoutBraces).toUtf8();
	}
	productInfoPtr->SetObjectUuid(objectId);

	QByteArrayList unresolvedRequirements;
	FillProductFromRepresentation(productDataRepresentation, *m_featureCollectionCompPtr, *productInfoPtr, &unresolvedRequirements);

	for (const QByteArray& unresolvedRequirement : unresolvedRequirements){
		SendWarningMessage(
				0,
				QStringLiteral("Product '%1' requires '%2', which no feature of the catalog carries")
						.arg(productInfoPtr->GetName(), QString::fromUtf8(unresolvedRequirement)),
				"CProductCollectionControllerComp");
	}

	return CheckProductIdentity(*productInfoPtr, objectId, *m_objectCollectionCompPtr, errorMessage);
}


} // namespace imtlicgql


