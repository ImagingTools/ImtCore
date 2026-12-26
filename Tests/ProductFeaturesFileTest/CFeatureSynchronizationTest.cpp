// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "CFeatureSynchronizationTest.h"


// ACF includes
#include <icomp/TSimComponentWrap.h>
#include <itest/CStandardTestExecutor.h>

// ImtCore includes
#include <imtbase/CObjectCollectionBase.h>
#include <imtgql/CGqlRequest.h>
#include <imtlic/CFeatureInfo.h>
#include <imtlic/CLicenseDefinition.h>
#include <imtlic/CProductInfo.h>
#include <GeneratedFiles/imtlicsdl/SDL/1.0/CPP/Features.h>
#include <imtlicgql/CFeatureCollectionControllerComp.h>


namespace
{


const QByteArray s_changedFeatureUuid = "7a1d3c52-9f0e-4b8a-a6d2-3e5c1f0b9d47";
const QByteArray s_otherFeatureUuid = "0c5b7e11-4d2a-4f63-8b7e-52a9d1c3f608";


class CTestCatalogCollectionComp:
			public icomp::CComponentBase,
			public imtbase::CObjectCollectionBase
{
public:
	typedef icomp::CComponentBase BaseClass;

	I_BEGIN_COMPONENT(CTestCatalogCollectionComp);
		I_REGISTER_INTERFACE(imtbase::IObjectCollection);
		I_REGISTER_INTERFACE(imtbase::IObjectCollectionInfo);
		I_REGISTER_INTERFACE(imtbase::ICollectionInfo);
	I_END_COMPONENT;

	mutable QByteArrayList m_writtenIds;

	// reimplemented (imtbase::IObjectCollection)
	virtual bool SetObjectData(
				const Id& objectId,
				const istd::IChangeable& object,
				CompatibilityMode mode = CM_WITHOUT_REFS,
				const imtbase::IOperationContext* operationContextPtr = nullptr) override
	{
		m_writtenIds << objectId;

		return imtbase::CObjectCollectionBase::SetObjectData(objectId, object, mode, operationContextPtr);
	}

protected:
	// reimplemented (imtbase::CObjectCollectionBase)
	virtual istd::IChangeableUniquePtr CreateObjectInstance(const QByteArray& typeId) const override
	{
		if (typeId == "Product"){
			return new imtlic::CIdentifiableProductInfo;
		}
		if (typeId == "License"){
			return new imtlic::CIdentifiableLicenseDefinition;
		}

		return new imtlic::CIdentifiableFeatureInfo;
	}
};


class CTestFeatureCollectionControllerComp: public imtlicgql::CFeatureCollectionControllerComp
{
public:
	typedef imtlicgql::CFeatureCollectionControllerComp BaseClass;

	I_BEGIN_COMPONENT(CTestFeatureCollectionControllerComp);
	I_END_COMPONENT;

	using BaseClass::OnAfterRemoveElements;
	using BaseClass::UpdateObjectFromRepresentationRequest;
};


class CFixture
{
public:
	CFixture()
	{
		features->InitComponent();
		products->InitComponent();
		licenses->InitComponent();

		controller->SetRef("ObjectCollection", features);
		controller->SetRef("ProductCollection", products);
		controller->SetRef("LicenseCollection", licenses);
		controller->InitComponent();

		// Not by a function with the feature as a parameter: GCC 13 drops the virtual call for the second feature
		// and everything after it (-O2, the devirtualization between functions)
		m_changedFeature.SetObjectUuid(s_changedFeatureUuid);
		m_changedFeature.SetFeatureId("Sensors");
		m_changedFeature.SetFeatureName(QStringLiteral("Sensors"));
		m_otherFeature.SetObjectUuid(s_otherFeatureUuid);
		m_otherFeature.SetFeatureId("Reports");
		m_otherFeature.SetFeatureName(QStringLiteral("Reports"));
		features->InsertNewObject("Feature", QString(), QString(), &m_changedFeature, s_changedFeatureUuid);
	}

