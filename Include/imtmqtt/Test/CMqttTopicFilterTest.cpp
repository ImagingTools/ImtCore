// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "CMqttTopicFilterTest.h"


// ImtCore includes
#include <imtmqtt/CMqttTopicFilter.h>
#include <imtmqtt/CMqttWireTools.h>


using imtmqtt::CMqttTopicFilter;


// private slots

void CMqttTopicFilterTest::IsValidTopicNameTest_data()
{
	QTest::addColumn<QByteArray>("topicName");
	QTest::addColumn<bool>("isValid");

	QTest::newRow("plain") << QByteArrayLiteral("sport/tennis/player1") << true;
	QTest::newRow("one level") << QByteArrayLiteral("sport") << true;
	QTest::newRow("only slash") << QByteArrayLiteral("/") << true;
	QTest::newRow("leading slash") << QByteArrayLiteral("/finance") << true;
	QTest::newRow("empty levels") << QByteArrayLiteral("a//b/") << true;
	QTest::newRow("space") << QByteArrayLiteral(" ") << true;
	QTest::newRow("dollar") << QByteArrayLiteral("$SYS/broker/load") << true;
	QTest::newRow("longest") << QByteArray(imtmqtt::CMqttWireTools::s_maxStringLength, 'a') << true;
	QTest::newRow("empty") << QByteArray() << false;
	QTest::newRow("too long") << QByteArray(imtmqtt::CMqttWireTools::s_maxStringLength + 1, 'a') << false;
	QTest::newRow("plus") << QByteArrayLiteral("sport/+") << false;
	QTest::newRow("hash") << QByteArrayLiteral("sport/#") << false;
	QTest::newRow("plus inside a level") << QByteArrayLiteral("sport/ten+nis") << false;
}


void CMqttTopicFilterTest::IsValidTopicNameTest()
{
	QFETCH(QByteArray, topicName);
	QFETCH(bool, isValid);

	QCOMPARE(CMqttTopicFilter::IsValidTopicName(topicName), isValid);
}


void CMqttTopicFilterTest::IsValidTopicFilterTest_data()
{
	QTest::addColumn<QByteArray>("topicFilter");
	QTest::addColumn<bool>("isValid");

	QTest::newRow("plain") << QByteArrayLiteral("sport/tennis") << true;
	QTest::newRow("hash") << QByteArrayLiteral("#") << true;
	QTest::newRow("hash at the end") << QByteArrayLiteral("sport/tennis/#") << true;
	QTest::newRow("plus") << QByteArrayLiteral("+") << true;
	QTest::newRow("plus levels") << QByteArrayLiteral("+/tennis/#") << true;
	QTest::newRow("plus in the middle") << QByteArrayLiteral("sport/+/player1") << true;
	QTest::newRow("plus with empty level") << QByteArrayLiteral("/+") << true;
	QTest::newRow("plus plus") << QByteArrayLiteral("+/+") << true;
	QTest::newRow("dollar") << QByteArrayLiteral("$SYS/#") << true;
	QTest::newRow("empty") << QByteArray() << false;
	QTest::newRow("too long") << QByteArray(imtmqtt::CMqttWireTools::s_maxStringLength + 1, 'a') << false;
	QTest::newRow("hash inside a level") << QByteArrayLiteral("sport/tennis#") << false;
	QTest::newRow("hash not last") << QByteArrayLiteral("sport/tennis/#/ranking") << false;
	QTest::newRow("hash hash") << QByteArrayLiteral("##") << false;
	QTest::newRow("plus inside a level") << QByteArrayLiteral("sport+") << false;
	QTest::newRow("plus after text") << QByteArrayLiteral("sport/ten+") << false;
}


void CMqttTopicFilterTest::IsValidTopicFilterTest()
{
	QFETCH(QByteArray, topicFilter);
	QFETCH(bool, isValid);

	QCOMPARE(CMqttTopicFilter::IsValidTopicFilter(topicFilter), isValid);
}


