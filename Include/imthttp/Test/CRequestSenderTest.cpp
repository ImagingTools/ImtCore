// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imthttp/Test/CRequestSenderTest.h>


// STL includes
#include <memory>

// Qt includes
#include <QtCore/QAbstractEventDispatcher>
#include <QtCore/QElapsedTimer>
#include <QtCore/QPointer>
#include <QtCore/QThread>
#include <QtNetwork/QNetworkAccessManager>
#include <QtNetwork/QNetworkReply>
#include <QtNetwork/QTcpSocket>

// ACF includes
#include <itest/CStandardTestExecutor.h>

// ImtCore includes
#include <imtcom/CRequestSender.h>


constexpr int s_longTimeoutMs	= 60000;
constexpr int s_shortTimeoutMs	= 200;
constexpr int s_requestCount	= 20;
constexpr int s_threadCount		= 10;


// private slots

void CRequestSenderTest::init()
{
	m_shouldAnswer = true;
	if (m_server.isListening()){
		return;
	}

	QVERIFY(m_server.listen(QHostAddress::LocalHost));

	connect(&m_server, &QTcpServer::newConnection, this, [this](){
		QTcpSocket* socketPtr = m_server.nextPendingConnection();
		connect(socketPtr, &QTcpSocket::readyRead, socketPtr, [this, socketPtr](){
			socketPtr->readAll();
			if (m_shouldAnswer){
				socketPtr->write(QByteArrayLiteral("HTTP/1.1 200 OK\r\nContent-Length: 2\r\nConnection: close\r\n\r\nok"));
				socketPtr->disconnectFromHost();
			}
		});
	});
}


/**
	The event dispatcher owns the timers of QTimer::singleShot until they run out, so a server that sends many requests
	to other servers collects them, and Windows limits their number for a process.
*/
void CRequestSenderTest::AnsweredRequestsLeaveNoTimerTest()
{
	const QNetworkRequest request(GetServerUrl());

	// The first request creates the network objects of the thread
	const std::unique_ptr<QNetworkReply> firstReplyPtr(imtcom::CRequestSender::DoSyncGet(request, s_longTimeoutMs));
	QCOMPARE(firstReplyPtr->error(), QNetworkReply::NoError);

	const QAbstractEventDispatcher* dispatcherPtr = QAbstractEventDispatcher::instance();
	QVERIFY(dispatcherPtr != nullptr);
	const qsizetype ownedObjectCount = dispatcherPtr->findChildren<QObject*>().size();

	for (int i = 0; i < s_requestCount; ++i){
		const std::unique_ptr<QNetworkReply> replyPtr(imtcom::CRequestSender::DoSyncPost(request, QByteArrayLiteral("data"), s_longTimeoutMs));
		QCOMPARE(replyPtr->readAll(), QByteArrayLiteral("ok"));
	}

	QCOMPARE(dispatcherPtr->findChildren<QObject*>().size(), ownedObjectCount);
}


void CRequestSenderTest::UnansweredRequestEndsWithTheTimeoutTest()
{
	m_shouldAnswer = false;

	QElapsedTimer timer;
	timer.start();
	const std::unique_ptr<QNetworkReply> replyPtr(imtcom::CRequestSender::DoSyncGet(QNetworkRequest(GetServerUrl()), s_shortTimeoutMs));

	QCOMPARE(replyPtr->error(), QNetworkReply::OperationCanceledError);
	QVERIFY(timer.elapsed() < s_longTimeoutMs / 10);
}


/**
	Each network manager runs a thread of its own. A server has a thread for each connection of a client, so the managers of
	the finished ones must not stay.
*/
void CRequestSenderTest::FinishedThreadsLeaveNoNetworkManagerTest()
{
	const QNetworkRequest request(GetServerUrl());

	for (int i = 0; i < s_threadCount; ++i){
		QPointer<QNetworkAccessManager> managerPtr;
		QNetworkReply::NetworkError error = QNetworkReply::UnknownNetworkError;
		const std::unique_ptr<QThread> threadPtr(QThread::create([&request, &managerPtr, &error](){
			const std::unique_ptr<QNetworkReply> replyPtr(imtcom::CRequestSender::DoSyncGet(request, s_longTimeoutMs));
			error = replyPtr->error();
			managerPtr = replyPtr->manager();
		}));
		threadPtr->start();

		// The local server answers in this thread
		QTRY_VERIFY(threadPtr->isFinished());
		QVERIFY(threadPtr->wait());

		QCOMPARE(error, QNetworkReply::NoError);
		QVERIFY(managerPtr.isNull());
	}

	// The main thread goes on with its manager
	const std::unique_ptr<QNetworkReply> replyPtr(imtcom::CRequestSender::DoSyncGet(request, s_longTimeoutMs));
	QCOMPARE(replyPtr->error(), QNetworkReply::NoError);
}


// private methods

QUrl CRequestSenderTest::GetServerUrl() const
{
	return QUrl(QStringLiteral("http://127.0.0.1:%1/").arg(m_server.serverPort()));
}


I_ADD_TEST(CRequestSenderTest);

