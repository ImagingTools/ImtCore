// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "CComplexCollectionFilterConverterTest.h"


// STL includes
#include <atomic>
#include <thread>
#include <vector>

// ACF includes
#include <itest/CStandardTestExecutor.h>

// ImtCore includes
#include <imtbase/CComplexCollectionFilter.h>
#include <imtdb/CComplexCollectionFilterConverter.h>


namespace
{


QString CreateTextCondition(int operation, int sqlContext)
{
	imtbase::CComplexCollectionFilter filter;
	filter.AddFieldFilter(imtbase::IComplexCollectionFilter::FieldFilter(
				QByteArrayLiteral("Name"),
				QStringLiteral("abc"),
				imtbase::IComplexCollectionFilter::FieldOperation(operation)));

	return imtdb::CComplexCollectionFilterConverter::CreateSqlFilterQuery(
				filter,
				imtdb::CComplexCollectionFilterConverter::SqlContext(sqlContext));
}


} // namespace


// private slots

void CComplexCollectionFilterConverterTest::TextConditionTest_data()
{
	QTest::addColumn<int>("operation");
	QTest::addColumn<int>("sqlContext");
	QTest::addColumn<QString>("condition");

	const int contains = imtbase::IComplexCollectionFilter::FO_CONTAINS;
	const int startsWith = imtbase::IComplexCollectionFilter::FO_STARTS_WITH;
	const int equal = imtbase::IComplexCollectionFilter::FO_EQUAL;
	const int general = imtdb::CComplexCollectionFilterConverter::SC_GENERAL;
	const int postgres = imtdb::CComplexCollectionFilterConverter::SC_POSTGRES;
	const int duckDb = imtdb::CComplexCollectionFilterConverter::SC_DUCKDB;

	// The databases take turns: the operator of one must not stay for the next
	QTest::newRow("contains, PostgreSQL") << contains << postgres << QStringLiteral(R"(("Name")::text ILIKE '%abc%')");
	QTest::newRow("contains, general") << contains << general << QStringLiteral(R"("Name" LIKE '%abc%')");
	QTest::newRow("contains, DuckDB") << contains << duckDb << QStringLiteral(R"(("Name") ILIKE '%abc%')");
	QTest::newRow("starts with, general") << startsWith << general << QStringLiteral(R"("Name" LIKE 'abc%')");
	QTest::newRow("starts with, PostgreSQL") << startsWith << postgres << QStringLiteral(R"(("Name")::text ILIKE 'abc%')");
	QTest::newRow("equal, PostgreSQL") << equal << postgres << QStringLiteral(R"(("Name") = 'abc')");
	QTest::newRow("equal, general") << equal << general << QStringLiteral(R"("Name" = 'abc')");
}


void CComplexCollectionFilterConverterTest::TextConditionTest()
{
	QFETCH(int, operation);
	QFETCH(int, sqlContext);
	QFETCH(QString, condition);

	QCOMPARE(CreateTextCondition(operation, sqlContext), condition);
}


void CComplexCollectionFilterConverterTest::TextConditionInSeveralThreadsTest()
{
	const int threadCount = 8;
	const int conditionCount = 5000;

	std::atomic<int> wrongCount(0);
	std::vector<std::thread> threads;
	for (int threadIndex = 0; threadIndex < threadCount; ++threadIndex){
		threads.emplace_back([&wrongCount](){
			for (int index = 0; index < conditionCount; ++index){
				const QString condition = CreateTextCondition(
							imtbase::IComplexCollectionFilter::FO_CONTAINS,
							imtdb::CComplexCollectionFilterConverter::SC_POSTGRES);
				if (condition != QStringLiteral(R"(("Name")::text ILIKE '%abc%')")){
					++wrongCount;
				}
			}
		});
	}

	for (std::thread& thread : threads){
		thread.join();
	}

	QCOMPARE(wrongCount.load(), 0);
}


I_ADD_TEST(CComplexCollectionFilterConverterTest);


