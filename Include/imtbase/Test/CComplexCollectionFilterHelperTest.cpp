// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "CComplexCollectionFilterHelperTest.h"


// ACF includes
#include <itest/CStandardTestExecutor.h>

// ImtCore includes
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


I_ADD_TEST(CComplexCollectionFilterHelperTest);


