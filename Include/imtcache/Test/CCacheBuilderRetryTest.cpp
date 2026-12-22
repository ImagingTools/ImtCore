// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtcache/Test/CCacheBuilderRetryTest.h>


// Qt includes
#include <QtCore/QList>

// ACF includes
#include <itest/CStandardTestExecutor.h>


/**
	The least time between two calls of the table builder that a retry interval of one second allows, with a margin for the
	timer to fire early.
*/
constexpr qint64 s_minRetryGapMs	= 900;
constexpr int s_waitTimeoutMs		= 8000;
constexpr int s_quietTimeMs			= 1600;


// private slots

void CCacheBuilderRetryTest::init()
{
	m_providerPtr.reset(new icomp::TSimComponentWrap<CSimConnectionProviderComp>);
	m_tableBuilderPtr.reset(new icomp::TSimComponentWrap<CSimTableBuilderComp>);

	m_providerPtr->InitComponent();
	m_tableBuilderPtr->InitComponent();
}


void CCacheBuilderRetryTest::cleanup()
{
	m_cacheBuilderPtr.reset();
	m_tableBuilderPtr.reset();
	m_providerPtr.reset();
}


void CCacheBuilderRetryTest::FailedIncrementalUpdateIsRetriedUntilSuccessTest()
{
	CreateCacheBuilder(1);
	SeedTable();

	m_tableBuilderPtr->failuresLeft = 2;
	m_cacheBuilderPtr->RequestUpdate(imtcache::ICacheUpdateController::UM_INCREMENTAL);

	QTRY_COMPARE_WITH_TIMEOUT(m_tableBuilderPtr->applyCount.load(), 3, s_waitTimeoutMs);
	WaitForIdle();

	/**
		Every retry is an incremental update, not a rebuild, and one interval apart.
	*/
	QCOMPARE(m_tableBuilderPtr->rebuildCount.load(), 1);

	const QList<qint64> callTimes = m_tableBuilderPtr->GetCallTimes();
	QCOMPARE(callTimes.count(), 4);
	QVERIFY(callTimes[2] - callTimes[1] >= s_minRetryGapMs);
	QVERIFY(callTimes[3] - callTimes[2] >= s_minRetryGapMs);

	/**
		The success has stopped the retry.
	*/
	QTest::qWait(s_quietTimeMs);
	QCOMPARE(m_tableBuilderPtr->applyCount.load(), 3);
	QCOMPARE(m_tableBuilderPtr->rebuildCount.load(), 1);
}


void CCacheBuilderRetryTest::FailedFullRebuildIsRetriedAsFullRebuildTest()
{
	CreateCacheBuilder(1);
	SeedTable();

	m_tableBuilderPtr->failuresLeft = 1;
	m_cacheBuilderPtr->RequestUpdate(imtcache::ICacheUpdateController::UM_FULL);

	QTRY_COMPARE_WITH_TIMEOUT(m_tableBuilderPtr->rebuildCount.load(), 3, s_waitTimeoutMs);
	WaitForIdle();

	QCOMPARE(m_tableBuilderPtr->applyCount.load(), 0);

	/**
		The retry as a full rebuild ends with the success: the next update is incremental again.
	*/
	m_cacheBuilderPtr->RequestUpdate(imtcache::ICacheUpdateController::UM_INCREMENTAL);
	QTRY_COMPARE_WITH_TIMEOUT(m_tableBuilderPtr->applyCount.load(), 1, s_waitTimeoutMs);
	WaitForIdle();

	QCOMPARE(m_tableBuilderPtr->rebuildCount.load(), 3);
}


void CCacheBuilderRetryTest::PendingUpdateAfterFailedFullRebuildIsFullRebuildTest()
{
	CreateCacheBuilder(1);
	SeedTable();

	m_tableBuilderPtr->failuresLeft = 1;
	m_tableBuilderPtr->runDelayMs = 300;
	m_cacheBuilderPtr->RequestUpdate(imtcache::ICacheUpdateController::UM_FULL);
	m_cacheBuilderPtr->RequestUpdate(imtcache::ICacheUpdateController::UM_INCREMENTAL);

	/**
		The incremental update asked for while the full rebuild was running does not run over the tables it left
		half built: it runs as a full rebuild.
	*/
	QTRY_COMPARE_WITH_TIMEOUT(m_tableBuilderPtr->rebuildCount.load(), 3, s_waitTimeoutMs);
	WaitForIdle();

	QCOMPARE(m_tableBuilderPtr->applyCount.load(), 0);
}


