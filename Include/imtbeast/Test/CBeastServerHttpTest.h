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
	void ContinueTest();
	void UnfinishedHeadTest();
	void AnswerOfAnotherThreadTest();
	void HandlerIsCalledInMainThreadTest();
	void RequestDuringCreationTest();
	void SlowHandlerTest();
	void FailedHandlerTest();
	void StreamedBodyTest_data();
	void StreamedBodyTest();
	void BrokenStreamTest();
	void PortChangeTest();
	void TwoPortsTest();
	void SecureConnectionTest();
	void MissingCertificateTest();
};


