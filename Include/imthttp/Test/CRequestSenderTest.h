// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QObject>
#include <QtNetwork/QTcpServer>
#include <QtTest/QtTest>


/**
	Tests of the timeout of the synchronous requests (imtcom::CRequestSender) against a local server.
*/
class CRequestSenderTest: public QObject
{
	Q_OBJECT

private slots:
	void init();

	void AnsweredRequestsLeaveNoTimerTest();
	void UnansweredRequestEndsWithTheTimeoutTest();

private:
	QUrl GetServerUrl() const;

private:
	QTcpServer m_server;
	bool m_shouldAnswer = true;
};