void CCacheBuilderRetryTest::RequestWhileFullRetryIsWaitingIsFullRebuildTest()
{
	CreateCacheBuilder(5);
	SeedTable();

	m_tableBuilderPtr->failuresLeft = 1;
	m_cacheBuilderPtr->RequestUpdate(imtcache::ICacheUpdateController::UM_FULL);

	QTRY_COMPARE_WITH_TIMEOUT(m_tableBuilderPtr->rebuildCount.load(), 2, s_waitTimeoutMs);
	WaitForIdle();

	/**
		The retry timer has not fired yet: the incremental update asked for now runs as the full rebuild that is due.
	*/
	m_cacheBuilderPtr->RequestUpdate(imtcache::ICacheUpdateController::UM_INCREMENTAL);

	QTRY_COMPARE_WITH_TIMEOUT(m_tableBuilderPtr->rebuildCount.load(), 3, s_waitTimeoutMs);
	WaitForIdle();

	QCOMPARE(m_tableBuilderPtr->applyCount.load(), 0);
}


void CCacheBuilderRetryTest::SynchronousUpdateWhileFullRetryIsWaitingIsFullRebuildTest()
{
	CreateCacheBuilder(5);
	SeedTable();

	m_tableBuilderPtr->failuresLeft = 1;
	m_cacheBuilderPtr->RequestUpdate(imtcache::ICacheUpdateController::UM_FULL);

	QTRY_COMPARE_WITH_TIMEOUT(m_tableBuilderPtr->rebuildCount.load(), 2, s_waitTimeoutMs);
	WaitForIdle();

	/**
		The synchronous update shares the retry state of the requested ones: it runs as the full rebuild that is due,
		and its success ends the retry.
	*/
	const imtcache::ICacheUpdateController::UpdateResult result = m_cacheBuilderPtr->Update(imtcache::ICacheUpdateController::UM_INCREMENTAL);
	QVERIFY(result.isOk);
	QVERIFY(result.wasFullRebuild);
	QCOMPARE(m_tableBuilderPtr->rebuildCount.load(), 3);
	QCOMPARE(m_tableBuilderPtr->applyCount.load(), 0);

	const imtcache::ICacheUpdateController::UpdateResult nextResult = m_cacheBuilderPtr->Update(imtcache::ICacheUpdateController::UM_INCREMENTAL);
	QVERIFY(nextResult.isOk);
	QCOMPARE(m_tableBuilderPtr->applyCount.load(), 1);
}


void CCacheBuilderRetryTest::RepeatedFailuresKeepOneRetryTimerTest()
{
	CreateCacheBuilder(1);
	SeedTable();

	m_tableBuilderPtr->failuresLeft = 1000;

	m_cacheBuilderPtr->RequestUpdate(imtcache::ICacheUpdateController::UM_INCREMENTAL);
	QTRY_COMPARE_WITH_TIMEOUT(m_tableBuilderPtr->applyCount.load(), 1, s_waitTimeoutMs);
	WaitForIdle();

	/**
		A second failure half an interval after the first one must restart the timer, not start another one.
	*/
	QTest::qWait(500);
	m_cacheBuilderPtr->RequestUpdate(imtcache::ICacheUpdateController::UM_INCREMENTAL);
	QTRY_COMPARE_WITH_TIMEOUT(m_tableBuilderPtr->applyCount.load(), 2, s_waitTimeoutMs);
	WaitForIdle();

	QTest::qWait(3200);

	const QList<qint64> callTimes = m_tableBuilderPtr->GetCallTimes();

	// The call of the seed, the two requested ones and what the retry has made of them
	const int retryCount = callTimes.count() - 3;
	QVERIFY2(retryCount >= 2 && retryCount <= 3, qPrintable(QStringLiteral("Retries: %1").arg(retryCount)));

	for (int i = 3; i < callTimes.count(); ++i){
		QVERIFY2(callTimes[i] - callTimes[i - 1] >= s_minRetryGapMs, qPrintable(QStringLiteral("Call %1 follows the previous one too soon").arg(i)));
	}
}


