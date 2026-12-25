// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QObject>
#include <QtTest/QtTest>

// ACF includes
#include <itest/CStandardTestExecutor.h>


/**
	Tests of the answers of CWebSocketServerComp to the GraphQL queries ("type": "query") of its clients, on real sockets. The answers
	come later than the queries, as from the workers.
*/
class CWebSocketServerQueryTest: public QObject
{
	Q_OBJECT
private slots:
	void SameQueryIdOfTwoClientsTest();
	void QueryIsAnsweredOnceTest();
	void QueryIdIsEscapedTest();
	void QueryWithoutIdTakesNoAnswerTest();
	void FailureWithoutBodyTest();
	void FailureWithGraphQlErrorTest();
	void AnswerWithoutWorkerTest();
	void DisconnectedClientTest();
};


