// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QObject>
#include <QtTest/QtTest>

// ACF includes
#include <itest/CStandardTestExecutor.h>


/**
	Tests of the WebSocket part of CBeastServerComp on real sockets: the behavior the servlets and the clients know from
	imthttp::CWebSocketServerComp, and the life of the connections.
*/
class CBeastServerWebSocketTest: public QObject
{
	Q_OBJECT
private slots:
	void HttpAndWebSocketOnOnePortTest();
	void SubprotocolTest();
	void OriginTest();
	void SameSubscriptionIdOfTwoClientsTest();
	void StoppedSubscriptionIsReleasedTest();
	void QueryIsAnsweredOnceTest();
	void FailedQueryIsAnsweredTest();
	void ForwardedForTest();
	void MessagesKeepTheirOrderTest();
	void FailedServletKeepsConnectionTest();
	void TooBigMessageClosesConnectionTest();
	void CompressionTest_data();
	void CompressionTest();
	void MessagesAreCompressedTest();
	void CompressionOffTest();
	void TooBigCompressedMessageClosesConnectionTest();
	void ClientThatDoesNotReadIsDisconnectedTest();
	void SendBeforeWriteTest();
	void BigMessagesOfReadingClientTest();
	void MemoryOfWaitingMessagesTest_data();
	void MemoryOfWaitingMessagesTest();
	void ClientStatusTest();
	void SubscriptionsOfReturnedClientTest();
	void StatusOfManyClientsTest();
	void ConnectionsLimitTest();
	void InvalidLimitsTest();
	void FailureInMessageThreadTest();
	void ClientsLeaveWhileMessagesAreProcessedTest();
	void ServerIsDestroyedWithBusyClientsTest();
};


