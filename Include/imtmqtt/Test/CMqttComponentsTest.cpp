// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "CMqttComponentsTest.h"
#include <QtCore/QCryptographicHash>
#include <QtNetwork/QTcpServer>
#include <QtNetwork/QTcpSocket>
#include <icomp/TSimComponentWrap.h>
#include <imtmqtt/CMqttBrokerComp.h>
#include <imtmqtt/CMqttMemoryRetainedStoreComp.h>
#include <imtmqtt/CMqttStaticAuthenticatorComp.h>
#include <imtmqtt/CMqttTopicPatternAuthorizerComp.h>
#include <imtmqtt/CMqttTopicRouterComp.h>
#include <imtmqtt/IMqttIdempotentMessageSink.h>
#include <atomic>
#include <thread>

using namespace imtmqtt;

class CMqttTestSinkComp: public icomp::CComponentBase, virtual public IMqttIdempotentMessageSink
{
public:
	using BaseClass = icomp::CComponentBase;
	I_BEGIN_COMPONENT(CMqttTestSinkComp);
		I_REGISTER_INTERFACE(IMqttMessageSink);
		I_REGISTER_INTERFACE(IMqttIdempotentMessageSink);
	I_END_COMPONENT;
	mutable std::atomic<int> calls{0};
	SinkResult result = SR_ACCEPTED;
	mutable QList<QByteArray> events;
	SinkResult ProcessMessageOnce(const QByteArray& eventId, const CMqttClientInfo& info, const CMqttMessage& message) const override
	{
		events.append(eventId); // used only by the single-thread router test
		return ProcessMessage(info, message);
	}
	SinkResult ProcessMessage(const CMqttClientInfo&, const CMqttMessage&) const override
	{
		++calls;
		return result;
	}
};

void CMqttComponentsTest::RetainedStore()
{
	icomp::TSimComponentWrap<CMqttMemoryRetainedStoreComp> store;
	QVERIFY(store.SetIntAttr("MaxMessages", 2));
	store.InitComponent();
	QVERIFY(store.SetRetainedMessage(CMqttMessage("a/b", "first", 1)));
	QVERIFY(store.SetRetainedMessage(CMqttMessage("$SYS/x", "sys", 2)));
	QVERIFY(!store.SetRetainedMessage(CMqttMessage("new", "full", 0)));
	QVERIFY(store.SetRetainedMessage(CMqttMessage("a/b", "updated", 2)));
	const auto matched = store.GetRetainedMessages("#");
	QCOMPARE(matched.size(), qsizetype(1));
	QCOMPARE(matched.first().GetPayload(), QByteArray("updated"));
	QVERIFY(matched.first().IsRetain());
	QCOMPARE(matched.first().GetQos(), 2);
	QCOMPARE(store.GetRetainedMessages("$SYS/#").size(), qsizetype(1));
	QVERIFY(store.SetRetainedMessage(CMqttMessage("a/b", QByteArray())));
	QVERIFY(store.GetRetainedMessages("a/#").isEmpty());
	QVERIFY(store.SetRetainedMessage(CMqttMessage("new", "available", 0)));
	QCOMPARE(store.GetRetainedMessageCount(), 2);
}

void CMqttComponentsTest::RetainedConcurrent()
{
	icomp::TSimComponentWrap<CMqttMemoryRetainedStoreComp> store;
	QVERIFY(store.SetIntAttr("MaxMessages", 0));
	store.InitComponent();
	std::atomic<bool> ok{true};
	std::thread writer([&](){
		for(int i = 0; i < 1000; ++i){
			if(!store.SetRetainedMessage(CMqttMessage("a/" + QByteArray::number(i % 10), "payload", 1))) ok = false;
		}
	});
	for(int i = 0; i < 1000; ++i){
		for(const auto& message : store.GetRetainedMessages("a/#")){
			if(!message.IsRetain() || message.GetPayload() != "payload") ok = false;
		}
	}
	writer.join();
	QVERIFY(ok.load());
	QCOMPARE(store.GetRetainedMessageCount(), 10);
}

void CMqttComponentsTest::Authenticator()
{
	icomp::TSimComponentWrap<CMqttStaticAuthenticatorComp> auth;
	const QByteArray password = QByteArray::fromHex("00ff6162");
	QVERIFY(auth.InsertMultiAttr("UserNames", QByteArray("alice")));
	QVERIFY(auth.InsertMultiAttr("PasswordHashes", QCryptographicHash::hash(password, QCryptographicHash::Sha256).toHex().toUpper()));
	QVERIFY(auth.InsertMultiAttr("UserNames", QByteArray("invalid")));
	QVERIFY(auth.InsertMultiAttr("PasswordHashes", QByteArray("not-a-hash")));
	auth.InitComponent();
	CMqttClientInfo info;
	QCOMPARE(auth.Authenticate(info, true, password), IMqttAuthenticator::AR_BAD_CREDENTIALS);
	info.SetUserName("alice");
	QCOMPARE(auth.Authenticate(info, true, password), IMqttAuthenticator::AR_ACCEPTED);
	QCOMPARE(auth.Authenticate(info, true, "wrong"), IMqttAuthenticator::AR_BAD_CREDENTIALS);
	QCOMPARE(auth.Authenticate(info, false, password), IMqttAuthenticator::AR_BAD_CREDENTIALS);
	info.SetUserName("invalid");
	QCOMPARE(auth.Authenticate(info, true, password), IMqttAuthenticator::AR_BAD_CREDENTIALS);
	info.SetUserName("unknown");
	QCOMPARE(auth.Authenticate(info, true, password), IMqttAuthenticator::AR_BAD_CREDENTIALS);
}

