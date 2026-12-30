// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "CCollectionListAccessFilterTest.h"


// ACF includes
#include <icomp/CComponentBase.h>
#include <icomp/TSimComponentWrap.h>
#include <iprm/TParamsPtr.h>
#include <itest/CStandardTestExecutor.h>

// ImtCore includes
#include <imtauth/ITenantFilterParam.h>
#include <imtbase/CObjectCollection.h>
#include <imtgql/CGqlContext.h>
#include <imtgql/CGqlRequest.h>
#include <imtservergql/CObjectCollectionControllerCompBase.h>


namespace
{


// The organization filter of a selection
struct CSelection
{
	int count = 0;
	bool hasTenantFilter = false;
	QByteArray tenantId;

	void Record(const iprm::IParamsSet* selectionParamsPtr)
	{
		++count;
		hasTenantFilter = false;
		tenantId.clear();

		if (selectionParamsPtr != nullptr){
			iprm::TParamsPtr<imtauth::ITenantFilterParam> tenantFilterPtr(selectionParamsPtr, QByteArrayLiteral("TenantFilter"), false);
			if (tenantFilterPtr.IsValid()){
				hasTenantFilter = true;
				tenantId = tenantFilterPtr->GetTenantId();
			}
		}
	}
};


// A collection that remembers the selections of a list and of a count apart: the iterator counts unfiltered by itself
class CRecordingCollectionComp: public icomp::CComponentBase, public imtbase::CObjectCollection
{
public:
	typedef icomp::CComponentBase BaseClass;
	I_BEGIN_COMPONENT(CRecordingCollectionComp)
		I_REGISTER_INTERFACE(imtbase::IObjectCollection);
	I_END_COMPONENT

	mutable CSelection listSelection;
	mutable CSelection countSelection;
	mutable int listOffset = 0;
	mutable int listCount = -1;

	imtbase::IObjectCollectionIterator* CreateObjectCollectionIterator(
				const QByteArray& objectId,
				int offset,
				int count,
				const iprm::IParamsSet* selectionParamsPtr) const override
	{
		listSelection.Record(selectionParamsPtr);
		listOffset = offset;
		listCount = count;

		return imtbase::CObjectCollection::CreateObjectCollectionIterator(objectId, offset, count, selectionParamsPtr);
	}

	int GetElementsCount(const iprm::IParamsSet* selectionParamsPtr, ilog::IMessageConsumer* logPtr) const override
	{
		if (selectionParamsPtr != nullptr){
			countSelection.Record(selectionParamsPtr);
		}

		return imtbase::CObjectCollection::GetElementsCount(selectionParamsPtr, logPtr);
	}
};


class CListControllerComp: public imtservergql::CObjectCollectionControllerCompBase
{
public:
	typedef imtservergql::CObjectCollectionControllerCompBase BaseClass;
	I_BEGIN_COMPONENT(CListControllerComp)
	I_END_COMPONENT

	using BaseClass::GetObjectListFromRequest;
	using BaseClass::GetElementsCount;
	using BaseClass::GetAccessSettingErrors;
};


struct CFixture
{
	icomp::TSimSharedComponentPtr<CRecordingCollectionComp> collection;
	icomp::TSimSharedComponentPtr<CListControllerComp> controller;

	CFixture()
	{
		collection->InitComponent();

		controller->SetIdAttr("CollectionId", QByteArrayLiteral("Accounts"));
		controller->SetBoolAttr("TenantFilterEnabled", true);
		controller->SetRef("ObjectCollection", collection);
		controller->InitComponent();
	}
};


// The request of a member of the organization A
bool CreateRequest(const QByteArray& query, imtgql::CGqlRequest& request)
{
	qsizetype errorPosition = -1;
	// The body of an HTTP request
	if (!request.ParseQuery(QByteArrayLiteral("{\"query\": \"") + query + QByteArrayLiteral("\"}"), errorPosition)){
		return false;
	}

	imtgql::IGqlContextUniquePtr contextPtr(new imtgql::CGqlContext);
	contextPtr->SetUserId(QByteArrayLiteral("carol"));
	contextPtr->SetTenantId(QByteArrayLiteral("A"));
	request.SetGqlContext(imtgql::IGqlContextSharedPtr::CreateFromUnique(std::move(contextPtr)));

	return true;
}


} // namespace


// private slots

void CCollectionListAccessFilterTest::ListGetsTheTenantFilterTest_data()
{
	QTest::addColumn<QByteArray>("query");
	QTest::addColumn<int>("offset");
	QTest::addColumn<int>("count");

	QTest::newRow("view parameters") << QByteArrayLiteral("query AccountsList { AccountsList(input: { viewParams: { offset: 0, count: 100 } }) { items { id } } }") << 0 << 100;
	QTest::newRow("selection parameters") << QByteArrayLiteral("query AccountsList { AccountsList(input: { selectionParams: { } }) { items { id } } }") << 0 << -1;
	QTest::newRow("empty input") << QByteArrayLiteral("query AccountsList { AccountsList(input: { }) { items { id } } }") << 0 << -1;
	QTest::newRow("no input") << QByteArrayLiteral("query AccountsList { AccountsList { items { id } } }") << 0 << -1;
	QTest::newRow("pagination") << QByteArrayLiteral("query AccountsList { AccountsList(input: { offset: 2, count: 5 }) { items { id } } }") << 2 << 5;
	QTest::newRow("pagination and selection") << QByteArrayLiteral("query AccountsList { AccountsList(input: { offset: 2, count: 5, selectionParams: { } }) { items { id } } }") << 2 << 5;
	QTest::newRow("offset only") << QByteArrayLiteral("query AccountsList { AccountsList(input: { offset: 2 }) { items { id } } }") << 2 << -1;
	QTest::newRow("count only") << QByteArrayLiteral("query AccountsList { AccountsList(input: { count: 5 }) { items { id } } }") << 0 << 5;
}


