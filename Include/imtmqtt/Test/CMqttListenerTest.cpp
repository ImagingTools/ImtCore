// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "CMqttListenerTest.h"
#include "MqttTestTlsCertificate.h"
#include <QtCore/QMutex>
#include <QtCore/QHash>
#include <QtCore/QThread>
#include <QtNetwork/QSslCertificate>
#include <QtNetwork/QSslKey>
#include <QtNetwork/QSslSocket>
#include <QtNetwork/QTcpSocket>
#include <imtmqtt/CMqttListener.h>
#include <imtmqtt/IMqttConnectionFactory.h>
#include <memory>
#include <vector>

using namespace imtmqtt;

class CMqttEchoFactory: public IMqttConnectionFactory
{
public:
	QMutex mutex;
	QHash<QThread*, int> threads;
	void CreateConnection(QTcpSocket* socket) override
	{
		{
			QMutexLocker lock(&mutex);
			++threads[QThread::currentThread()];
		}
		QObject::connect(socket, &QTcpSocket::readyRead, socket, [socket](){ socket->write(socket->readAll()); });
		QObject::connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
		if(socket->bytesAvailable()) socket->write(socket->readAll());
	}
};

void CMqttListenerTest::DistributionAndRestart()
{
	CMqttEchoFactory factory;
	CMqttListener listener(factory, 4, 0, 1000);
	QVERIFY(listener.Start(QHostAddress::LocalHost, 0));
	CMqttListener busy(factory, 1, 0, 1000);
	QVERIFY(!busy.Start(QHostAddress::LocalHost, listener.serverPort()));
	std::vector<std::unique_ptr<QTcpSocket>> clients;
	for(int i = 0; i < 20; ++i){
		auto socket = std::make_unique<QTcpSocket>();
		socket->connectToHost(QHostAddress::LocalHost, listener.serverPort());
		QTRY_COMPARE(socket->state(), QAbstractSocket::ConnectedState);
		socket->write("echo");
		QTRY_VERIFY(socket->bytesAvailable() >= 4);
		QCOMPARE(socket->read(4), QByteArray("echo"));
		clients.push_back(std::move(socket));
	}
	QCOMPARE(listener.GetConnectionCount(), 20);
	{
		QMutexLocker lock(&factory.mutex);
		QCOMPARE(factory.threads.size(), qsizetype(4));
		for(int count : factory.threads) QCOMPARE(count, 5);
	}
	listener.Stop();
	QCOMPARE(listener.GetConnectionCount(), 0);
	for(auto& socket : clients) QTRY_COMPARE(socket->state(), QAbstractSocket::UnconnectedState);
	QVERIFY(listener.Start(QHostAddress::LocalHost, 0));
	listener.Stop();
}

void CMqttListenerTest::ConnectionLimit()
{
	CMqttEchoFactory factory;
	CMqttListener listener(factory, 2, 1, 1000);
	QVERIFY(listener.Start(QHostAddress::LocalHost, 0));
	QTcpSocket first, second, third;
	first.connectToHost(QHostAddress::LocalHost, listener.serverPort());
	QTRY_COMPARE(listener.GetConnectionCount(), 1);
	second.connectToHost(QHostAddress::LocalHost, listener.serverPort());
	QTRY_VERIFY(second.state() != QAbstractSocket::ConnectingState);
	QTRY_COMPARE(second.state(), QAbstractSocket::UnconnectedState);
	QCOMPARE(listener.GetConnectionCount(), 1);
	first.disconnectFromHost();
	QTRY_COMPARE(listener.GetConnectionCount(), 0);
	third.connectToHost(QHostAddress::LocalHost, listener.serverPort());
	QTRY_COMPARE(listener.GetConnectionCount(), 1);
}

void CMqttListenerTest::TlsHandshake()
{
	if(!QSslSocket::supportsSsl()) QSKIP("Qt TLS backend not available");
	const QSslCertificate cert(MqttTestTlsCertificate::cert);
	const QSslKey key(MqttTestTlsCertificate::key, QSsl::Rsa);
	QVERIFY(!cert.isNull() && !key.isNull());
	QSslConfiguration ssl = QSslConfiguration::defaultConfiguration();
	ssl.setLocalCertificate(cert);
	ssl.setPrivateKey(key);
	ssl.setPeerVerifyMode(QSslSocket::VerifyNone);
	CMqttEchoFactory factory;
	CMqttListener listener(factory, 1, 0, 1500);
	listener.SetSslConfiguration(ssl);
	QVERIFY(listener.Start(QHostAddress::LocalHost, 0));
	QSslSocket client;
	client.setPeerVerifyMode(QSslSocket::VerifyNone); // only this self-signed fixture
	client.connectToHostEncrypted(QStringLiteral("127.0.0.1"), listener.serverPort());
	QTRY_VERIFY(client.isEncrypted());
	client.write("tls");
	QTRY_VERIFY(client.bytesAvailable() >= 3);
	QCOMPARE(client.read(3), QByteArray("tls"));
	QTcpSocket plain;
	plain.connectToHost(QHostAddress::LocalHost, listener.serverPort());
	QTRY_COMPARE(plain.state(), QAbstractSocket::ConnectedState);
	QTRY_COMPARE(plain.state(), QAbstractSocket::UnconnectedState);
	QTRY_COMPARE(listener.GetConnectionCount(), 1);
}

I_ADD_TEST(CMqttListenerTest);