void CMqttTopicFilterTest::IsMatchTest_data()
{
	QTest::addColumn<QByteArray>("topicFilter");
	QTest::addColumn<QByteArray>("topicName");
	QTest::addColumn<bool>("isMatch");

	// MQTT 3.1.1, section 4.7.1.2
	QTest::newRow("hash: itself") << QByteArrayLiteral("sport/tennis/player1/#") << QByteArrayLiteral("sport/tennis/player1") << true;
	QTest::newRow("hash: one below") << QByteArrayLiteral("sport/tennis/player1/#") << QByteArrayLiteral("sport/tennis/player1/ranking") << true;
	QTest::newRow("hash: two below") << QByteArrayLiteral("sport/tennis/player1/#") << QByteArrayLiteral("sport/tennis/player1/score/wimbledon") << true;
	QTest::newRow("hash: parent") << QByteArrayLiteral("sport/#") << QByteArrayLiteral("sport") << true;
	QTest::newRow("hash: all") << QByteArrayLiteral("#") << QByteArrayLiteral("sport/tennis") << true;
	QTest::newRow("hash: leading slash") << QByteArrayLiteral("#") << QByteArrayLiteral("/finance") << true;
	QTest::newRow("hash: other branch") << QByteArrayLiteral("sport/#") << QByteArrayLiteral("finance/sport") << false;
	QTest::newRow("hash: not a prefix") << QByteArrayLiteral("sport/tennis/#") << QByteArrayLiteral("sport/tennisball") << false;

	// MQTT 3.1.1, section 4.7.1.3
	QTest::newRow("plus: one level") << QByteArrayLiteral("sport/tennis/+") << QByteArrayLiteral("sport/tennis/player1") << true;
	QTest::newRow("plus: other value") << QByteArrayLiteral("sport/tennis/+") << QByteArrayLiteral("sport/tennis/player2") << true;
	QTest::newRow("plus: two levels") << QByteArrayLiteral("sport/tennis/+") << QByteArrayLiteral("sport/tennis/player1/ranking") << false;
	QTest::newRow("plus: no level") << QByteArrayLiteral("sport/+") << QByteArrayLiteral("sport") << false;
	QTest::newRow("plus: empty level") << QByteArrayLiteral("sport/+") << QByteArrayLiteral("sport/") << true;
	QTest::newRow("plus: alone") << QByteArrayLiteral("+") << QByteArrayLiteral("sport") << true;
	QTest::newRow("plus: alone, two levels") << QByteArrayLiteral("+") << QByteArrayLiteral("/finance") << false;
	QTest::newRow("plus: leading empty level") << QByteArrayLiteral("+/+") << QByteArrayLiteral("/finance") << true;
	QTest::newRow("plus: slash level") << QByteArrayLiteral("/+") << QByteArrayLiteral("/finance") << true;
	QTest::newRow("plus and hash") << QByteArrayLiteral("+/tennis/#") << QByteArrayLiteral("sport/tennis/player1") << true;
	QTest::newRow("plus in the middle") << QByteArrayLiteral("sport/+/player1") << QByteArrayLiteral("sport/tennis/player1") << true;

	// MQTT 3.1.1, section 4.7.2
	QTest::newRow("dollar: hash") << QByteArrayLiteral("#") << QByteArrayLiteral("$SYS/monitor/Clients") << false;
	QTest::newRow("dollar: plus") << QByteArrayLiteral("+/monitor/Clients") << QByteArrayLiteral("$SYS/monitor/Clients") << false;
	QTest::newRow("dollar: explicit hash") << QByteArrayLiteral("$SYS/#") << QByteArrayLiteral("$SYS/monitor/Clients") << true;
	QTest::newRow("dollar: explicit plus") << QByteArrayLiteral("$SYS/monitor/+") << QByteArrayLiteral("$SYS/monitor/Clients") << true;

	// Plain levels
	QTest::newRow("equal") << QByteArrayLiteral("sport/tennis") << QByteArrayLiteral("sport/tennis") << true;
	QTest::newRow("case") << QByteArrayLiteral("ACCOUNTS") << QByteArrayLiteral("Accounts") << false;
	QTest::newRow("filter longer") << QByteArrayLiteral("sport/tennis") << QByteArrayLiteral("sport") << false;
	QTest::newRow("name longer") << QByteArrayLiteral("sport") << QByteArrayLiteral("sport/tennis") << false;
	QTest::newRow("trailing slash") << QByteArrayLiteral("sport/") << QByteArrayLiteral("sport") << false;
	QTest::newRow("leading slash") << QByteArrayLiteral("/finance") << QByteArrayLiteral("finance") << false;
	QTest::newRow("space") << QByteArrayLiteral("a b") << QByteArrayLiteral("a b") << true;
}


void CMqttTopicFilterTest::IsMatchTest()
{
	QFETCH(QByteArray, topicFilter);
	QFETCH(QByteArray, topicName);
	QFETCH(bool, isMatch);

	QCOMPARE(CMqttTopicFilter::IsMatch(topicFilter, topicName), isMatch);
}


I_ADD_TEST(CMqttTopicFilterTest);