void CMqttComponentsTest::Authorizer()
{
	icomp::TSimComponentWrap<CMqttTopicPatternAuthorizerComp> auth;
	QVERIFY(auth.InsertMultiAttr("PublishPatterns", QByteArray("devices/{userName}/up")));
	QVERIFY(auth.InsertMultiAttr("PublishPatterns", QByteArray("clients/{clientId}/up")));
	QVERIFY(auth.InsertMultiAttr("SubscribePatterns", QByteArray("devices/{userName}/#")));
	QVERIFY(auth.InsertMultiAttr("SubscribePatterns", QByteArray("clients/+/status")));
	QVERIFY(auth.InsertMultiAttr("SubscribePatterns", QByteArray("#")) == true); // root wildcard must not cover $SYS
	auth.InitComponent();
	CMqttClientInfo info;
	info.SetClientId("client");
	info.SetUserName("alice");
	QVERIFY(auth.CanPublish(info, "devices/alice/up"));
	QVERIFY(!auth.CanPublish(info, "devices/bob/up"));
	QVERIFY(auth.CanPublish(info, "clients/client/up"));
	QVERIFY(auth.CanSubscribe(info, "devices/alice/#"));
	QVERIFY(auth.CanSubscribe(info, "clients/client/status"));
	QVERIFY(!auth.CanSubscribe(info, "$SYS/#"));
	for(const QByteArray& user : {QByteArray("a/b"), QByteArray("+"), QByteArray("#")}){
		info.SetUserName(user);
		QVERIFY(!auth.CanPublish(info, "devices/alice/up"));
	}
	info.ClearUserName();
	QVERIFY(!auth.CanPublish(info, "devices/alice/up"));
	icomp::TSimComponentWrap<CMqttTopicPatternAuthorizerComp> restricted;
	QVERIFY(restricted.InsertMultiAttr("SubscribePatterns", QByteArray("a/+/status")));
	restricted.InitComponent();
	QVERIFY(restricted.CanSubscribe(info, "a/x/status"));
	QVERIFY(!restricted.CanSubscribe(info, "a/#"));
	QVERIFY(!restricted.CanSubscribe(info, "a/x/+"));
}

void CMqttComponentsTest::Router()
{
	for(bool firstOnly : {false, true}){
		icomp::TSimSharedComponentPtr<CMqttTestSinkComp> first;
		icomp::TSimSharedComponentPtr<CMqttTestSinkComp> second;
		first->InitComponent();
		second->InitComponent();
		second->result = IMqttMessageSink::SR_FAILED;
		icomp::TSimComponentWrap<CMqttTopicRouterComp> router;
		QVERIFY(router.SetBoolAttr("FirstMatchOnly", firstOnly));
		QVERIFY(router.InsertMultiAttr("TopicFilters", QByteArray("a/#")));
		QVERIFY(router.InsertMultiAttr("TopicFilters", QByteArray("a/+")));
		QVERIFY(router.InsertMultiAttr("TopicFilters", QByteArray("invalid/#/x")));
		QVERIFY(router.InsertMultiRef("Sinks", first));
		QVERIFY(router.InsertMultiRef("Sinks", second));
		router.InitComponent();
		CMqttClientInfo info;
		QCOMPARE(router.ProcessMessage(info, CMqttMessage("b", "x")), IMqttMessageSink::SR_IGNORED);
		QCOMPARE(router.ProcessMessage(info, CMqttMessage("a/b", "x")), firstOnly ? IMqttMessageSink::SR_ACCEPTED : IMqttMessageSink::SR_FAILED);
		QCOMPARE(first->calls.load(), 1);
		QCOMPARE(second->calls.load(), firstOnly ? 0 : 1);
		const QByteArray id(16, 'x');
		router.ProcessMessageOnce(id, info, CMqttMessage("a/b", "x"));
		router.ProcessMessageOnce(id, info, CMqttMessage("a/b", "x"));
		QCOMPARE(first->events.size(), qsizetype(2));
		QCOMPARE(first->events.first(), first->events.last());
		if(!firstOnly){
			QCOMPARE(second->events.size(), qsizetype(2));
			QCOMPARE(second->events.first(), second->events.last());
			QVERIFY(first->events.first() != second->events.first());
		}
	}
}

