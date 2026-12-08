// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "CMqttSubscriptionTreeTest.h"
#include <imtmqtt/CMqttSubscriptionTree.h>
#include <imtmqtt/CMqttTopicFilter.h>
#include <atomic>
#include <QtCore/QElapsedTimer>
#include <thread>
#include <vector>

using namespace imtmqtt;

void CMqttSubscriptionTreeTest::MatchTest()
{
	const QList<QByteArray> filters = {"#", "+", "a/#", "a/+", "a", "/+", "+/+", "$SYS/#", "+/x", "a//b", "/#"};
	const QList<QByteArray> names = {"a", "a/", "a/x", "a/x/y", "a//b", "/", "/x", "$SYS/x", "$SYS", "b", "b/x"};
	CMqttSubscriptionTree tree;
	for(const auto& filter : filters){
		QVERIFY(tree.Subscribe(filter, filter, 1));
	}
	for(const auto& name : names){
		const auto matches = tree.Match(name);
		for(const auto& filter : filters){
			QCOMPARE(matches.contains(filter), CMqttTopicFilter::IsMatch(filter, name));
		}
	}
}

void CMqttSubscriptionTreeTest::MutationTest()
{
	CMqttSubscriptionTree tree;
	QVERIFY(tree.Subscribe("one", "a/#", 1));
	QVERIFY(tree.Subscribe("one", "a/b", 2));
	QVERIFY(tree.Subscribe("two", "a/b", 0));
	QCOMPARE(tree.GetSubscriptionCount(), 3);
	QCOMPARE(tree.Match("a/b").value("one"), 2);
	QVERIFY(!tree.Subscribe("one", "a/b", 0));
	QCOMPARE(tree.Match("a/b").value("one"), 1);
	QVERIFY(!tree.Unsubscribe("one", "unknown"));
	tree.RemoveClient("one");
	QCOMPARE(tree.GetSubscriptionCount(), 1);
	QVERIFY(!tree.Match("a/b").contains("one"));
	QVERIFY(tree.Unsubscribe("two", "a/b"));
	QCOMPARE(tree.GetSubscriptionCount(), 0);
	QVERIFY(tree.Subscribe("one", "a/b", 2));
	QCOMPARE(tree.Match("a/b").value("one"), 2);
}

void CMqttSubscriptionTreeTest::ConcurrentTest()
{
	CMqttSubscriptionTree tree;
	tree.Subscribe("fixed", "a/#", 2);
	std::atomic<bool> stop{false};
	std::atomic<bool> consistent{true};
	std::vector<std::thread> readers;
	for(int i = 0; i < 8; ++i){
		readers.emplace_back([&](){
			while(!stop.load()){
				if(tree.Match("a/b").value("fixed", -1) != 2){ consistent.store(false); }
			}
		});
	}
	for(int i = 0; i < 2000; ++i){
		tree.Subscribe("variable", "a/+", 1);
		tree.Unsubscribe("variable", "a/+");
	}
	stop.store(true);
	for(auto& reader : readers){ reader.join(); }
	QVERIFY(consistent.load());
	QCOMPARE(tree.GetSubscriptionCount(), 1);
}

void CMqttSubscriptionTreeTest::ScaleTest()
{
	CMqttSubscriptionTree tree;
	for(int i = 0; i < 10000; ++i){
		const auto id = QByteArray::number(i);
		for(int j = 0; j < 10; ++j){
			QVERIFY(tree.Subscribe(id, "device/" + id + "/" + QByteArray::number(j), j % 3));
		}
	}
	QCOMPARE(tree.GetSubscriptionCount(), 100000);
	QElapsedTimer timer;
	timer.start();
	for(int i = 0; i < 10000; ++i){
		const auto id = QByteArray::number(i);
		const auto matched = tree.Match("device/" + id + "/0");
		QCOMPARE(matched.size(), qsizetype(1));
		QCOMPARE(matched.value(id, -1), 0);
	}
	const qint64 elapsed = timer.elapsed();
	qInfo() << "10000 matches with 100000 subscriptions (ms):" << elapsed;
	// The design's 1s budget can be enforced in a controlled benchmark job.
	if(qEnvironmentVariable("MQTT_ENFORCE_PERFORMANCE") == QStringLiteral("1")) QVERIFY(elapsed < 1000);
}

I_ADD_TEST(CMqttSubscriptionTreeTest);
