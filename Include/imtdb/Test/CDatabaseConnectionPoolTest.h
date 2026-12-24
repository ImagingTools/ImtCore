// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QObject>
#include <QtTest/QtTest>

// ACF includes
#include <itest/CStandardTestExecutor.h>


/**
	Tests of the connections that the threads share: the pool alone (on SQLite) and the engine that uses it.
*/
class CDatabaseConnectionPoolTest: public QObject
{
	Q_OBJECT
private slots:
	// The pool
	void ThreadKeepsItsConnectionDuringTheWork();
	void ConnectionIsReusedByAnotherThread();
	void NumberOfConnectionsIsLimited();
	void ThreadGetsAConnectionThatBecomesFree();
	void WaitingEndsAtTheTimeout();
	void MainThreadDoesNotWait();
	void IdleConnectionsAreClosed();
	void ForgottenTransactionIsRolledBack();
	void ConnectionWithFailedRollbackIsNotReused();

	// The engine
	void WorksOfManyThreadsShareTheConnections();
	void ThreadWithoutAWorkKeepsTheConnectionUntilItEnds();
	void TransactionOfAWorkUsesOneConnection();
	void WorkThatForgetsItsTransactionDoesNotHarmTheNextOne();
	void ConnectionWithFailedCancelIsNotReused();
	void CancelWithoutATransactionKeepsTheConnection();

	// The settings of the engine are changed while it works
	void TransactionStaysInItsDatabaseWhenSettingsChange();
	void OwnTransactionStaysInItsDatabaseWhenSettingsChange();
	void ThreadWithoutAWorkFollowsTheSettings();
	void FailedCancelAfterAChangeOfSettingsClosesThePreviousConnection();
};