	void AddProduct(const QByteArray& productId, bool hasChangedFeature)
	{
		imtlic::CIdentifiableProductInfo product;
		product.SetObjectUuid(productId);
		product.SetProductId(productId);
		product.AddFeature(s_otherFeatureUuid, m_otherFeature);

		imtlic::IProductInfo::OptionalFeatureInfos optionalFeatures;
		optionalFeatures << imtlic::IProductInfo::OptionalFeatureInfo{s_otherFeatureUuid, {"Print"}};
		if (hasChangedFeature){
			product.AddFeature(s_changedFeatureUuid, m_changedFeature);
			optionalFeatures << imtlic::IProductInfo::OptionalFeatureInfo{s_changedFeatureUuid, {"Export"}};
		}
		product.SetOptionalFeatures(optionalFeatures);

		products->InsertNewObject("Product", QString(), QString(), &product, productId);
	}

	void AddLicense(const QByteArray& licenseId, bool hasChangedFeature)
	{
		imtlic::CIdentifiableLicenseDefinition license;
		license.SetObjectUuid(licenseId);
		license.SetLicenseId(licenseId);

		imtlic::ILicenseDefinition::FeatureInfos featureInfos;
		featureInfos << imtlic::ILicenseDefinition::FeatureInfo{s_otherFeatureUuid, QStringLiteral("Reports")};
		if (hasChangedFeature){
			featureInfos << imtlic::ILicenseDefinition::FeatureInfo{s_changedFeatureUuid, QStringLiteral("Sensors")};
		}
		license.SetFeatureInfos(featureInfos);

		licenses->InsertNewObject("License", QString(), QString(), &license, licenseId);
	}

	bool RenameFeature(const QString& name)
	{
		imtgql::CGqlParamObject item;
		item.InsertParam("featureId", QVariant(QStringLiteral("Sensors")));
		item.InsertParam("featureName", QVariant(name));

		imtgql::CGqlParamObject input;
		input.InsertParam("id", QVariant(QString::fromUtf8(s_changedFeatureUuid)));
		input.InsertParam("item", item);

		imtgql::CGqlRequest request;
		request.SetCommandId(sdl::V1_0::imtlic::CUpdateFeatureGqlRequest::GetCommandId());
		request.AddParam("input", input);

		const sdl::V1_0::imtlic::CUpdateFeatureGqlRequest updateRequest(request, false);
		imtlic::CIdentifiableFeatureInfo feature;
		QString errorMessage;

		return controller->UpdateObjectFromRepresentationRequest(request, updateRequest, feature, errorMessage);
	}

	/**
		The name of the changed feature in the product, empty if the product does not have the feature.
	*/
	QString GetFeatureNameInProduct(const QByteArray& productId)
	{
		imtbase::IObjectCollection::DataPtr productDataPtr;
		if (!products->GetObjectData(productId, productDataPtr)){
			return QString();
		}

		imtlic::IProductInfo* productPtr = dynamic_cast<imtlic::IProductInfo*>(productDataPtr.GetPtr());
		imtbase::IObjectCollection::DataPtr featureDataPtr;
		if (productPtr == nullptr || !productPtr->GetFeatures()->GetObjectData(s_changedFeatureUuid, featureDataPtr)){
			return QString();
		}

		const imtlic::IFeatureInfo* featurePtr = dynamic_cast<const imtlic::IFeatureInfo*>(featureDataPtr.GetPtr());

		return featurePtr != nullptr ? featurePtr->GetFeatureName() : QString();
	}

	QByteArrayList GetOptionalParts(const QByteArray& productId, const QByteArray& featureId)
	{
		imtbase::IObjectCollection::DataPtr productDataPtr;
		if (products->GetObjectData(productId, productDataPtr)){
			const imtlic::IProductInfo* productPtr = dynamic_cast<const imtlic::IProductInfo*>(productDataPtr.GetPtr());
			if (productPtr != nullptr){
				const imtlic::IProductInfo::OptionalFeatureInfos optionalFeatures = productPtr->GetOptionalFeatures();
				for (const imtlic::IProductInfo::OptionalFeatureInfo& optionalFeature : optionalFeatures){
					if (optionalFeature.featureId == featureId){
						return optionalFeature.subFeatureIds;
					}
				}
			}
		}

		return QByteArrayList();
	}

	/**
		The features of the license by their ID.
	*/
	QMap<QByteArray, QString> GetLicenseFeatures(const QByteArray& licenseId)
	{
		QMap<QByteArray, QString> retVal;

		imtbase::IObjectCollection::DataPtr licenseDataPtr;
		if (licenses->GetObjectData(licenseId, licenseDataPtr)){
			const imtlic::ILicenseDefinition* licensePtr = dynamic_cast<const imtlic::ILicenseDefinition*>(licenseDataPtr.GetPtr());
			if (licensePtr != nullptr){
				const imtlic::ILicenseDefinition::FeatureInfos featureInfos = licensePtr->GetFeatureInfos();
				for (const imtlic::ILicenseDefinition::FeatureInfo& featureInfo : featureInfos){
					retVal.insert(featureInfo.id, featureInfo.name);
				}
			}
		}

		return retVal;
	}

