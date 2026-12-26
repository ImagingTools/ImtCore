// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ImtCore includes
#include <imtlic/CFeatureInfo.h>
#include <GeneratedFiles/imtlicsdl/SDL/1.0/CPP/Features_fwd.h>


namespace imtlicgql
{


class CFeatureCollectionControllerComp: public sdl::V1_0::imtlic::CFeatureCollectionControllerCompBase
{
public:
	typedef sdl::V1_0::imtlic::CFeatureCollectionControllerCompBase BaseClass;

	I_BEGIN_COMPONENT(CFeatureCollectionControllerComp);
		I_ASSIGN(m_featureInfoFactCompPtr, "FeatureFactory", "Factory used for creation of the new feature instance", true, "FeatureFactory");
		I_ASSIGN(m_productCollectionCompPtr, "ProductCollection", "Product collection", false, "ProductCollection");
		I_ASSIGN(m_licenseCollectionCompPtr, "LicenseCollection", "License collection", false, "LicenseCollection");
	I_END_COMPONENT;

protected:
	bool CreateFeatureFromRepresentationModel(
				const sdl::V1_0::imtlic::CFeatureData& featureRepresentationData,
				const QByteArray& rootFeatureId,
				imtlic::CFeatureInfo& featureInfo,
				QString& errorMessage,
				bool isRootFeature = true) const;
	bool CreateRepresentationModelFromFeatureInfo(
				const imtlic::CFeatureInfo& featureInfo,
				sdl::V1_0::imtlic::CFeatureData& featureRepresentationData,
				QString& errorMessage) const;

	// reimplemented (sdl::V1_0::imtlic::CFeatureCollectionControllerCompBase)
	virtual bool OnBeforeRemoveElements(const QByteArrayList& elementIds, const imtgql::CGqlRequest& gqlRequest, QString& errorMessage) const override;
	virtual void OnAfterRemoveElements(const QByteArrayList& elementIds, const imtgql::CGqlRequest& gqlRequest) const override;

	virtual bool CreateRepresentationFromObject(
				const imtbase::IObjectCollectionIterator& objectCollectionIterator,
				const sdl::V1_0::imtlic::CFeaturesListGqlRequest& featuresListRequest,
				sdl::V1_0::imtlic::CFeatureItem& representationObject,
				QString& errorMessage) const override;
	virtual istd::IChangeableUniquePtr CreateObjectFromRepresentation(
				const sdl::V1_0::imtlic::CFeatureData& featureDataRepresentation,
				QByteArray& newObjectId,
				QString& errorMessage) const override;
	virtual bool CreateRepresentationFromObject(
				const istd::IChangeable& data,
				const sdl::V1_0::imtlic::CGetFeatureItemGqlRequest& featureItemRequest,
				sdl::V1_0::imtlic::CFeatureData& representationPayload,
				QString& errorMessage) const override;
	virtual bool UpdateObjectFromRepresentationRequest(
				const ::imtgql::CGqlRequest& rawGqlRequest,
				const sdl::V1_0::imtlic::CUpdateFeatureGqlRequest& updateFeatureRequest,
				istd::IChangeable& object,
				QString& errorMessage) const override;

private:
	/**
		Get the names of the products of the organization of the request that contain one of the features.
		\return	False if the products could not be read.
	*/
	bool GetProductsWithFeatures(const QByteArrayList& featureUuids, const imtgql::CGqlRequest& gqlRequest, QStringList& productNames) const;

	/**
		Get the names of the features of the organization of the request that require one of the feature paths.
		\param	excludedUuids	Features that are not looked at: those that are removed or changed themselves.
		\return	False if the features could not be read.
	*/
	bool GetFeaturesWithRequirements(
				const QSet<QByteArray>& featurePaths,
				const QByteArrayList& excludedUuids,
				const imtgql::CGqlRequest& gqlRequest,
				QStringList& featureNames) const;
	void SynchronizeProducts(const QByteArrayList& featureIds, const imtlic::IFeatureInfo* featureInfoPtr = nullptr) const;
	void SynchronizeLicenses(const QByteArrayList& featureIds, const imtlic::IFeatureInfo* featureInfoPtr = nullptr) const;

private:
	I_FACT(imtlic::IFeatureInfo, m_featureInfoFactCompPtr);
	I_REF(imtbase::IObjectCollection, m_productCollectionCompPtr);
	I_REF(imtbase::IObjectCollection, m_licenseCollectionCompPtr);
};


} // namespace imtlicgql


