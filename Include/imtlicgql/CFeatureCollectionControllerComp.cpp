// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtlicgql/CFeatureCollectionControllerComp.h>
#include <GeneratedFiles/imtlicsdl/SDL/1.0/CPP/Features.h>


// STL includes
#include <algorithm>

// ACF includes
#include <iprm/CIdParam.h>
#include <iprm/CParamsSet.h>

// ImtCore includes
#include <imtauth/CollectionSelection.h>
#include <imtbase/CComplexCollectionFilter.h>
#include <imtbase/IObjectCollectionIterator.h>
#include <imtcol/imtcol.h>
#include <imtlic/CFeatureInfo.h>
#include <imtlic/IProductInfo.h>
#include <imtlic/CLicenseDefinition.h>
#include <imtservergql/CTagInfoRepresentation.h>
#include <imttaggql/imttaggql.h>


namespace imtlicgql
{


namespace
{


constexpr qsizetype MAX_LISTED_NAMES = 5;


// "/Root/Sub": the form in which a requirement names a feature (\see imtlic::CalculateFeaturePath)
void CollectFeaturePaths(const imtlic::IFeatureInfo& featureInfo, const QByteArray& parentPath, QSet<QByteArray>& featurePaths)
{
	const QByteArray featurePath = parentPath + '/' + featureInfo.GetFeatureId();
	featurePaths.insert(featurePath);

	for (const imtlic::IFeatureInfo::FeatureInfoPtr& subFeaturePtr : featureInfo.GetSubFeatures()){
		if (subFeaturePtr.IsValid()){
			CollectFeaturePaths(*subFeaturePtr, featurePath, featurePaths);
		}
	}
}


bool HasRequirement(const imtlic::IFeatureInfo& featureInfo, const QSet<QByteArray>& featurePaths)
{
	for (const QByteArray& requirement : featureInfo.GetRequirements()){
		if (featurePaths.contains(requirement)){
			return true;
		}
	}

	for (const imtlic::IFeatureInfo::FeatureInfoPtr& subFeaturePtr : featureInfo.GetSubFeatures()){
		if (subFeaturePtr.IsValid() && HasRequirement(*subFeaturePtr, featurePaths)){
			return true;
		}
	}

	return false;
}


QString JoinNames(const QStringList& names)
{
	const QString listedNames = names.mid(0, MAX_LISTED_NAMES).join(QStringLiteral(", "));
	if (names.size() <= MAX_LISTED_NAMES){
		return listedNames;
	}

	return QStringLiteral("%1 and %2 more").arg(listedNames).arg(names.size() - MAX_LISTED_NAMES);
}


} // namespace


// protected methods

bool CFeatureCollectionControllerComp::CreateFeatureFromRepresentationModel(
			const sdl::V1_0::imtlic::CFeatureData& featureRepresentationData,
			const QByteArray& rootFeatureId,
			imtlic::CFeatureInfo& featureInfo,
			QString& errorMessage,
			bool isRootFeature) const
{

	if (!featureRepresentationData.featureId || featureRepresentationData.featureId->isEmpty()){
		errorMessage = QStringLiteral("Unable to create feature with an empty 'Feature-ID'");

		return false;
	}
	
	QByteArray featureId = *featureRepresentationData.featureId;
	
	if (isRootFeature){
		// Only the root feature's ID is stored as a separate collection object, so uniqueness
		// only needs to (and can only meaningfully) be checked at the root level; sub-features
		// are allowed to reuse a Feature-ID as long as their parent path differs (checked below).
		imtbase::IComplexCollectionFilter::FieldFilter fieldFilter;
		fieldFilter.fieldId = "FeatureId";
		fieldFilter.filterValue = featureId;
		
		imtbase::IComplexCollectionFilter::FilterExpression groupFilter;
		groupFilter.fieldFilters << fieldFilter;
		
		imtbase::CComplexCollectionFilter complexFilter;
		complexFilter.SetFilterExpression(groupFilter);
		
		iprm::CParamsSet filterParam;
		filterParam.SetEditableParameter("ComplexFilter", &complexFilter);

		imtbase::ICollectionInfo::Ids collectionIds = m_objectCollectionCompPtr->GetElementIds(0, -1, &filterParam);
		if (!collectionIds.isEmpty()){
			QByteArray id = collectionIds[0];
			if (rootFeatureId != id){
				errorMessage = QT_TR_NOOP(QStringLiteral("Feature-ID: '%1' already exists")).arg(featureId);
				return false;
			}
		}
	}

	if (!featureRepresentationData.featureName || featureRepresentationData.featureName->isEmpty()){
		errorMessage = QStringLiteral("Feature Name cannot be empty");
		return false;
	}
	
	featureInfo.SetFeatureId(featureId);

	QString featureName = *featureRepresentationData.featureName;
	featureInfo.SetFeatureName(featureName);

	QString description;
	if (featureRepresentationData.description){
		description = *featureRepresentationData.description;
	}
	featureInfo.SetFeatureDescription(description);

	QByteArray requirements;
	if (featureRepresentationData.requirements){
		requirements = *featureRepresentationData.requirements;
	}
	featureInfo.SetRequirements(requirements.split(';'));

	bool isOptional = bool(featureRepresentationData.optional && *featureRepresentationData.optional);
	featureInfo.SetOptional(isOptional);

	bool isPermission = bool(featureRepresentationData.isPermission && *featureRepresentationData.isPermission);
	featureInfo.SetIsPermission(isPermission);

	imtsdl::TElementList<sdl::V1_0::imtlic::CFeatureData> subFeatureDataList;
	if (featureRepresentationData.subFeatures){
		subFeatureDataList = *featureRepresentationData.subFeatures;
	}
	for (const istd::TNullableValue<sdl::V1_0::imtlic::CFeatureData>& subFeatureData : subFeatureDataList){
		if (!subFeatureData.HasValue()){
			continue;
		}

		imtlic::CFeatureInfo* subFeatureInfoPtr = new imtlic::CFeatureInfo();

		bool ok = CreateFeatureFromRepresentationModel(*subFeatureData, rootFeatureId, *subFeatureInfoPtr, errorMessage, false);
		if (!ok){
			return false;
		}

		const QByteArray subFeatureId = subFeatureInfoPtr->GetFeatureId();
		if (featureInfo.GetSubFeature(subFeatureId, 1).IsValid()){
			errorMessage = QT_TR_NOOP(QString("Feature-ID: '%1' already exists among sibling features of '%2'.")).arg(qPrintable(subFeatureId), qPrintable(featureInfo.GetFeatureId()));
			return false;
		}

		featureInfo.InsertSubFeature(subFeatureInfoPtr);
	}

	return true;
}


bool CFeatureCollectionControllerComp::CreateRepresentationModelFromFeatureInfo(
			const imtlic::CFeatureInfo& featureInfo,
			sdl::V1_0::imtlic::CFeatureData& featureRepresentationData,
			QString& errorMessage) const
{
	QByteArray featureId = featureInfo.GetFeatureId();
	featureRepresentationData.featureId = std::move(featureId);

	const QString featureName = featureInfo.GetFeatureName();
	featureRepresentationData.featureName = featureName;
	featureRepresentationData.name = featureName;

	QByteArrayList requirementList = featureInfo.GetRequirements();
	QByteArray requirements = requirementList.join(';');
	featureRepresentationData.requirements = std::move(requirements);

	QString description = featureInfo.GetFeatureDescription();
	featureRepresentationData.description = std::move(description);

	bool isOptional = featureInfo.IsOptional();
	featureRepresentationData.optional = isOptional;

	bool isPermission = featureInfo.IsPermission();
	featureRepresentationData.isPermission = isPermission;

	imtsdl::TElementList<sdl::V1_0::imtlic::CFeatureData> subFeatureDataList;
	const imtlic::IFeatureInfo::FeatureInfoList& subFeatures = featureInfo.GetSubFeatures();
	if (!subFeatures.isEmpty()){
		for (int i = 0; i < subFeatures.count(); i++){
			imtlic::IFeatureInfoSharedPtr featureInfoPtr = subFeatures.at(i);
			if (!featureInfoPtr.IsValid()){
				return false;
			}

			const imtlic::CFeatureInfo* subFeatureInfoPtr = dynamic_cast<const imtlic::CFeatureInfo*>(featureInfoPtr.GetPtr());
			Q_ASSERT(subFeatureInfoPtr != nullptr);

			sdl::V1_0::imtlic::CFeatureData subfeatureData;
			imtbase::CTreeItemModel subFeatureRepresentationModel;
			bool ok = CreateRepresentationModelFromFeatureInfo(*subFeatureInfoPtr, subfeatureData, errorMessage);
			if (!ok){
				return false;
			}

			subFeatureDataList << subfeatureData;
		}
	}

	featureRepresentationData.subFeatures = std::move(subFeatureDataList);

	return true;
}


// reimplemented (sdl::V1_0::imtlic::CFeatureCollectionControllerCompBase)

bool CFeatureCollectionControllerComp::OnBeforeRemoveElements(const QByteArrayList& elementIds, const imtgql::CGqlRequest& gqlRequest, QString& errorMessage) const
{
	QSet<QByteArray> removedPaths;
	for (const QByteArray& elementId : elementIds){
		imtbase::IObjectCollection::DataPtr dataPtr;
		if (m_objectCollectionCompPtr->GetObjectData(elementId, dataPtr)){
			const imtlic::IFeatureInfo* featureInfoPtr = dynamic_cast<const imtlic::IFeatureInfo*>(dataPtr.GetPtr());
			if (featureInfoPtr != nullptr){
				CollectFeaturePaths(*featureInfoPtr, QByteArray(), removedPaths);
			}
		}
	}

	QStringList productNames;
	QStringList featureNames;
	if (!GetProductsWithFeatures(elementIds, gqlRequest, productNames) || !GetFeaturesWithRequirements(removedPaths, elementIds, gqlRequest, featureNames)){
		errorMessage = QStringLiteral("It could not be checked whether the feature is in use. Please try again.");

		return false;
	}

	if (!productNames.isEmpty()){
		errorMessage = QStringLiteral("The feature is used by: %1. Remove it from the products first.").arg(JoinNames(productNames));

		return false;
	}

	if (!featureNames.isEmpty()){
		errorMessage = QStringLiteral("The feature is required by: %1. Remove these requirements first.").arg(JoinNames(featureNames));

		return false;
	}

	return BaseClass::OnBeforeRemoveElements(elementIds, gqlRequest, errorMessage);
}


void CFeatureCollectionControllerComp::OnAfterRemoveElements(const QByteArrayList& elementIds, const imtgql::CGqlRequest& /*gqlRequest*/) const
{
	SynchronizeProducts(elementIds);
	SynchronizeLicenses(elementIds);
}


bool CFeatureCollectionControllerComp::CreateRepresentationFromObject(
			const imtbase::IObjectCollectionIterator& objectCollectionIterator,
			const sdl::V1_0::imtlic::CFeaturesListGqlRequest& featuresListRequest,
			sdl::V1_0::imtlic::CFeatureItem& representationObject,
			QString& errorMessage) const
{
	if (!m_objectCollectionCompPtr.IsValid()){
		errorMessage = QStringLiteral("Unable to create representation from object. Error: Attribute 'm_objectCollectionCompPtr' was not set");
		SendErrorMessage(0, errorMessage, "CFeatureCollectionControllerComp");

		return false;
	}

	QByteArray objectId = objectCollectionIterator.GetObjectId();

	imtlic::CIdentifiableFeatureInfo* featureInfoPtr = nullptr;
	imtbase::IObjectCollection::DataPtr dataPtr;
	if (objectCollectionIterator.GetObjectData(dataPtr)){
		featureInfoPtr = dynamic_cast<imtlic::CIdentifiableFeatureInfo*>(dataPtr.GetPtr());
	}

	if (featureInfoPtr == nullptr){
		errorMessage = QStringLiteral("Unable to create representation from object '%1'").arg(objectId);
		SendErrorMessage(0, errorMessage, "CFeatureCollectionControllerComp");

		return false;
	}

	idoc::MetaInfoPtr metaInfo = objectCollectionIterator.GetDataMetaInfo();

	sdl::V1_0::imtlic::FeaturesListRequestInfo requestInfo = featuresListRequest.GetRequestInfo();

	if (requestInfo.items.isIdRequested){
		representationObject.id = objectId;
	}

	if (requestInfo.items.isTypeIdRequested){
		QByteArray collectionObjectId = m_objectCollectionCompPtr->GetObjectTypeId(objectId);
		representationObject.typeId = collectionObjectId;
	}

	if (requestInfo.items.isFeatureIdRequested){
		QByteArray featureId = featureInfoPtr->GetFeatureId();
		representationObject.featureId = featureId;
	}

	if (requestInfo.items.isNameRequested){
		QString featureName = featureInfoPtr->GetFeatureName();
		representationObject.name = featureName;
	}

	if (requestInfo.items.isFeatureNameRequested){
		QString featureName = featureInfoPtr->GetFeatureName();
		representationObject.featureName = featureName;
	}

	if (requestInfo.items.isDescriptionRequested){
		QString description = featureInfoPtr->GetFeatureDescription();
		representationObject.description = description;
	}

	if (requestInfo.items.isOptionalRequested){
		bool isOptional = featureInfoPtr->IsOptional();
		representationObject.optional = isOptional;
	}

	if (requestInfo.items.isRequirementsRequested){
		QByteArray requirements = featureInfoPtr->GetRequirements().join(';');
		representationObject.requirements = requirements;
	}

	if (requestInfo.items.isSubFeaturesRequested){
		sdl::V1_0::imtlic::CFeatureData featureData;
		bool ok = CreateRepresentationModelFromFeatureInfo(*featureInfoPtr, featureData, errorMessage);
		if (ok){
			representationObject.subFeatures = *featureData.subFeatures;
		}
	}

	if (requestInfo.items.isAddedRequested){
		representationObject.added = imtcol::CCollectionRepresentationConverter::ToIsoUtcText(imtcol::CCollectionRepresentationConverter::GetElementTime(objectCollectionIterator, "Added"));
	}

	if (requestInfo.items.isTimeStampRequested){
		representationObject.timeStamp = imtcol::CCollectionRepresentationConverter::ToIsoUtcText(imtcol::CCollectionRepresentationConverter::GetElementTime(objectCollectionIterator, "TimeStamp"));
	}

	if (requestInfo.items.isTagsRequested && imttaggql::CanViewTags(featuresListRequest.GetRequestContext())){
		imtservergql::CTagInfoRepresentation::FillTags(objectCollectionIterator, representationObject.tags);
	}

	return true;
}


istd::IChangeableUniquePtr CFeatureCollectionControllerComp::CreateObjectFromRepresentation(
			const sdl::V1_0::imtlic::CFeatureData& featureDataRepresentation,
			QByteArray& newObjectId,
			QString& errorMessage) const
{
	if (!m_featureInfoFactCompPtr.IsValid()){
		errorMessage = QStringLiteral("Unable to create object from representation. Error: Attribute 'm_featureInfoFactCompPtr' was not set");
		SendErrorMessage(0, errorMessage, "CFeatureCollectionControllerComp");

		return nullptr;
	}

	imtlic::IFeatureInfoUniquePtr featureInstancePtr = m_featureInfoFactCompPtr.CreateInstance();
	if (!featureInstancePtr.IsValid()){
		errorMessage = QStringLiteral("Unable to create feature instance. Error: Invalid object");
		SendErrorMessage(0, errorMessage, "CFeatureCollectionControllerComp");

		return nullptr;
	}

	imtlic::CIdentifiableFeatureInfo* featureInfoPtr = dynamic_cast<imtlic::CIdentifiableFeatureInfo*>(featureInstancePtr.GetPtr());
	if (featureInfoPtr == nullptr){
		errorMessage = QStringLiteral("Unable to cast feature instance to identifable object. Error: Invalid object");
		SendErrorMessage(0, errorMessage, "CFeatureCollectionControllerComp");

		return nullptr;
	}

	if (featureDataRepresentation.id){
		newObjectId = *featureDataRepresentation.id;
	}
	if (newObjectId.isEmpty()){
		newObjectId = QUuid::createUuid().toString(QUuid::WithoutBraces).toUtf8();
	}
	featureInfoPtr->SetObjectUuid(newObjectId);

	QString name;
	QString description;

	if (featureDataRepresentation.featureName){
		name = *featureDataRepresentation.featureName;
	}
	featureInfoPtr->SetFeatureName(name);

	if (featureDataRepresentation.description){
		description = *featureDataRepresentation.description;
	}
	featureInfoPtr->SetFeatureDescription(description);

	bool ok = CreateFeatureFromRepresentationModel(featureDataRepresentation, newObjectId, *featureInfoPtr, errorMessage);
	if (!ok){
		SendErrorMessage(0, errorMessage, "CFeatureCollectionControllerComp");

		return nullptr;
	}

	return featureInstancePtr;
}


bool CFeatureCollectionControllerComp::CreateRepresentationFromObject(
			const istd::IChangeable& data,
			const sdl::V1_0::imtlic::CGetFeatureItemGqlRequest& featureItemRequest,
			sdl::V1_0::imtlic::CFeatureData& representationPayload,
			QString& errorMessage) const
{
	const imtlic::CIdentifiableFeatureInfo* featureInfoPtr = dynamic_cast<const imtlic::CIdentifiableFeatureInfo*>(&data);
	if (featureInfoPtr == nullptr){
		errorMessage = QStringLiteral("Unable to create representation from object. Error: Object is invalid");
		SendErrorMessage(0, errorMessage, "CFeatureCollectionControllerComp");

		return false;
	}

	sdl::V1_0::imtlic::GetFeatureItemRequestArguments arguments = featureItemRequest.GetRequestedArguments();
	QByteArray id;
	if (arguments.input->id){
		id = *arguments.input->id;
	}
	representationPayload.id = std::move(id);

	bool ok = CreateRepresentationModelFromFeatureInfo(*featureInfoPtr, representationPayload, errorMessage);
	if (!ok){
		errorMessage = QStringLiteral("Unable to create representaion from object. Error: '%1'").arg(errorMessage);
		SendErrorMessage(0, errorMessage, "CFeatureCollectionControllerComp");

		return false;
	}

	return true;
}


bool CFeatureCollectionControllerComp::UpdateObjectFromRepresentationRequest(
			const imtgql::CGqlRequest& rawGqlRequest,
			const sdl::V1_0::imtlic::CUpdateFeatureGqlRequest& updateFeatureRequest,
			istd::IChangeable& object,
			QString& errorMessage) const
{
	imtlic::CIdentifiableFeatureInfo* featureInfoPtr = dynamic_cast<imtlic::CIdentifiableFeatureInfo*>(&object);
	if (featureInfoPtr == nullptr){
		errorMessage = QStringLiteral("Unable to update feature from representation. Error: Object is invalid");
		SendErrorMessage(0, errorMessage, "CFeatureCollectionControllerComp");

		return false;
	}
	
	sdl::V1_0::imtlic::UpdateFeatureRequestArguments arguments = updateFeatureRequest.GetRequestedArguments();
	if (!arguments.input->id.has_value()){
		I_CRITICAL();
		return false;
	}
	
	if (!arguments.input->item.has_value()){
		I_CRITICAL();
		return false;
	}

	QByteArray featureId = *arguments.input->id;

	QSet<QByteArray> lostPaths;
	CollectFeaturePaths(*featureInfoPtr, QByteArray(), lostPaths);

	featureInfoPtr->ResetData();

	featureInfoPtr->SetObjectUuid(featureId);
	sdl::V1_0::imtlic::CFeatureData featureData = *arguments.input->item;

	bool ok = CreateFeatureFromRepresentationModel(featureData, featureId, *featureInfoPtr, errorMessage);
	if (!ok){
		SendErrorMessage(0, errorMessage, "CFeatureCollectionControllerComp");

		return false;
	}

	QSet<QByteArray> newPaths;
	CollectFeaturePaths(*featureInfoPtr, QByteArray(), newPaths);
	lostPaths.subtract(newPaths);

	QStringList featureNames;
	if (!GetFeaturesWithRequirements(lostPaths, {featureId}, rawGqlRequest, featureNames)){
		errorMessage = QStringLiteral("It could not be checked whether the feature is in use. Please try again.");

		return false;
	}

	if (!featureNames.isEmpty()){
		errorMessage = QStringLiteral("A changed or removed Feature-ID is required by: %1. Remove these requirements first.").arg(JoinNames(featureNames));

		return false;
	}

	SynchronizeProducts({featureId}, featureInfoPtr);
	SynchronizeLicenses({featureId}, featureInfoPtr);

	return true;
}


// private methods

bool CFeatureCollectionControllerComp::GetProductsWithFeatures(
			const QByteArrayList& featureUuids,
			const imtgql::CGqlRequest& gqlRequest,
			QStringList& productNames) const
{
	if (!m_productCollectionCompPtr.IsValid()){
		return true;
	}

	iprm::CParamsSet filterParams;
	imtauth::CTenantFilterParam* tenantFilterPtr = CreateTenantFilterParam(gqlRequest);
	if (tenantFilterPtr != nullptr){
		filterParams.SetEditableParameter("TenantFilter", tenantFilterPtr, true);
	}

	const istd::TUniqueInterfacePtr<imtbase::IObjectCollectionIterator> iteratorPtr = m_productCollectionCompPtr->CreateObjectCollectionIterator(QByteArray(), 0, -1, &filterParams);
	if (!iteratorPtr.IsValid()){
		return false;
	}

	while (iteratorPtr->Next()){
		imtbase::IObjectCollection::DataPtr dataPtr;
		imtlic::IProductInfo* productInfoPtr = iteratorPtr->GetObjectData(dataPtr) ? dynamic_cast<imtlic::IProductInfo*>(dataPtr.GetPtr()) : nullptr;
		if (productInfoPtr == nullptr){
			return false;
		}

		const imtbase::IObjectCollection* featureCollectionPtr = productInfoPtr->GetFeatures();
		if (featureCollectionPtr == nullptr){
			continue;
		}

		for (const imtbase::ICollectionInfo::Id& productFeatureId : featureCollectionPtr->GetElementIds()){
			if (featureUuids.contains(productFeatureId)){
				productNames.append(productInfoPtr->GetName());
				break;
			}
		}
	}

	return true;
}


bool CFeatureCollectionControllerComp::GetFeaturesWithRequirements(
			const QSet<QByteArray>& featurePaths,
			const QByteArrayList& excludedUuids,
			const imtgql::CGqlRequest& gqlRequest,
			QStringList& featureNames) const
{
	if (featurePaths.isEmpty()){
		return true;
	}

	iprm::CParamsSet filterParams;
	imtauth::CTenantFilterParam* tenantFilterPtr = CreateTenantFilterParam(gqlRequest);
	if (tenantFilterPtr != nullptr){
		filterParams.SetEditableParameter("TenantFilter", tenantFilterPtr, true);
	}

	const istd::TUniqueInterfacePtr<imtbase::IObjectCollectionIterator> iteratorPtr = m_objectCollectionCompPtr->CreateObjectCollectionIterator(QByteArray(), 0, -1, &filterParams);
	if (!iteratorPtr.IsValid()){
		return false;
	}

	while (iteratorPtr->Next()){
		if (excludedUuids.contains(iteratorPtr->GetObjectId())){
			continue;
		}

		imtbase::IObjectCollection::DataPtr dataPtr;
		const imtlic::IFeatureInfo* featureInfoPtr = iteratorPtr->GetObjectData(dataPtr) ? dynamic_cast<const imtlic::IFeatureInfo*>(dataPtr.GetPtr()) : nullptr;
		if (featureInfoPtr == nullptr){
			return false;
		}

		if (HasRequirement(*featureInfoPtr, featurePaths)){
			featureNames.append(featureInfoPtr->GetFeatureName());
		}
	}

	return true;
}


void CFeatureCollectionControllerComp::SynchronizeProducts(const QByteArrayList& featureIds, const imtlic::IFeatureInfo* featureInfoPtr) const
{
	if (!m_productCollectionCompPtr.IsValid()){
		return;
	}

	// Every product is read once, whatever the number of the features. Written after the reading: the collection is not
	// changed under its iterator
	const QSet<QByteArray> changedIds(featureIds.cbegin(), featureIds.cend());
	QList<QPair<QByteArray, imtbase::IObjectCollection::DataPtr>> products;
	const bool isRead = imtauth::CollectionSelection::ReadObjects(
				*m_productCollectionCompPtr,
				imtauth::CollectionSelection::FilterExpression(),
				[&](const QByteArray& productId, imtbase::IObjectCollection::DataPtr& dataPtr){
					imtlic::IProductInfo* productInfoPtr = dynamic_cast<imtlic::IProductInfo*>(dataPtr.GetPtr());
					imtbase::IObjectCollection* featureCollectionPtr = productInfoPtr != nullptr ? productInfoPtr->GetFeatures() : nullptr;
					const imtbase::ICollectionInfo::Ids productFeatureIds = featureCollectionPtr != nullptr ? featureCollectionPtr->GetElementIds() : imtbase::ICollectionInfo::Ids();
					const bool isAffected = std::any_of(productFeatureIds.cbegin(), productFeatureIds.cend(), [&changedIds](const QByteArray& id){ return changedIds.contains(id); });
					if (isAffected){
						products.append(qMakePair(productId, dataPtr));
					}

					return true;
				});
	if (!isRead){
		SendErrorMessage(
					0,
					QStringLiteral("Not all products could be read, the change of the features '%1' may be missing in some of them").arg(QString::fromUtf8(featureIds.join(", "))),
					"CFeatureCollectionControllerComp");
	}

	for (QPair<QByteArray, imtbase::IObjectCollection::DataPtr>& product : products){
		imtlic::IProductInfo* productInfoPtr = dynamic_cast<imtlic::IProductInfo*>(product.second.GetPtr());
		Q_ASSERT(productInfoPtr != nullptr);

		// Removing the feature drops the optional parts that the product takes from it: a changed feature keeps them
		const imtlic::IProductInfo::OptionalFeatureInfos optionalFeatures = productInfoPtr->GetOptionalFeatures();

		const imtbase::ICollectionInfo::Ids productFeatureIds = productInfoPtr->GetFeatures()->GetElementIds();
		for (const QByteArray& featureId : productFeatureIds){
			if (!changedIds.contains(featureId)){
				continue;
			}

			productInfoPtr->RemoveFeature(featureId);
			if (featureInfoPtr != nullptr){
				productInfoPtr->AddFeature(featureId, *featureInfoPtr);
				productInfoPtr->SetOptionalFeatures(optionalFeatures);
			}
		}

		if (!m_productCollectionCompPtr->SetObjectData(product.first, *productInfoPtr)){
			SendErrorMessage(
						0,
						QStringLiteral("The change of the features '%1' could not be written into the product '%2'")
									.arg(QString::fromUtf8(featureIds.join(", ")), QString::fromUtf8(product.first)),
						"CFeatureCollectionControllerComp");
		}
	}
}


void CFeatureCollectionControllerComp::SynchronizeLicenses(const QByteArrayList& featureIds, const imtlic::IFeatureInfo* featureInfoPtr) const
{
	if (!m_licenseCollectionCompPtr.IsValid()){
		return;
	}

	QList<QPair<QByteArray, imtbase::IObjectCollection::DataPtr>> licenses;
	const bool isRead = imtauth::CollectionSelection::ReadObjects(
				*m_licenseCollectionCompPtr,
				imtauth::CollectionSelection::FilterExpression(),
				[&](const QByteArray& licenseId, imtbase::IObjectCollection::DataPtr& dataPtr){
					const imtlic::CLicenseDefinition* licenseDefinitionPtr = dynamic_cast<const imtlic::CLicenseDefinition*>(dataPtr.GetPtr());
					const bool isAffected = licenseDefinitionPtr != nullptr
								&& std::any_of(featureIds.cbegin(), featureIds.cend(), [licenseDefinitionPtr](const QByteArray& id){ return licenseDefinitionPtr->ContainsFeature(id); });
					if (isAffected){
						licenses.append(qMakePair(licenseId, dataPtr));
					}

					return true;
				});
	if (!isRead){
		SendErrorMessage(
					0,
					QStringLiteral("Not all licenses could be read, the change of the features '%1' may be missing in some of them").arg(QString::fromUtf8(featureIds.join(", "))),
					"CFeatureCollectionControllerComp");
	}

	for (QPair<QByteArray, imtbase::IObjectCollection::DataPtr>& license : licenses){
		imtlic::CLicenseDefinition* licenseDefinitionPtr = dynamic_cast<imtlic::CLicenseDefinition*>(license.second.GetPtr());
		Q_ASSERT(licenseDefinitionPtr != nullptr);

		for (const QByteArray& featureId : featureIds){
			if (!licenseDefinitionPtr->ContainsFeature(featureId)){
				continue;
			}

			licenseDefinitionPtr->RemoveFeature(featureId);
			if (featureInfoPtr != nullptr){
				imtlic::ILicenseDefinition::FeatureInfo featureInfo;
				featureInfo.id = featureId;
				featureInfo.name = featureInfoPtr->GetFeatureName();
				licenseDefinitionPtr->AddFeature(featureInfo);
			}
		}

		if (!m_licenseCollectionCompPtr->SetObjectData(license.first, *licenseDefinitionPtr)){
			SendErrorMessage(
						0,
						QStringLiteral("The change of the features '%1' could not be written into the license '%2'")
									.arg(QString::fromUtf8(featureIds.join(", ")), QString::fromUtf8(license.first)),
						"CFeatureCollectionControllerComp");
		}
	}
}


} // namespace imtlicgql