	icomp::TSimSharedComponentPtr<CTestCatalogCollectionComp> features;
	icomp::TSimSharedComponentPtr<CTestCatalogCollectionComp> products;
	icomp::TSimSharedComponentPtr<CTestCatalogCollectionComp> licenses;
	icomp::TSimSharedComponentPtr<CTestFeatureCollectionControllerComp> controller;

private:
	imtlic::CIdentifiableFeatureInfo m_changedFeature;
	imtlic::CIdentifiableFeatureInfo m_otherFeature;
};


} // namespace


void CFeatureSynchronizationTest::testUpdatedFeature_IsWrittenIntoAllProducts()
{
	CFixture fixture;
	fixture.AddProduct("first", true);
	fixture.AddProduct("without", false);
	fixture.AddProduct("second", true);

	QVERIFY(fixture.RenameFeature(QStringLiteral("Devices")));

	QCOMPARE(fixture.GetFeatureNameInProduct("first"), QStringLiteral("Devices"));
	QCOMPARE(fixture.GetFeatureNameInProduct("second"), QStringLiteral("Devices"));

	// A product without the feature neither gets it nor is written
	QCOMPARE(fixture.GetFeatureNameInProduct("without"), QString());
	QVERIFY(!fixture.products->m_writtenIds.contains("without"));
}


void CFeatureSynchronizationTest::testUpdatedFeature_IsWrittenIntoAllLicenses()
{
	CFixture fixture;
	fixture.AddLicense("first", true);
	fixture.AddLicense("without", false);
	fixture.AddLicense("second", true);

	QVERIFY(fixture.RenameFeature(QStringLiteral("Devices")));

	const QMap<QByteArray, QString> expected = {{s_otherFeatureUuid, QStringLiteral("Reports")}, {s_changedFeatureUuid, QStringLiteral("Devices")}};
	QCOMPARE(fixture.GetLicenseFeatures("first"), expected);
	QCOMPARE(fixture.GetLicenseFeatures("second"), expected);
	QVERIFY(!fixture.licenses->m_writtenIds.contains("without"));
}


void CFeatureSynchronizationTest::testUpdatedFeature_KeepsOptionalPartsOfProducts()
{
	CFixture fixture;
	fixture.AddProduct("first", true);
	fixture.AddProduct("second", true);

	QVERIFY(fixture.RenameFeature(QStringLiteral("Devices")));

	for (const QByteArray& productId : {QByteArrayLiteral("first"), QByteArrayLiteral("second")}){
		QCOMPARE(fixture.GetFeatureNameInProduct(productId), QStringLiteral("Devices"));
		QCOMPARE(fixture.GetOptionalParts(productId, s_changedFeatureUuid), QByteArrayList{"Export"});
		QCOMPARE(fixture.GetOptionalParts(productId, s_otherFeatureUuid), QByteArrayList{"Print"});
	}
}


void CFeatureSynchronizationTest::testRemovedFeature_IsRemovedFromAllProductsAndLicenses()
{
	CFixture fixture;
	for (const QByteArray& id : {QByteArrayLiteral("first"), QByteArrayLiteral("second")}){
		fixture.AddProduct(id, true);
		fixture.AddLicense(id, true);
	}

	fixture.controller->OnAfterRemoveElements({s_changedFeatureUuid}, imtgql::CGqlRequest());

	const QMap<QByteArray, QString> expected = {{s_otherFeatureUuid, QStringLiteral("Reports")}};
	for (const QByteArray& id : {QByteArrayLiteral("first"), QByteArrayLiteral("second")}){
		QCOMPARE(fixture.GetFeatureNameInProduct(id), QString());
		QVERIFY(fixture.GetOptionalParts(id, s_changedFeatureUuid).isEmpty());
		QCOMPARE(fixture.GetOptionalParts(id, s_otherFeatureUuid), QByteArrayList{"Print"});
		QCOMPARE(fixture.GetLicenseFeatures(id), expected);
	}
}


I_ADD_TEST(CFeatureSynchronizationTest);


