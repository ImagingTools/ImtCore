// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "CGqlObjectCollectionDelegateTest.h"


// STL includes
#include <memory>

// Qt includes
#include <QtCore/QJsonArray>
#include <QtCore/QJsonObject>

// ACF includes
#include <icomp/TMakeComponentWrap.h>
#include <icomp/TSimComponentWrap.h>
#include <iprm/CParamsSet.h>
#include <itest/CStandardTestExecutor.h>

// ImtCore includes
#include <imtcol/CObjectIdFilter.h>
#include <imtgql/IGqlRequest.h>
#include <imtserverapp/CGqlObjectCollectionDelegateComp.h>
#include <imtserverapp/IJsonRepresentationController.h>


/**
	Representation of the selection parameters that keeps the ObjectIdFilter it was given.
*/
class CSimParamSetRepresentationController: virtual public imtserverapp::IJsonRepresentationController
{
public:
	bool isRepresentable = true;
	mutable bool isObjectIdFilterSent = false;
	mutable QByteArrayList objectIds;
	mutable bool isObjectIdIn = false;

	// reimplemented (imtserverapp::IJsonRepresentationController)
	virtual RepresentationInfo GetRepresentationInfo() const override
	{
		return RepresentationInfo();
	}

	virtual QByteArray GetTypeId() const override
	{
		return QByteArray();
	}

	virtual bool IsModelSupported(const istd::IChangeable& /*dataModel*/) const override
	{
		return true;
	}

	virtual bool GetRepresentationFromDataModel(
				const istd::IChangeable& dataModel,
				QJsonObject& representation,
				const iprm::IParamsSet* /*paramsPtr*/) const override
	{
		const iprm::IParamsSet* paramsSetPtr = dynamic_cast<const iprm::IParamsSet*>(&dataModel);
		const imtcol::IObjectIdFilter* objectIdFilterPtr = paramsSetPtr == nullptr ?
					nullptr :
					dynamic_cast<const imtcol::IObjectIdFilter*>(paramsSetPtr->GetParameter(imtcol::IObjectIdFilter::PARAM_ID));

		isObjectIdFilterSent = objectIdFilterPtr != nullptr;
		objectIds = isObjectIdFilterSent ? objectIdFilterPtr->GetObjectIds() : QByteArrayList();
		isObjectIdIn = isObjectIdFilterSent && objectIdFilterPtr->GetConditionType() == imtcol::IObjectIdFilter::CT_IN;

		representation.insert(QStringLiteral("parameters"), QJsonArray());

		return isRepresentable;
	}

	virtual bool GetDataModelFromRepresentation(const QJsonObject& /*representation*/, istd::IChangeable& /*dataModel*/) const override
	{
		return false;
	}
};


/**
	The remote collection delegate of the collection Items with the simulated representation of the parameters.
*/
class CRemoteDelegateSetup
{
public:
	using RepresentationComp	= icomp::TMakeComponentWrap<CSimParamSetRepresentationController, imtserverapp::IJsonRepresentationController>;
	using DelegateComp			= icomp::TSimComponentWrap<imtserverapp::CGqlObjectCollectionDelegateComp>;

	CRemoteDelegateSetup()
	{
		representationPtr->InitComponent();

		delegate.SetIdAttr(QByteArrayLiteral("CollectionId"), QByteArrayLiteral("Items"));
		delegate.SetRef(QByteArrayLiteral("ParamSetRepresentationController"), representationPtr);
		delegate.InitComponent();
	}

	icomp::TSimSharedComponentPtr<RepresentationComp> representationPtr;
	DelegateComp delegate;
};


// private slots

void CGqlObjectCollectionDelegateTest::ObjectIdFilterIsSentTest()
{
	CRemoteDelegateSetup setup;

	imtcol::CObjectIdFilter objectIdFilter;
	objectIdFilter.SetObjectIds({QByteArrayLiteral("Alpha"), QByteArrayLiteral("Beta")});
	objectIdFilter.SetConditionType(imtcol::IObjectIdFilter::CT_IN);

	iprm::CParamsSet params;
	params.SetEditableParameter(imtcol::IObjectIdFilter::PARAM_ID, &objectIdFilter);

	const std::unique_ptr<imtgql::IGqlRequest> requestPtr(setup.delegate.CreateGetElementCountRequest(&params));
	QVERIFY(requestPtr != nullptr);
	QVERIFY(setup.representationPtr->isObjectIdFilterSent);
	QCOMPARE(setup.representationPtr->objectIds, QByteArrayList({QByteArrayLiteral("Alpha"), QByteArrayLiteral("Beta")}));
	QVERIFY(setup.representationPtr->isObjectIdIn);
}


/**
	An empty list with IN has nothing to select and is not sent. An empty list with NOT IN restricts nothing and is sent.
*/
void CGqlObjectCollectionDelegateTest::ObjectIdFilterWithoutIdsIsNotSentTest()
{
	CRemoteDelegateSetup setup;

	imtcol::CObjectIdFilter objectIdFilter;
	objectIdFilter.SetConditionType(imtcol::IObjectIdFilter::CT_IN);

	iprm::CParamsSet params;
	params.SetEditableParameter(imtcol::IObjectIdFilter::PARAM_ID, &objectIdFilter);

	QVERIFY(std::unique_ptr<imtgql::IGqlRequest>(setup.delegate.CreateGetElementCountRequest(&params)) == nullptr);
	QVERIFY(std::unique_ptr<imtgql::IGqlRequest>(setup.delegate.CreateGetElementListRequest(0, -1, &params)) == nullptr);
	QVERIFY(std::unique_ptr<imtgql::IGqlRequest>(setup.delegate.CreateRemoveObjectSetRequest(&params, -1, nullptr)) == nullptr);

	objectIdFilter.SetConditionType(imtcol::IObjectIdFilter::CT_NOT_IN);

	QVERIFY(std::unique_ptr<imtgql::IGqlRequest>(setup.delegate.CreateGetElementCountRequest(&params)) != nullptr);
	QVERIFY(setup.representationPtr->isObjectIdFilterSent);
	QVERIFY(!setup.representationPtr->isObjectIdIn);
}


/**
	Parameters that cannot be represented are not dropped: without them the request would select or remove all objects.
*/
void CGqlObjectCollectionDelegateTest::FailedRepresentationSendsNoRequestTest()
{
	CRemoteDelegateSetup setup;
	setup.representationPtr->isRepresentable = false;

	const iprm::CParamsSet params;

	QVERIFY(std::unique_ptr<imtgql::IGqlRequest>(setup.delegate.CreateGetElementCountRequest(&params)) == nullptr);
	QVERIFY(std::unique_ptr<imtgql::IGqlRequest>(setup.delegate.CreateGetSubCollectionRequest(0, -1, &params)) == nullptr);
	QVERIFY(std::unique_ptr<imtgql::IGqlRequest>(setup.delegate.CreateRemoveObjectSetRequest(&params, -1, nullptr)) == nullptr);
}


I_ADD_TEST(CGqlObjectCollectionDelegateTest);

