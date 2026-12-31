// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtWebSockets/QWebSocket>


/**
	WebSocket client that remembers the messages of the server.
*/
struct WebSocketTestClient
{
	explicit WebSocketTestClient(int port, const QByteArray& scheme = "ws")
	{
		QObject::connect(&socket, &QWebSocket::textMessageReceived, &socket, [this](const QString& message){
			// Not the keep-alive of the server
			if (!message.contains(QStringLiteral("\"ka\""))){
				messages.append(message);
				payloads.append(QJsonDocument::fromJson(message.toUtf8()).object().value(QStringLiteral("payload")).toString());
			}
		});
		QObject::connect(&socket, &QWebSocket::sslErrors, &socket, [this](const QList<QSslError>& /*errors*/){ socket.ignoreSslErrors(); });
		socket.open(QUrl(QStringLiteral("%1://127.0.0.1:%2/Test/wssub").arg(QString::fromLatin1(scheme)).arg(port)));
	}

	bool IsConnected() const
	{
		return socket.state() == QAbstractSocket::ConnectedState;
	}

	void Send(const QString& type, const QString& id)
	{
		socket.sendTextMessage(QStringLiteral(R"({"type":"%1","id":"%2"})").arg(type, id));
	}

	void Init(const QString& clientId)
	{
		socket.sendTextMessage(QStringLiteral(R"({"type":"connection_init","clientid":"%1"})").arg(clientId));
	}

	QWebSocket socket;
	QStringList messages;
	QStringList payloads;
};


