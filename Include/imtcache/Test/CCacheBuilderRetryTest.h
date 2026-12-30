// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QObject>
#include <QtTest/QtTest>

// ACF includes
#include <icomp/TSimComponentWrap.h>

// ImtCore includes
#include <imtcache/CCacheBuilderComp.h>
#include <imtcache/Test/CSimCacheBuilderComps.h>


/**
	Tests of the retry of a failed update of CCacheBuilderComp: one single-shot timer asks for the update again, a failed
	full rebuild is asked for as a full rebuild, and a success or the end of the component stops the retry.
	The table builder fails as many times as the test says. The retry interval is one second.
*/
class CCacheBuilderRetryTest: public QObject
{
	Q_OBJECT

private slots:
	void init();
	void cleanup();

	void FailedIncrementalUpdateIsRetriedUntilSuccessTest();
	void FailedFullRebuildIsRetriedAsFullRebuildTest();
	void PendingUpdateAfterFailedFullRebuildIsFullRebuildTest();
	void RequestWhileFullRetryIsWaitingIsFullRebuildTest();
	void SynchronousUpdateWhileFullRetryIsWaitingIsFullRebuildTest();
	void RepeatedFailuresKeepOneRetryTimerTest();
	void SuccessfulUpdateStopsRetryTest();
	void RetryTimerIsStoppedWithComponentTest();
	void ZeroRetryIntervalDisablesRetryTest();

private:
	/**
		Creates the cache builder over the table builder, with \a retryIntervalSec as the retry interval.
	*/
	void CreateCacheBuilder(int retryIntervalSec);

	/**
		Runs one successful update that fills the table, so the next incremental update applies changes on top of it.
	*/
	void SeedTable();

	/**
		Waits until the update that is running is finished, and the timers of its result are set.
	*/
	void WaitForIdle();

private:
	icomp::TSimSharedComponentPtr<CSimConnectionProviderComp> m_providerPtr;
	icomp::TSimSharedComponentPtr<CSimTableBuilderComp> m_tableBuilderPtr;
	icomp::TSimSharedComponentPtr<imtcache::CCacheBuilderComp> m_cacheBuilderPtr;
};

