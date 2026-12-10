// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "CComplexCollectionFilterHelperTest.h"


// ACF includes
#include <itest/CStandardTestExecutor.h>

// ImtCore includes
#include <imtbase/CCollectionFilter.h>
#include <imtbase/CComplexCollectionFilter.h>
#include <imtbase/CComplexCollectionFilterHelper.h>


namespace
{


imtbase::IComplexCollectionFilter::FieldInfo CreateFieldInfo(const QByteArray& fieldId, int flags)
{
	imtbase::IComplexCollectionFilter::FieldInfo info(fieldId);
	info.metaInfo.flags = flags;

	return info;
}


} // namespace


// private slots

void CComplexCollectionFilterHelperTest::SetSortingOrderKeepsTextFilterTest()
{
	imtbase::CComplexCollectionFilter filter;
	filter.SetFields({CreateFieldInfo("name", imtbase::IComplexCollectionFilter::SO_TEXT_FILTER)});

	imtbase::CComplexCollectionFilterHelper::SetSortingOrder(filter, {"name"}, imtbase::IComplexCollectionFilter::SO_DESC);

	const imtbase::IComplexCollectionFilter::FieldInfo& info = filter.GetFields().first();
	QCOMPARE(info.metaInfo.flags, int(imtbase::IComplexCollectionFilter::SO_TEXT_FILTER | imtbase::IComplexCollectionFilter::SO_SORT));
	QCOMPARE(info.metaInfo.sortingOrder, imtbase::IComplexCollectionFilter::SO_DESC);
	QCOMPARE(imtbase::CComplexCollectionFilterHelper::GetSortingFieldIds(filter), QSet<QByteArray>({"name"}));
}


void CComplexCollectionFilterHelperTest::SetTextFilterKeepsSortingTest()
{
	imtbase::CComplexCollectionFilter filter;
	imtbase::IComplexCollectionFilter::FieldInfo sorted = CreateFieldInfo("name", imtbase::IComplexCollectionFilter::SO_SORT);
	sorted.metaInfo.sortingOrder = imtbase::IComplexCollectionFilter::SO_ASC;
	filter.SetFields({sorted});

	imtbase::CComplexCollectionFilterHelper::SetTextFilter(filter, {"name"}, QStringLiteral("abc"));

	const imtbase::IComplexCollectionFilter::FieldInfo& info = filter.GetFields().first();
	QCOMPARE(info.metaInfo.flags, int(imtbase::IComplexCollectionFilter::SO_TEXT_FILTER | imtbase::IComplexCollectionFilter::SO_SORT));
	QCOMPARE(filter.GetTextFilter(), QStringLiteral("abc"));
	QCOMPARE(imtbase::CComplexCollectionFilterHelper::GetSortingFieldIds(filter), QSet<QByteArray>({"name"}));
}


void CComplexCollectionFilterHelperTest::SetSortingOrderOfUnknownFieldTest()
{
	imtbase::CComplexCollectionFilter filter;
	filter.SetFields({CreateFieldInfo("name", imtbase::IComplexCollectionFilter::SO_TEXT_FILTER)});

	imtbase::CComplexCollectionFilterHelper::SetSortingOrder(filter, {"other"}, imtbase::IComplexCollectionFilter::SO_ASC);

	QCOMPARE(filter.GetFields().count(), 1);
	QCOMPARE(filter.GetFields().first().metaInfo.flags, int(imtbase::IComplexCollectionFilter::SO_TEXT_FILTER));
	QVERIFY(imtbase::CComplexCollectionFilterHelper::GetSortingFieldIds(filter).isEmpty());
}



void CComplexCollectionFilterHelperTest::AddCollectionFilterTest()
{
	imtbase::CCollectionFilter collectionFilter;
	collectionFilter.SetTextFilter(QStringLiteral("abc"));
	collectionFilter.SetFilteringInfoIds({"Name", "Description"});
	collectionFilter.SetSortingInfoIds({"Added"});
	collectionFilter.SetSortingOrder(imtbase::ICollectionFilter::SO_DESC);

	imtbase::CComplexCollectionFilter filter;
	imtbase::CComplexCollectionFilterHelper::AddCollectionFilter(filter, collectionFilter);

	const imtbase::IComplexCollectionFilter::Fields& fields = filter.GetFields();
	QCOMPARE(fields.count(), 3);
	QCOMPARE(fields[0].id, QByteArrayLiteral("Name"));
	QCOMPARE(fields[0].metaInfo.flags, int(imtbase::IComplexCollectionFilter::SO_TEXT_FILTER));
	QCOMPARE(fields[1].id, QByteArrayLiteral("Description"));
	QCOMPARE(fields[1].metaInfo.flags, int(imtbase::IComplexCollectionFilter::SO_TEXT_FILTER));
	QCOMPARE(fields[2].id, QByteArrayLiteral("Added"));
	QCOMPARE(fields[2].metaInfo.flags, int(imtbase::IComplexCollectionFilter::SO_SORT));
	QCOMPARE(fields[2].metaInfo.sortingOrder, imtbase::IComplexCollectionFilter::SO_DESC);
	QCOMPARE(filter.GetTextFilter(), QStringLiteral("abc"));
}


void CComplexCollectionFilterHelperTest::AddCollectionFilterKeepsFieldsTest()
{
	imtbase::CComplexCollectionFilter filter;
	filter.SetFields({CreateFieldInfo("Name", imtbase::IComplexCollectionFilter::SO_TEXT_FILTER)});

	imtbase::CCollectionFilter collectionFilter;
	collectionFilter.SetSortingInfoIds({"Name"});
	collectionFilter.SetSortingOrder(imtbase::ICollectionFilter::SO_ASC);

	imtbase::CComplexCollectionFilterHelper::AddCollectionFilter(filter, collectionFilter);

	QCOMPARE(filter.GetFields().count(), 1);
	const imtbase::IComplexCollectionFilter::FieldInfo& info = filter.GetFields().first();
	QCOMPARE(info.metaInfo.flags, int(imtbase::IComplexCollectionFilter::SO_TEXT_FILTER | imtbase::IComplexCollectionFilter::SO_SORT));
	QCOMPARE(info.metaInfo.sortingOrder, imtbase::IComplexCollectionFilter::SO_ASC);
}


void CComplexCollectionFilterHelperTest::AddCollectionFilterWithoutTextFieldsTest()
{
	imtbase::CComplexCollectionFilter filter;
	filter.SetTextFilter(QStringLiteral("kept"));

	imtbase::CCollectionFilter collectionFilter;
	collectionFilter.SetTextFilter(QStringLiteral("abc"));

	imtbase::CComplexCollectionFilterHelper::AddCollectionFilter(filter, collectionFilter);

	QVERIFY(filter.GetFields().isEmpty());
	QCOMPARE(filter.GetTextFilter(), QStringLiteral("kept"));
}


I_ADD_TEST(CComplexCollectionFilterHelperTest);


