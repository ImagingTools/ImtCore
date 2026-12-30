// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QObject>
#include <QtTest/QtTest>

// ACF includes
#include <itest/CStandardTestExecutor.h>


/**
	Tests of the routes of CWebSocketServerComp to the subscriptions of its clients, on real sockets. The IDs of the subscriptions are
	chosen by the clients, so they can be the same.
*/
class CWebSocketServerSubscriptionTest: public QObject
{
	Q_OBJECT
private slots:
	void RequestIdIsNotChosenByClientTest();
	void SameSubscriptionIdOfTwoClientsTest_data();
	void SameSubscriptionIdOfTwoClientsTest();
	void SubscriptionIdOfAnotherClientIdTest();
	void ClientIdOfAnotherSubscriptionIdTest();
	void DisconnectedClientTest();
	void StoppedSubscriptionIsReleasedTest_data();
	void StoppedSubscriptionIsReleasedTest();
	void SubscribeAgainWithSameIdTest();
	void ClientsLeaveWhileMessagesAreProcessedTest();
};


