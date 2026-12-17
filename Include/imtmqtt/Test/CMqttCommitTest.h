// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once
#include <QtCore/QObject>
#include <QtTest/QtTest>
#include <itest/CStandardTestExecutor.h>

// Commit sequencer of the broker: database writes outside the registry lock, group commit, commit visibility.
class CMqttCommitTest: public QObject
{
	Q_OBJECT
private slots:
	void SequencerGroupCommit();
	void SequencerFailureIsSticky();
	void SequencerEmptyTicket();
	void SequencerIncomingEventResult();
	void SessionWaitsForCommit();
	void BrokerCommitsOutsideRegistryLock();
	void PostgresGroupCommit();
};
