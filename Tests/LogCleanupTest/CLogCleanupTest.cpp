// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "CLogCleanupTest.h"


// ACF includes
#include <itest/CStandardTestExecutor.h>

// ImtCore includes
#include <imtdb/CLogCleanupComp.h>


namespace
{

const qint64 MIN_COUNT = 1000;
const qint64 MAX_COUNT = 100000;

} // anonymous namespace


void CLogCleanupTest::testNothingRemovedWithinLimits()
{
	QCOMPARE(imtdb::CLogCleanupComp::GetRemoveCount(50000, 0, MIN_COUNT, MAX_COUNT), qint64(0));
	QCOMPARE(imtdb::CLogCleanupComp::GetRemoveCount(MAX_COUNT, 0, MIN_COUNT, MAX_COUNT), qint64(0));
	QCOMPARE(imtdb::CLogCleanupComp::GetRemoveCount(0, 0, MIN_COUNT, MAX_COUNT), qint64(0));
}


void CLogCleanupTest::testRemovedDownToMaxCount()
{
	QCOMPARE(imtdb::CLogCleanupComp::GetRemoveCount(648956, 0, MIN_COUNT, MAX_COUNT), qint64(548956));
}


void CLogCleanupTest::testExpiredRecordsRemoved()
{
	QCOMPARE(imtdb::CLogCleanupComp::GetRemoveCount(50000, 20000, MIN_COUNT, MAX_COUNT), qint64(20000));
}


void CLogCleanupTest::testMinCountIsKept()
{
	// All records expired: the newest MIN_COUNT stay
	QCOMPARE(imtdb::CLogCleanupComp::GetRemoveCount(5000, 5000, MIN_COUNT, MAX_COUNT), qint64(4000));

	// Not more records than the minimum: nothing goes, even expired ones
	QCOMPARE(imtdb::CLogCleanupComp::GetRemoveCount(MIN_COUNT, MIN_COUNT, MIN_COUNT, MAX_COUNT), qint64(0));

	// A maximum below the minimum does not remove the minimum
	QCOMPARE(imtdb::CLogCleanupComp::GetRemoveCount(3000, 0, 2000, 500), qint64(1000));
}


void CLogCleanupTest::testLargerRuleWins()
{
	QCOMPARE(imtdb::CLogCleanupComp::GetRemoveCount(150000, 10000, MIN_COUNT, MAX_COUNT), qint64(50000));
	QCOMPARE(imtdb::CLogCleanupComp::GetRemoveCount(150000, 120000, MIN_COUNT, MAX_COUNT), qint64(120000));
}


I_ADD_TEST(CLogCleanupTest);