void CCollectionListAccessFilterTest::ListGetsTheTenantFilterTest()
{
	QFETCH(QByteArray, query);
	QFETCH(int, offset);
	QFETCH(int, count);

	CFixture fixture;

	imtgql::CGqlRequest request;
	QVERIFY(CreateRequest(query, request));

	QString errorMessage;
	fixture.controller->GetObjectListFromRequest(request, errorMessage);

	QCOMPARE(fixture.collection->listSelection.count, 1);
	QVERIFY(fixture.collection->listSelection.hasTenantFilter);
	QCOMPARE(fixture.collection->listSelection.tenantId, QByteArrayLiteral("A"));
	QCOMPARE(fixture.collection->listOffset, offset);
	QCOMPARE(fixture.collection->listCount, count);
}


void CCollectionListAccessFilterTest::CountGetsTheTenantFilterTest_data()
{
	QTest::addColumn<QByteArray>("query");

	QTest::newRow("view parameters") << QByteArrayLiteral("query AccountsCount { AccountsCount(input: { viewParams: { offset: 0, count: 100 } }) { itemsCount } }");
	QTest::newRow("selection parameters") << QByteArrayLiteral("query AccountsCount { AccountsCount(input: { selectionParams: { } }) { itemsCount } }");
	QTest::newRow("empty input") << QByteArrayLiteral("query AccountsCount { AccountsCount(input: { }) { itemsCount } }");
}


void CCollectionListAccessFilterTest::CountGetsTheTenantFilterTest()
{
	QFETCH(QByteArray, query);

	CFixture fixture;

	imtgql::CGqlRequest request;
	QVERIFY(CreateRequest(query, request));

	QString errorMessage;
	fixture.controller->GetElementsCount(request, errorMessage);

	QCOMPARE(fixture.collection->countSelection.count, 1);
	QVERIFY(fixture.collection->countSelection.hasTenantFilter);
	QCOMPARE(fixture.collection->countSelection.tenantId, QByteArrayLiteral("A"));
}


void CCollectionListAccessFilterTest::AccessSettingsThatContradictAreReportedTest_data()
{
	QTest::addColumn<bool>("isTenantFilterEnabled");
	QTest::addColumn<QByteArrayList>("references");
	QTest::addColumn<QStringList>("problems");

	const QByteArray shares = QByteArrayLiteral("DocumentShareManager");
	const QByteArray journal = QByteArrayLiteral("ContractDocumentJournal");
	const QByteArray transfer = QByteArrayLiteral("DocumentTenantTransfer");
	const QByteArray access = QByteArrayLiteral("SpaceAccessProvider");
	const QString openLists = QStringLiteral("TenantFilterEnabled is off");

	QTest::newRow("common collection") << false << QByteArrayList() << QStringList();
	QTest::newRow("documents of organizations") << true << QByteArrayList() << QStringList();
	QTest::newRow("everything") << true << QByteArrayList({shares, journal, transfer, access}) << QStringList();
	QTest::newRow("transfer without shares") << true << QByteArrayList({transfer, access}) << QStringList();
	QTest::newRow("shares, open lists") << false << QByteArrayList({shares}) << QStringList({openLists});
	QTest::newRow("transfer, open lists") << false << QByteArrayList({transfer, access}) << QStringList({openLists});
	QTest::newRow("journal alone") << true << QByteArrayList({journal}) << QStringList({QStringLiteral("without DocumentShareManager")});
	QTest::newRow("transfer alone") << true << QByteArrayList({transfer}) << QStringList({QStringLiteral("without SpaceAccessProvider")});
	QTest::newRow("access alone") << true << QByteArrayList({access}) << QStringList({QStringLiteral("without DocumentTenantTransfer")});
}


void CCollectionListAccessFilterTest::AccessSettingsThatContradictAreReportedTest()
{
	QFETCH(bool, isTenantFilterEnabled);
	QFETCH(QByteArrayList, references);
	QFETCH(QStringList, problems);

	icomp::TSimSharedComponentPtr<CRecordingCollectionComp> collection;
	collection->InitComponent();

	icomp::TSimSharedComponentPtr<CListControllerComp> controller;
	controller->SetIdAttr("CollectionId", QByteArrayLiteral("Accounts"));
	controller->SetBoolAttr("TenantFilterEnabled", isTenantFilterEnabled);
	controller->SetRef("ObjectCollection", collection);
	for (const QByteArray& reference : std::as_const(references)){
		// Only that it is set counts, not what it refers to
		controller->SetRef(reference, collection);
	}
	controller->InitComponent();

	const QStringList errors = controller->GetAccessSettingErrors();
	QCOMPARE(errors.size(), problems.size());
	for (int i = 0; i < problems.size(); ++i){
		QVERIFY2(errors[i].contains(problems[i]), qPrintable(errors[i]));
		QVERIFY2(errors[i].contains(QStringLiteral("'Accounts'")), qPrintable(errors[i]));
	}
}


I_ADD_TEST(CCollectionListAccessFilterTest);


