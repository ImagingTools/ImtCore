// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "CSubscriptionManagerDestructionTest.h"


// STL includes
#include <atomic>
#include <memory>
#include <thread>

// ACF includes
#include <icomp/TSimComponentWrap.h>
#include <imod/IModel.h>
#include <imod/IObserver.h>
#include <istd/CChangeNotifier.h>

// ImtCore includes
#include <imtauth/IAccessTokenProvider.h>
#include <imtclientgql/CSubscriptionManagerComp.h>
#include <imtclientgql/CWebSocketSubscriptionManagerComp.h>
#include <imtcom/IConnectionStatusProvider.h>
#include <imtgql/CGqlContext.h>
#include <imtgql/CGqlRequest.h>
#include <imthttp/CWebSocketProtocolEngineComp.h>
#include <imthttp/ITransport.h>
#include <imthttp/Test/TSimModelComponentPtr.h>


namespace
{


/** The connection of a manager: its status and its token change, and it counts what is sent. */
class CConnectionStubComp:
			public icomp::CComponentBase,
			virtual public imthttp::ITransport,
			virtual public imtcom::IConnectionStatusProvider,
			virtual public imtauth::IAccessTokenProvider
{
public:
	typedef icomp::CComponentBase BaseClass;

	I_BEGIN_COMPONENT(CConnectionStubComp);
		I_REGISTER_INTERFACE(imthttp::ITransport);
		I_REGISTER_INTERFACE(imtcom::IConnectionStatusProvider);
		I_REGISTER_INTERFACE(imtauth::IAccessTokenProvider);
	I_END_COMPONENT;

	// reimplemented (imthttp::ITransport)
	bool SendData(const QByteArray& /*data*/) const override
	{
		++sentCount;

		return true;
	}

	// reimplemented (imtcom::IConnectionStatusProvider)
	ConnectionStatus GetConnectionStatus() const override
	{
		return CS_CONNECTED;
	}

	// reimplemented (imtauth::IAccessTokenProvider)
	QByteArray GetToken(const QByteArray& /*userId*/) const override
	{
		return QByteArrayLiteral("token");
	}

	mutable std::atomic<int> sentCount{0};
};


class CSubscriptionClientStub: virtual public imtclientgql::IGqlSubscriptionClient
{
public:
	// reimplemented (imtclientgql::IGqlSubscriptionClient)
	void OnResponseReceived(const QByteArray& /*subscriptionId*/, const QByteArray& /*subscriptionData*/) override
	{
	}

	void OnSubscriptionStatusChanged(const QByteArray& /*subscriptionId*/, const SubscriptionStatus& /*status*/, const QString& /*message*/) override
	{
	}
};


/** A manager with one subscription at the client "agent". */
template <class Manager>
struct ManagerFixture
{
	typedef TSimModelComponentPtr<CConnectionStubComp> Connection;

	ManagerFixture(Connection& status, Connection& token)
	{
		engine->InitComponent();
		manager->SetRef("SubscriptionSender", status);
		manager->SetRef("WebLoginStatus", status);
		manager->SetRef("AccessTokenProvider", token);
		manager->SetRef("ProtocolEngine", engine);
		manager->InitComponent();

		imtgql::CGqlRequest request(imtgql::IGqlRequest::RT_SUBSCRIPTION, "OnTest");
		request.SetGqlContext(imtgql::IGqlContextSharedPtr(new imtgql::CGqlContext));
		request.SetHeader("clientid", "agent");
		subscriptionId = manager->RegisterSubscription(request, client);
	}

	CSubscriptionClientStub client;
	icomp::TSimSharedComponentPtr<imthttp::CWebSocketProtocolEngineComp> engine;
	TSimModelComponentPtr<Manager> manager;
	QByteArray subscriptionId;
};


void Notify(TSimModelComponentPtr<CConnectionStubComp>& connection)
{
	istd::IChangeable::ChangeSet changeSet(imtcom::IConnectionStatusProvider::CF_CONNECTED);
	changeSet.SetChangeInfo("ClientId", QByteArrayLiteral("agent"));
	istd::CChangeNotifier notifier(&connection.GetImpl(), &changeSet);
}


/** The manager hears nothing after its component is destroyed, though its object still exists. */
template <class Manager>
void TestDetachedWithComponent()
{
	TSimModelComponentPtr<CConnectionStubComp> status;
	TSimModelComponentPtr<CConnectionStubComp> token;
	status->InitComponent();
	token->InitComponent();
	const auto* modelPtr = dynamic_cast<const imod::IModel*>(&status.GetImpl());
	QVERIFY(modelPtr != nullptr);

	ManagerFixture<Manager> fixture(status, token);
	QVERIFY(!fixture.subscriptionId.isEmpty());
	const imod::IObserver* observerPtr = &fixture.manager.GetImpl();
	QVERIFY(modelPtr->IsAttached(observerPtr));

	// The subscription is sent again for a new connection and for a new token
	int sentCount = status->sentCount;
	Notify(status);
	QVERIFY(status->sentCount > sentCount);
	sentCount = status->sentCount;
	Notify(token);
	QVERIFY(status->sentCount > sentCount);

	// What a composition does with a component before it deletes it
	fixture.manager->SetComponentContext(icomp::IComponentContextSharedPtr(), nullptr, false);
	QVERIFY(!modelPtr->IsAttached(observerPtr));

	sentCount = status->sentCount;
	Notify(status);
	Notify(token);
	QCOMPARE(status->sentCount.load(), sentCount);
}


/** Another thread notifies all the time while managers come and go. A manager that is used after its end is found by AddressSanitizer. */
template <class Manager>
void TestDestroyedDuringNotifications()
{
	TSimModelComponentPtr<CConnectionStubComp> status;
	TSimModelComponentPtr<CConnectionStubComp> token;
	status->InitComponent();
	token->InitComponent();

	std::atomic<bool> isStopped{false};
	std::thread notifier([&](){
		while (!isStopped){
			Notify(status);
			Notify(token);
			std::this_thread::yield();
		}
	});

	bool isRegistered = true;
	for (int round = 0; round < 200; ++round){
		const auto fixturePtr = std::make_unique<ManagerFixture<Manager>>(status, token);
		isRegistered = isRegistered && !fixturePtr->subscriptionId.isEmpty();
		QThread::usleep(50 * (round % 5));
	}

	isStopped = true;
	notifier.join();
	QVERIFY(isRegistered);
	QVERIFY(status->sentCount > 200);
}


} // namespace


void CSubscriptionManagerDestructionTest::testDetachedWithComponent()
{
	TestDetachedWithComponent<imtclientgql::CSubscriptionManagerComp>();
}


void CSubscriptionManagerDestructionTest::testDetachedWithComponent_WebSocket()
{
	TestDetachedWithComponent<imtclientgql::CWebSocketSubscriptionManagerComp>();
}


void CSubscriptionManagerDestructionTest::testDestroyedDuringNotifications()
{
	TestDestroyedDuringNotifications<imtclientgql::CSubscriptionManagerComp>();
}


void CSubscriptionManagerDestructionTest::testDestroyedDuringNotifications_WebSocket()
{
	TestDestroyedDuringNotifications<imtclientgql::CWebSocketSubscriptionManagerComp>();
}


I_ADD_TEST(CSubscriptionManagerDestructionTest);


