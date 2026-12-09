// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtlicgql/CFeatureDependenciesProviderComp.h>


// Qt includes
#include <QtCore/QJsonObject>
#include <QtCore/QJsonValue>

// ACF includes
#include <iprm/CParamsSet.h>

// ImtCore includes
#include <imtbase/CComplexCollectionFilter.h>
#include <imtbase/IObjectCollectionIterator.h>
#include <imtlic/IFeatureInfo.h>


namespace imtlicgql
{


// protected methods

// reimplemented (imtservergql::CGqlRepresentationDataControllerComp)

QJsonObject CFeatureDependenciesProviderComp::CreateInternalResponse(const imtgql::CGqlRequest& gqlRequest, QString& errorMessage) const
{
	const imtgql::CGqlParamObject* gqlInputParamPtr = gqlRequest.GetParamObject("input");
	if (gqlInputParamPtr == nullptr){
		errorMessage = QStringLiteral("Unable to get a feature dependencies. GraphQL input params is invalid.");
		SendErrorMessage(0, errorMessage, "CFeatureDependenciesProviderComp");

		return QJsonObject();
	}

	QByteArray features = gqlInputParamPtr->GetParamArgumentValue("FeatureIds").toByteArray();
	if (features.isEmpty()){
		errorMessage = QStringLiteral("Unable to get dependencies for feature with empty Feature-ID.");
		SendErrorMessage(0, errorMessage, "CFeatureDependenciesProviderComp");

		return QJsonObject();
	}

	QByteArrayList featureIds = features.split(';');

	QByteArrayList retVal;

	for (const QByteArray& featureId : featureIds){
		retVal += GetFeatureDependencies(featureId);
	}

	QJsonObject rootObj;
	QJsonObject dataObj;

	dataObj.insert(QStringLiteral("FeatureIds"), QJsonValue::fromVariant(features));
	dataObj.insert(QStringLiteral("FeaturesDependencies"), QJsonValue::fromVariant(retVal.join(';')));

	rootObj.insert(QStringLiteral("data"), dataObj);
	return rootObj;
}


// reimplemented (imtlic::IFeatureDependenciesProvider)

QByteArrayList CFeatureDependenciesProviderComp::GetFeatureDependencies(const QByteArray& featureId) const
{
	if (!m_featureCollectionCompPtr.IsValid()){
		SendErrorMessage(0, QStringLiteral("Unable to get a feature dependencies. Internal error."), "CFeatureDependenciesProviderComp");

		return QByteArrayList();
	}

	QByteArrayList retVal;

	// Walked with a visited set: requirements may form cycles.
	QByteArrayList pendingFeatureIds = GetDirectFeatureDependencies(featureId);
	while (!pendingFeatureIds.isEmpty()){
		const QByteArray requirement = pendingFeatureIds.takeFirst();
		if (requirement == featureId || retVal.contains(requirement)){
			continue;
		}

		retVal << requirement;
		pendingFeatureIds += GetDirectFeatureDependencies(requirement);
	}

	return retVal;
}


const imtlic::IFeatureInfoProvider* CFeatureDependenciesProviderComp::GetDependencyContainer(const QByteArray& /*dependencyId*/) const
{
	return nullptr;
}


// private methods

QByteArrayList CFeatureDependenciesProviderComp::GetDirectFeatureDependencies(const QByteArray& featureId) const
{
	QByteArrayList retVal;

	/**
		A requirement is the full path of a feature. Only a root feature is an object of the collection: the first
		segment of the path names it, and the last one the required feature, the root itself or one of its sub-features.
	*/
	const qsizetype separatorIndex = featureId.indexOf('/');
	const QByteArray rootFeatureId = separatorIndex < 0 ? featureId : featureId.left(separatorIndex);
	const QByteArray featureLeafId = featureId.mid(featureId.lastIndexOf('/') + 1);

	imtbase::IComplexCollectionFilter::FieldFilter fieldFilter;
	fieldFilter.fieldId = QByteArrayLiteral("FeatureId");
	fieldFilter.filterValue = rootFeatureId;

	imtbase::IComplexCollectionFilter::FilterExpression filterExpression;
	filterExpression.fieldFilters << fieldFilter;

	imtbase::CComplexCollectionFilter complexFilter;
	complexFilter.SetFilterExpression(filterExpression);

	iprm::CParamsSet filterParams;
	filterParams.SetEditableParameter("ComplexFilter", &complexFilter);

	istd::TUniqueInterfacePtr<imtbase::IObjectCollectionIterator> iteratorPtr = m_featureCollectionCompPtr->CreateObjectCollectionIterator(QByteArray(), 0, 1, &filterParams);
	if (!iteratorPtr.IsValid() || !iteratorPtr->Next()){
		return retVal;
	}

	imtbase::IObjectCollection::DataPtr dataPtr;
	if (!iteratorPtr->GetObjectData(dataPtr)){
		return retVal;
	}

	const imtlic::IFeatureInfo* featureInfoPtr = dynamic_cast<const imtlic::IFeatureInfo*>(dataPtr.GetPtr());
	if (featureInfoPtr == nullptr){
		return retVal;
	}

	if (featureInfoPtr->GetFeatureId() == featureLeafId){
		return featureInfoPtr->GetRequirements();
	}

	imtlic::IFeatureInfoSharedPtr subfeatureInfoPtr = featureInfoPtr->GetSubFeature(featureLeafId);
	if (subfeatureInfoPtr.IsValid()){
		retVal = subfeatureInfoPtr->GetRequirements();
	}

	return retVal;
}


} // namespace imtlicgql


