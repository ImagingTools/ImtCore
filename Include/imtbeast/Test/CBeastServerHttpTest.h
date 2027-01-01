// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QObject>
#include <QtTest/QtTest>

// ACF includes
#include <itest/CStandardTestExecutor.h>


/**
	Tests of the HTTP part of CBeastServerComp on real sockets.
*/
class CBeastServerHttpTest: public QObject
{
	Q_OBJECT
private slots:
	void RequestsOfOneConnectionTest();
	void ChunkedRequestTest();
	void InvalidRequestTest_data();
	void InvalidRequestTest();
	void TooBigBodyIsRefusedBeforeItIsSentTest();
	void EndlessBodyAfterRefusalTest();
	void ContinueTest();
	void UnfinishedHeadTest();
	void SlowClientTest_data();
	void SlowClientTest();
	void AnswerOfAnotherThreadTest();
	void HandlerIsCalledInMainThreadTest();
	void RequestDuringCreationTest();
	void SlowHandlerTest();
	void AnswerAfterWatchingTest_data();
	void AnswerAfterWatchingTest();
	void ClientLeavesWhileItWaitsTest_data();
	void ClientLeavesWhileItWaitsTest();
	void TimeoutBeforeDispatchTest();
	void SinkThreadTest_data();
	void SinkThreadTest();
	void SourceThreadTest();
	void InvalidBlockTest_data();
	void InvalidBlockTest();
	void FailedServletCreationTest();
	void SinglePortTest();
	void BusyPortTest_data();
	void BusyPortTest();
	void FailedHandlerTest_data();
	void FailedHandlerTest();
	void StreamedBodyTest_data();
	void StreamedBodyTest();
	void BrokenStreamTest();
	void FailedBodySourceTest_data();
	void FailedBodySourceTest();
	void PortChangeTest();
	void PortChangesUnderLoadTest();
	void TwoPortsTest();
	void SecureConnectionTest();
	void UrlSchemeTest_data();
	void UrlSchemeTest();
	void TooBigBodyOverTlsTest();
	void ContinuedTlsSessionTest_data();
	void ContinuedTlsSessionTest();
	void MissingCertificateTest();
	void RepairedCertificateTest();
	void EncryptionIsSwitchedOffTest();
};


