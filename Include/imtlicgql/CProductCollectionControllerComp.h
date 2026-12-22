// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QMap>

// ImtCore includes
#include <imtlic/IProductInfo.h>
#include <imtservergql/CObjectCollectionControllerCompBase.h>
#include <GeneratedFiles/imtlicsdl/SDL/1.0/CPP/Products_fwd.h>


namespace imtlicgql
{


class CProductCollectionControllerComp: public sdl::V1_0::imtlic::CProductCollectionControllerCompBase
{
public:
	typedef sdl::V1_0::imtlic::CProductCollectionControllerCompBase BaseClass;

	I_BEGIN_COMPONENT(CProductCollectionControllerComp);
		I_ASSIGN(m_licenseCollectionCompPtr, "LicenseCollection", "License collection", true, "LicenseCollection");
		I_ASSIGN(m_featureCollectionCompPtr, "FeatureCollection", "Feature collection", true, "FeatureCollection");
		I_ASSIGN_MULTI_0(m_importFeaturePermissionsAttrPtr, "ImportFeaturePermissions", "Permissions required when an import writes to the feature catalog", false);
		I_ASSIGN(m_productInfoFactCompPtr, "ProductFactory", "Factory used for creation of the new product instance", true, "ProductFactory");
	I_END_COMPONENT;

protected:
	// reimplemented (sdl::V1_0::imtbase::CImtCollectionGqlHandlerCompBase)
	virtual sdl::V1_0::imtbase::CImportObjectPayload OnImportObject(
				const sdl::V1_0::imtbase::CImportObjectGqlRequest& importObjectRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;

	virtual void OnAfterSetObjectName(
				const QByteArray& objectId,
				const QString& oldName,
				const QString& newName,
				const imtgql::CGqlRequest& gqlRequest) const override;

	// reimplemented (sdl::V1_0::imtlic::CProductCollectionControllerCompBase)
	virtual bool CreateRepresentationFromObject(
				const imtbase::IObjectCollectionIterator& objectCollectionIterator,
				const sdl::V1_0::imtlic::CProductsListGqlRequest& productsListRequest,
				sdl::V1_0::imtlic::CProductItem& representationObject,
				QString& errorMessage) const override;
	virtual istd::IChangeableUniquePtr CreateObjectFromRepresentation(
				const sdl::V1_0::imtlic::CProductData& productDataRepresentation,
				QByteArray& newObjectId,
				QString& errorMessage) const override;
	virtual bool CreateRepresentationFromObject(
				const istd::IChangeable& data,
				const sdl::V1_0::imtlic::CProductItemGqlRequest& productItemRequest,
				sdl::V1_0::imtlic::CProductData& representationPayload,
				QString& errorMessage) const override;
	virtual bool UpdateObjectFromRepresentationRequest(
				const ::imtgql::CGqlRequest& rawGqlRequest,
				const sdl::V1_0::imtlic::CProductUpdateGqlRequest& productUpdateRequest,
				istd::IChangeable& object,
				QString& errorMessage) const override;

	virtual QString GetExtensionFromMimeType(const imtbase::CMimeType& mimeType) const override;

	/**
		An imported product is checked and keyed for the tenant of the request: its product id must be new in the tenant,
		its root features must not be in the catalog of the tenant under another key, and its features are keyed as the
		catalog of the tenant keys them.
	*/
	virtual bool PrepareImportedObject(const imtgql::CGqlRequest& gqlRequest, istd::IChangeable& object, QString& errorMessage) const override;

	// reimplemented (imtservergql::CObjectCollectionControllerCompBase)
	virtual bool IsNameStoredInDocument() const override;

private:
	bool BuildImportPreview(
				const imtgql::CGqlRequest& gqlRequest,
				const QByteArray& objectId,
				istd::IChangeable& object,
				QList<sdl::V1_0::imtbase::CImportPreviewChange>& featureChanges,
				QString& errorMessage) const;

	virtual QString GetExportFileName(const QByteArray& objectId) const override;

private:
	/**
		Put the features of the imported product into the feature catalog of the tenant: new features are added to the
		tenant, a feature already in its catalog is replaced by the imported version.
	*/
	bool WriteImportedFeatures(const QByteArray& objectId, const ::imtgql::CGqlRequest& gqlRequest) const;

	/**
		Map the public uuids of features to their keys in the feature catalog of the tenant of the request: the key of
		the copy the tenant has, otherwise the uuid itself while no tenant uses it, otherwise a key derived from the
		tenant and the uuid. Each tenant keeps its own copy of a feature that products of several tenants share.
		\return \c false if the catalog could not be read.
	*/
	bool MapFeatureKeys(
				const QByteArrayList& featureUuids,
				const ::imtgql::CGqlRequest& gqlRequest,
				QMap<QByteArray, QByteArray>& featureKeys) const;

	/**
		Select the elements of the collection: of the tenant of the request, or of every tenant without a request.
		\param objectIds Elements to select, all elements if empty.
		\return \c false if the collection could not be read.
	*/
	bool SelectElementIds(
				const imtbase::IObjectCollection& collection,
				const QByteArrayList& objectIds,
				const ::imtgql::CGqlRequest* tenantRequestPtr,
				QByteArrayList& selectedIds,
				bool ownedOnly = false) const;

	bool FillObjectFromRepresentation(
				const sdl::V1_0::imtlic::CProductData& representation,
				istd::IChangeable& object,
				QByteArray& objectId,
				QString& errorMessage) const;
protected:
	I_REF(imtbase::IObjectCollection, m_licenseCollectionCompPtr);
	I_REF(imtbase::IObjectCollection, m_featureCollectionCompPtr);
	I_MULTIATTR(QByteArray, m_importFeaturePermissionsAttrPtr);
	I_FACT(imtlic::IProductInfo, m_productInfoFactCompPtr);
};


} // namespace imtlicgql