void CCacheBuilderRetryTest::SuccessfulUpdateStopsRetryTest()
{
	CreateCacheBuilder(1);
	SeedTable();

	m_tableBuilderPtr->failuresLeft = 1;
	m_cacheBuilderPtr->RequestUpdate(imtcache::ICacheUpdateController::UM_INCREMENTAL);
	QTRY_COMPARE_WITH_TIMEOUT(m_tableBuilderPtr->applyCount.load(), 1, s_waitTimeoutMs);
	WaitForIdle();

	/**
		The update that succeeds before the retry timer fires stops the timer.
	*/
	m_cacheBuilderPtr->RequestUpdate(imtcache::ICacheUpdateController::UM_INCREMENTAL);
	QTRY_COMPARE_WITH_TIMEOUT(m_tableBuilderPtr->applyCount.load(), 2, s_waitTimeoutMs);
	WaitForIdle();

	QTest::qWait(s_quietTimeMs);

	QCOMPARE(m_tableBuilderPtr->applyCount.load(), 2);
	QCOMPARE(m_tableBuilderPtr->rebuildCount.load(), 1);
}


void CCacheBuilderRetryTest::RetryTimerIsStoppedWithComponentTest()
{
	CreateCacheBuilder(1);
	SeedTable();

	m_tableBuilderPtr->failuresLeft = 1000;
	m_cacheBuilderPtr->RequestUpdate(imtcache::ICacheUpdateController::UM_INCREMENTAL);
	QTRY_COMPARE_WITH_TIMEOUT(m_tableBuilderPtr->applyCount.load(), 1, s_waitTimeoutMs);
	WaitForIdle();

	m_cacheBuilderPtr.reset();

	QTest::qWait(s_quietTimeMs);

	QCOMPARE(m_tableBuilderPtr->applyCount.load(), 1);
}


void CCacheBuilderRetryTest::ZeroRetryIntervalDisablesRetryTest()
{
	CreateCacheBuilder(0);
	SeedTable();

	m_tableBuilderPtr->failuresLeft = 1;
	m_cacheBuilderPtr->RequestUpdate(imtcache::ICacheUpdateController::UM_INCREMENTAL);
	QTRY_COMPARE_WITH_TIMEOUT(m_tableBuilderPtr->applyCount.load(), 1, s_waitTimeoutMs);
	WaitForIdle();

	QTest::qWait(s_quietTimeMs);

	QCOMPARE(m_tableBuilderPtr->applyCount.load(), 1);
}


// private methods

void CCacheBuilderRetryTest::CreateCacheBuilder(int retryIntervalSec)
{
	m_cacheBuilderPtr.reset(new icomp::TSimComponentWrap<imtcache::CCacheBuilderComp>);

	m_cacheBuilderPtr->SetRef("CacheConnectionProvider", m_providerPtr);
	m_cacheBuilderPtr->InsertMultiRef("TableBuilders", m_tableBuilderPtr);
	m_cacheBuilderPtr->SetBoolAttr("BuildOnStartup", false);
	m_cacheBuilderPtr->SetIntAttr("UpdateIntervalSec", 0);
	m_cacheBuilderPtr->SetIntAttr("RetryIntervalSec", retryIntervalSec);
	m_cacheBuilderPtr->InitComponent();
}


void CCacheBuilderRetryTest::SeedTable()
{
	QVERIFY(m_providerPtr->IsValid());

	m_cacheBuilderPtr->RequestUpdate(imtcache::ICacheUpdateController::UM_INCREMENTAL);
	QTRY_COMPARE_WITH_TIMEOUT(m_tableBuilderPtr->rebuildCount.load(), 1, s_waitTimeoutMs);
	WaitForIdle();

	QCOMPARE(m_tableBuilderPtr->applyCount.load(), 0);
}


void CCacheBuilderRetryTest::WaitForIdle()
{
	QTRY_VERIFY_WITH_TIMEOUT(!m_cacheBuilderPtr->IsUpdateRunning(), s_waitTimeoutMs);
}


I_ADD_TEST(CCacheBuilderRetryTest);