void CMqttComponentsTest::BrokerComposition()
{
	QTcpServer probe;
	QVERIFY(probe.listen(QHostAddress::LocalHost, 0));
	const quint16 port = probe.serverPort();
	probe.close();
	icomp::TSimSharedComponentPtr<CMqttStaticAuthenticatorComp> auth;
	QVERIFY(auth->InsertMultiAttr("UserNames", QByteArray("u")));
	QVERIFY(auth->InsertMultiAttr("PasswordHashes", QCryptographicHash::hash("p", QCryptographicHash::Sha256).toHex()));
	auth->InitComponent();
	icomp::TSimSharedComponentPtr<CMqttTopicPatternAuthorizerComp> rights;
	QVERIFY(rights->InsertMultiAttr("PublishPatterns", QByteArray("a")));
	rights->InitComponent();
	icomp::TSimSharedComponentPtr<CMqttTestSinkComp> sink;
	sink->InitComponent();
	icomp::TSimSharedComponentPtr<CMqttTopicRouterComp> router;
	QVERIFY(router->InsertMultiAttr("TopicFilters", QByteArray("a")));
	QVERIFY(router->InsertMultiRef("Sinks", sink));
	QVERIFY(router->SetBoolAttr("FirstMatchOnly", true));
	router->InitComponent();
	icomp::TSimComponentWrap<CMqttBrokerComp> broker;
	QVERIFY(broker.SetBoolAttr("StartServerOnCreate", false));
	QVERIFY(broker.SetBoolAttr("AllowAnonymous", false));
	QVERIFY(broker.SetStringAttr("HostAddress", QStringLiteral("127.0.0.1")));
	QVERIFY(broker.SetIntAttr("Port", port));
	QVERIFY(broker.SetRef("Authenticator", auth));
	QVERIFY(broker.SetRef("Authorizer", rights));
	QVERIFY(broker.SetRef("MessageSink", router));
	broker.InitComponent();
	QVERIFY(broker.StartServer());
	QTcpSocket client;
	client.connectToHost(QHostAddress::LocalHost, port);
	QTRY_COMPARE(client.state(), QAbstractSocket::ConnectedState);
	client.write(QByteArray::fromHex("101300044d51545404c20000000163000175000170"));
	QTRY_VERIFY(client.bytesAvailable() >= 4);
	QCOMPARE(client.read(4), QByteArray::fromHex("20020000"));
	client.write(QByteArray::fromHex("3206000161000178"));
	QTRY_VERIFY(client.bytesAvailable() >= 4);
	QCOMPARE(client.read(4), QByteArray::fromHex("40020001"));
	QCOMPARE(sink->calls.load(), 1);
	QVERIFY(broker.StopServer());
	QTRY_COMPARE(client.state(), QAbstractSocket::UnconnectedState);
}


class CMqttLegacyTestSinkComp: public icomp::CComponentBase, virtual public IMqttMessageSink
{
public:
	using BaseClass = icomp::CComponentBase;
	I_BEGIN_COMPONENT(CMqttLegacyTestSinkComp);
		I_REGISTER_INTERFACE(IMqttMessageSink);
	I_END_COMPONENT;
	SinkResult ProcessMessage(const CMqttClientInfo&, const CMqttMessage&) const override { return SR_ACCEPTED; }
};

void CMqttComponentsTest::RouterDurabilityCapability()
{
	icomp::TSimSharedComponentPtr<CMqttTestSinkComp> durable;
	durable->InitComponent();
	icomp::TSimSharedComponentPtr<CMqttLegacyTestSinkComp> legacy;
	legacy->InitComponent();
	icomp::TSimComponentWrap<CMqttTopicRouterComp> valid;
	QVERIFY(valid.InsertMultiAttr("TopicFilters", QByteArray("a/#")));
	QVERIFY(valid.InsertMultiRef("Sinks", durable));
	valid.InitComponent();
	QVERIFY(valid.SupportsIdempotentDelivery());
	icomp::TSimComponentWrap<CMqttTopicRouterComp> mixed;
	QVERIFY(mixed.InsertMultiAttr("TopicFilters", QByteArray("a/#")));
	QVERIFY(mixed.InsertMultiAttr("TopicFilters", QByteArray("b/#")));
	QVERIFY(mixed.InsertMultiRef("Sinks", durable));
	QVERIFY(mixed.InsertMultiRef("Sinks", legacy));
	mixed.InitComponent();
	QVERIFY(!mixed.SupportsIdempotentDelivery());
	icomp::TSimComponentWrap<CMqttTopicRouterComp> invalid;
	QVERIFY(invalid.InsertMultiAttr("TopicFilters", QByteArray("bad/#/filter")));
	QVERIFY(invalid.InsertMultiRef("Sinks", durable));
	invalid.InitComponent();
	QVERIFY(!invalid.SupportsIdempotentDelivery());
}

I_ADD_TEST(CMqttComponentsTest);
