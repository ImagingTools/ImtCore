// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "CBeastServerFrameworkTest.h"
#include "BeastTestServer.h"
#include "WebSocketTestClient.h"


// Qt includes
#include <QtCore/QFile>
#include <QtCore/QRegularExpression>

// ACF includes
#include <iattr/TAttribute.h>
#include <icomp/CRegistryElement.h>

// ImtCore includes
#include <imtcom/IServer.h>
#include <GeneratedFiles/imtbeastTest/CBeastServerComposition.h>


namespace
{


constexpr int s_timeoutMs = 10000;


/** Read a composition, with LF at the ends of the lines. */
QString ReadComposition(const QString& name)
{
	QFile file(QFINDTESTDATA("../../../Partitura/ImtHttpServerVoce.arp/" + name + ".acc"));
	if (!file.open(QIODevice::ReadOnly)){
		return {};
	}

	return QString::fromUtf8(file.readAll()).remove(QLatin1Char('\r'));
}


QMap<QString, QString> ReadParts(const QString& text, const QString& tag)
{
	const QRegularExpression expression(
				QStringLiteral("<%1 Id=\"([^\"]+)\".*?</%1>").arg(tag),
				QRegularExpression::DotMatchesEverythingOption);

	QMap<QString, QString> retVal;
	QRegularExpressionMatchIterator matches = expression.globalMatch(text);
	while (matches.hasNext()){
		const QRegularExpressionMatch match = matches.next();
		retVal.insert(match.captured(1), match.captured(0));
	}

	return retVal;
}


QMap<QString, QString> ReadElements(const QString& composition)
{
	return ReadParts(composition, QStringLiteral("Element"));
}


} // namespace


void CBeastServerFrameworkTest::CompositionTest()
{
	const int httpPort = BeastTestServer::FindFreePort();
	const int webSocketPort = BeastTestServer::FindFreePort();
	QVERIFY(httpPort != webSocketPort);

	icomp::CRegistryElement settings;
	const auto setPort = [&settings](const QByteArray& id, int port){
		settings.InsertAttributeInfo(id, iattr::TAttribute<int>::GetTypeName())->attributePtr.SetPtr(new iattr::TAttribute<int>(port));
	};
	setPort("HttpPort", httpPort);
	setPort("WebSocketPort", webSocketPort);

	CBeastServerComposition composition(&settings);
	const auto* serverPtr = composition.GetInterface<imtcom::IServer>("Framework");
	QVERIFY(serverPtr != nullptr);
	QCOMPARE(serverPtr->GetServerStatus(), imtcom::IServer::SS_LISTENING);

	QTcpSocket socket;
	socket.connectToHost(QHostAddress::LocalHost, quint16(httpPort));
	socket.write("GET / HTTP/1.1\r\nHost: a\r\n\r\n");
	QTRY_VERIFY_WITH_TIMEOUT(socket.bytesAvailable() > 0, s_timeoutMs);
	const QByteArray answer = socket.readAll();
	QVERIFY2(answer.startsWith("HTTP/1.1 301"), answer.constData());

	for (const int port : {httpPort, webSocketPort}){
		WebSocketTestClient client(port);
		QTRY_VERIFY_WITH_TIMEOUT(client.IsConnected(), s_timeoutMs);
		client.Init("client");
		QTRY_VERIFY_WITH_TIMEOUT(!client.messages.isEmpty(), s_timeoutMs);
		QVERIFY2(client.messages[0].contains("connection_ack"), qPrintable(client.messages[0]));
	}
}


void CBeastServerFrameworkTest::SameServerPartsTest()
{
	const QMap<QString, QString> httpElements = ReadElements(ReadComposition("HttpServerFramework"));
	const QMap<QString, QString> webSocketElements = ReadElements(ReadComposition("WebSocketServerFramework"));
	const QMap<QString, QString> elements = ReadElements(ReadComposition("BeastServerFramework"));

	for (const QString& id : {"HttpProtocolEngine", "RateLimitedHandler", "RequestRateLimiter", "SslConfigurationManager"}){
		QVERIFY2(httpElements.contains(id), qPrintable(id));
		QCOMPARE(elements.value(id), httpElements.value(id));
	}

	for (const QString& id : {"WebSocketProtocolEngine", "WebSocketServlet", "WorkerManager"}){
		QVERIFY2(webSocketElements.contains(id), qPrintable(id));
		QCOMPARE(elements.value(id), QString(webSocketElements.value(id)).replace("\"WebSocketServer\"", "\"BeastServer\""));
	}
}


void CBeastServerFrameworkTest::SameAuthorizablePartsTest()
{
	const QString composition = ReadComposition("AuthorizableBeastServerFramework");
	QString oldComposition = ReadComposition("AuthorizableServerFramework");
	const QMap<QString, QString> oldServers = ReadElements(oldComposition);

	// The references to the two servers, not the names under which they are exported
	oldComposition.replace("Value=\"WebSocketServerFramework\"", "Value=\"BeastServerFramework\"");
	oldComposition.replace(QRegularExpression("ComponentId=\"(Http|WebSocket)ServerFramework\"/>"), "ComponentId=\"BeastServerFramework\"/>");

	QMap<QString, QString> elements = ReadElements(composition);
	QMap<QString, QString> oldElements = ReadElements(oldComposition);
	const QMap<QString, QString> attributes = ReadParts(elements.take("BeastServerFramework"), "AttributeInfo");
	oldElements.remove("HttpServerFramework");
	oldElements.remove("WebSocketServerFramework");

	QVERIFY(!elements.isEmpty());
	QCOMPARE(elements.keys(), oldElements.keys());
	for (auto iter = elements.constBegin(); iter != elements.constEnd(); ++iter){
		QCOMPARE(iter.value(), oldElements.value(iter.key()));
	}

	const QString exportsTag = QStringLiteral("<ExportedInterfaces>");
	QVERIFY(composition.contains(exportsTag));
	QCOMPARE(composition.mid(composition.indexOf(exportsTag)), oldComposition.mid(oldComposition.indexOf(exportsTag)));

	for (const QString& id : {"HttpServerFramework", "WebSocketServerFramework"}){
		const QMap<QString, QString> oldAttributes = ReadParts(oldServers.value(id), "AttributeInfo");
		QVERIFY2(!oldAttributes.isEmpty(), qPrintable(id));
		for (auto iter = oldAttributes.constBegin(); iter != oldAttributes.constEnd(); ++iter){
			// The new server has one interface and one switch for both ports
			if ((iter.key() != "WebServerConnectionInterface") && (iter.key() != "AllowUnencryptedRemoteConnections")){
				QCOMPARE(attributes.value(iter.key()), iter.value());
			}
		}
	}
}


I_ADD_TEST(CBeastServerFrameworkTest);


