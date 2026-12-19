// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once

// Qt includes
#include <QtCore/QObject>
#include <QtTest/QtTest>


/**
	Test of imtdb::CLogCleanupComp::GetRemoveCount: how many of the oldest log records a check removes.
*/
class CLogCleanupTest: public QObject
{
	Q_OBJECT

private slots:
	void testNothingRemovedWithinLimits();
	void testRemovedDownToMaxCount();
	void testExpiredRecordsRemoved();
	void testMinCountIsKept();
	void testLargerRuleWins();
};


