// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


#include <QtTest/QtTest>


class CFileSystemPublisherTest: public QObject
{
	Q_OBJECT

private slots:
	void SubscriptionWatchesItsFolderTest();
	void ChangeReachesItsSubscriberOnlyTest();
	void ChangeDuringTheWatchIsSentTest();
	void RefusedWatchRefusesTheSubscriptionTest();
	void RefusedSubscriptionStartsNoWatchTest();
	void RepeatedSubscriptionIdIsRefusedTest();
	void UnsubscribingEndsTheWatchTest();
	void DroppedConnectionEndsTheWatchTest();
};
