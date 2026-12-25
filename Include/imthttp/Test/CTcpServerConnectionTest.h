// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QObject>
#include <QtTest/QtTest>

// ACF includes
#include <itest/CStandardTestExecutor.h>


/**
	Tests of the connections of the server on the real components (CTcpServerComp, CHttpProtocolEngineComp) and real sockets:
	the limit of the read buffer while a request is handled (CSocket) and the connections that wait until another one is closed (CMultiThreadServer).
*/
class CTcpServerConnectionTest: public QObject
{
	Q_OBJECT
private slots:
	// The data of the next request must not pile up in the memory of the server while the current request is handled
	void ReadBufferIsLimitedWhileRequestIsHandledTest();
	void NextRequestIsReceivedAfterResponseTest();

	// After the response the socket is read together with the parsing of the request: the data do not pile up in the read buffer
	void SocketIsReadAsFastAsBodyIsReceivedTest();

	// The pipelined requests must not pile up their responses in the memory while a slow client does not read the previous one
	void PipelinedRequestsWaitForResponseToBeDeliveredTest();

	// More connections than the server serves at once: the connections wait in the queue and are served one after another
	void QueuedConnectionsAreServedTest();
	void ConnectionsAboveTheLimitAreNotAcceptedTest();

	// The connections share the threads: the open connections of the browsers do not take the threads of the other clients
	void ManyConnectionsAreServedByFewThreadsTest();

	// The responses are sent from other threads while the connections begin their next requests
	void ResponsesFromManyThreadsTest();

	// The port of the connection interface is changed while the server works
	void PortChangeMovesServerTest();
	void LoadedPortMovesServerTest();
	void BusyPortKeepsServerTest();
	void StoppedServerStaysStoppedTest();
	void StartedServerMovesTest();
	void OnlyChangedPortMovesServerTest();

	// The SSL settings: the server is not open without the encryption, it is changed in its own thread
	void RefusedEncryptionStopsMovedServerTest();
	void StoppedServerStaysStoppedOnSslChangeTest();
	void SslChangeInAnotherThreadIsQueuedTest();

	// The threads of the connections are stopped before the component loses its references and attributes
	void ConnectionsStopWhenComponentIsDestroyedTest();
};


