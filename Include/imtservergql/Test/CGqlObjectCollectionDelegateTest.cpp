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
#include <imtcol/CDocumentIdFilter.h>
#include <imtcol/CObjectIdFilter.h>
#include <imtgql/IGqlRequest.h>
#include <imtserverapp/CGqlObjectCollectionDelegateComp.h>
#include <imtserverapp/IJsonRepresentationController.h>


/**
	Representation of the selection parameters that keeps the DocumentIdFilter it was given, the filter that a server
	older than the ObjectIdFilter applies.
*/
class CSimParamSetRepresentationController: virtual public imtserverapp::IJsonRepresentationController
{
public:
	bool isRepresentable = true;
	mutable bool isDocumentIdFilterSent = false;
	mutable QByteArrayList documentIds;
	mutable bool isDocumentIdIn = false;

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
		const imtcol::IDocumentIdFilter* documentIdFilterPtr = paramsSetPtr == nullptr ?
					nullptr :
					dynamic_cast<const imtcol::IDocumentIdFilter*>(paramsSetPtr->GetParameter(QByteArrayLiteral("DocumentIdFilter")));

		isDocumentIdFilterSent = documentIdFilterPtr != nullptr;
		documentIds = isDocumentIdFilterSent ? documentIdFilterPtr->GetDocumentIds() : QByteArrayList();
		isDocumentIdIn = isDocumentIdFilterSent && documentIdFilterPtr->GetConditionType() == imtcol::IDocumentIdFilter::CT_IN;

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

void CGqlObjectCollectionDelegateTest::ObjectIdFilterIsSentAsDocumentIdFilterTest()
{
	CRemoteDelegateSetup setup;

	imtcol::CObjectIdFilter objectIdFilter;
	objectIdFilter.SetObjectIds({QByteArrayLiteral("Alpha"), QByteArrayLiteral("Beta")});
	objectIdFilter.SetConditionType(imtcol::IObjectIdFilter::CT_IN);

	iprm::CParamsSet params;
	params.SetEditableParameter(imtcol::IObjectIdFilter::PARAM_ID, &objectIdFilter);

	const std::unique_ptr<imtgql::IGqlRequest> requestPtr(setup.delegate.CreateGetElementCountRequest(&params));
	QVERIFY(requestPtr != nullptr);
	QVERIFY(setup.representationPtr->isDocumentIdFilterSent);
	QCOMPARE(setup.representationPtr->documentIds, QByteArrayList({QByteArrayLiteral("Alpha"), QByteArrayLiteral("Beta")}));
	QVERIFY(setup.representationPtr->isDocumentIdIn);
}


/**
	An older server reads a DocumentIdFilter without IDs as no filter and skips the ObjectIdFilter, so an empty list with
	IN is not sent: it would select, count or remove all objects. An empty list with NOT IN restricts nothing anyway.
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
	QVERIFY(!setup.representationPtr->isDocumentIdFilterSent);
}


void CGqlObjectCollectionDelegateTest::GivenDocumentIdFilterIsJoinedTest_data()
{
	QTest::addColumn<QByteArrayList>("objectIds");
	QTest::addColumn<bool>("isObjectIn");
	QTest::addColumn<QByteArrayList>("givenIds");
	QTest::addColumn<int>("givenConditionType");
	QTest::addColumn<bool>("isSent");
	QTest::addColumn<QByteArrayList>("expectedIds");
	QTest::addColumn<bool>("isExpectedIn");

	const QByteArray alpha = QByteArrayLiteral("Alpha");
	const QByteArray beta = QByteArrayLiteral("Beta");
	const QByteArray gamma = QByteArrayLiteral("Gamma");

	const int givenNone		= imtcol::IDocumentIdFilter::CT_NONE;
	const int givenIn		= imtcol::IDocumentIdFilter::CT_IN;
	const int givenNotIn	= imtcol::IDocumentIdFilter::CT_NOT_IN;

	QTest::newRow("IN and IN") << QByteArrayList({alpha, beta}) << true << QByteArrayList({beta, gamma}) << givenIn << true << QByteArrayList({beta}) << true;
	QTest::newRow("IN and NOT IN") << QByteArrayList({alpha, beta}) << true << QByteArrayList({beta}) << givenNotIn << true << QByteArrayList({alpha}) << true;
	QTest::newRow("NOT IN and IN") << QByteArrayList({alpha}) << false << QByteArrayList({alpha, beta}) << givenIn << true << QByteArrayList({beta}) << true;
	QTest::newRow("NOT IN and NOT IN") << QByteArrayList({alpha}) << false << QByteArrayList({beta}) << givenNotIn << true << QByteArrayList({alpha, beta}) << false;
	QTest::newRow("Given filter without IDs") << QByteArrayList({alpha}) << true << QByteArrayList() << givenIn << true << QByteArrayList({alpha}) << true;
	QTest::newRow("Given filter without condition") << QByteArrayList({alpha}) << true << QByteArrayList({alpha}) << givenNone << true << QByteArrayList({alpha}) << true;
	QTest::newRow("IN and IN without common IDs") << QByteArrayList({alpha}) << true << QByteArrayList({beta}) << givenIn << false << QByteArrayList() << true;
	QTest::newRow("NOT IN of all given IDs") << QByteArrayList({alpha}) << false << QByteArrayList({alpha}) << givenIn << false << QByteArrayList() << true;
}


/**
	An older server applies only the DocumentIdFilter, so a given one is replaced by the IDs that both filters select.
	A given filter without condition selects all. A request whose filters select no ID is not sent.
*/
void CGqlObjectCollectionDelegateTest::GivenDocumentIdFilterIsJoinedTest()
{
	QFETCH(QByteArrayList, objectIds);
	QFETCH(bool, isObjectIn);
	QFETCH(QByteArrayList, givenIds);
	QFETCH(int, givenConditionType);
	QFETCH(bool, isSent);
	QFETCH(QByteArrayList, expectedIds);
	QFETCH(bool, isExpectedIn);

	CRemoteDelegateSetup setup;

	imtcol::CObjectIdFilter objectIdFilter;
	objectIdFilter.SetObjectIds(objectIds);
	objectIdFilter.SetConditionType(isObjectIn ? imtcol::IObjectIdFilter::CT_IN : imtcol::IObjectIdFilter::CT_NOT_IN);

	imtcol::CDocumentIdFilter givenFilter;
	givenFilter.SetDocumentIds(givenIds);
	givenFilter.SetConditionType(static_cast<imtcol::IDocumentIdFilter::ConditionType>(givenConditionType));

	iprm::CParamsSet params;
	params.SetEditableParameter(imtcol::IObjectIdFilter::PARAM_ID, &objectIdFilter);
	params.SetEditableParameter(QByteArrayLiteral("DocumentIdFilter"), &givenFilter);

	const std::unique_ptr<imtgql::IGqlRequest> requestPtr(setup.delegate.CreateGetElementListRequest(0, -1, &params));
	QCOMPARE(requestPtr != nullptr, isSent);
	if (!isSent){
		return;
	}

	QVERIFY(setup.representationPtr->isDocumentIdFilterSent);
	QCOMPARE(setup.representationPtr->documentIds, expectedIds);
	QCOMPARE(setup.representationPtr->isDocumentIdIn, isExpectedIn);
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

