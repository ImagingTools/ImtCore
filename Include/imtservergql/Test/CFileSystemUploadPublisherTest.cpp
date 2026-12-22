// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "CFileSystemUploadPublisherTest.h"


#include <functional>
#include <memory>
#include <utility>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QSemaphore>
#include <QtCore/QThread>
#include <icomp/TSimComponentWrap.h>
#include <itest/CStandardTestExecutor.h>
#include <imtrest/IFileUploadStateListener.h>
#include <imtrest/IFileUploadStateNotifier.h>
#include <imtgql/CGqlRequest.h>
#include <imthttp/CWebSocketRequest.h>
#include <imthttp/IProtocolEngine.h>
#include <imtservergql/CFileSystemUploadPublisherComp.h>
#include <GeneratedFiles/imtbasesdl/SDL/1.0/CPP/FileSystemUpload.h>


namespace
{


namespace isdl = sdl::V1_0::imtbase;
using UploadState = imtrest::IFileUploadManager::UploadState;


class CProtocolEngineStub: virtual public imthttp::IProtocolEngine
{
public:
	// reimplemented (imthttp::IProtocolEngine)
	QByteArray GetProtocolTypeId() const override
	{
		return QByteArrayLiteral("websocket");
	}

	imthttp::IProtocolEngine::ProtocolPattern GetProtocolPattern() const override
	{
		return imthttp::IProtocolEngine::PP_STREAMING;
	}

	const iser::IVersionInfo* GetProtocolVersion() const override
	{
		return nullptr;
	}

	bool GetProtocolStatusCode(int /*statusCode*/, int& /*protocolStatusCode*/, QByteArray& /*statusCodeLiteral*/) const override
	{
		return false;
	}

	imthttp::IRequestUniquePtr CreateRequest(const imthttp::IRequestServlet& /*requestHandler*/) const override
	{
		return nullptr;
	}

	imthttp::IRequestUniquePtr CreateRequestForSend(
				const imthttp::IRequestServlet& /*requestHandler*/,
				int /*statusCode*/,
				const QByteArray& /*data*/,
				const QByteArray& /*dataTypeId*/) const override
	{
		return nullptr;
	}

	imthttp::IResponseUniquePtr CreateResponse(
				const imthttp::IRequest& /*request*/,
				int /*statusCode*/,
				const QByteArray& /*data*/,
				const QByteArray& /*dataTypeId*/) const override
	{
		return nullptr;
	}
};


// Gives out "watch-1", "watch-2"... or refuses; can send a state also to a watch that has ended, like a late call of another thread,
// or before AddUploadWatch returns, like a call of another thread at once
class CScriptedStateNotifierComp: public icomp::CComponentBase, virtual public imtrest::IFileUploadStateNotifier
{
public:
	typedef icomp::CComponentBase BaseClass;
	I_BEGIN_COMPONENT(CScriptedStateNotifierComp)
		I_REGISTER_INTERFACE(imtrest::IFileUploadStateNotifier);
	I_END_COMPONENT

	QString refusal;
	bool isStateSentDuringTheWatch = false;
	// Called last in AddUploadWatch, before the publisher knows the watch
	std::function<void()> onWatchAdded;
	QByteArrayList watchedUploads;
	QByteArrayList removedWatchIds;

	bool AddUploadWatch(const QByteArray& uploadId, imtrest::IFileUploadStateListener& listener, QByteArray& watchId, QString& error) override
	{
		watchedUploads.append(uploadId);
		if (!refusal.isEmpty()){
			error = refusal;

			return false;
		}

		watchId = QByteArrayLiteral("watch-") + QByteArray::number(watchedUploads.size());
		m_watches.insert(watchId, qMakePair(uploadId, &listener));
		if (isStateSentDuringTheWatch){
			listener.OnFileUploadStateChanged(watchId, uploadId, UploadState::Receiving, QString());
		}

		if (onWatchAdded){
			onWatchAdded();
		}

		return true;
	}

	void RemoveUploadWatch(const QByteArray& watchId) override
	{
		removedWatchIds.append(watchId);
	}

	void SendState(const QByteArray& watchId, UploadState state, const QString& message = QString())
	{
		const QPair<QByteArray, imtrest::IFileUploadStateListener*> watch = m_watches.value(watchId);
		if (watch.second != nullptr){
			watch.second->OnFileUploadStateChanged(watchId, watch.first, state, message);
		}
	}

private:
	QMap<QByteArray, QPair<QByteArray, imtrest::IFileUploadStateListener*>> m_watches;
};


// Keeps the events instead of sending them
class CTestableFileSystemUploadPublisherComp: public imtservergql::CFileSystemUploadPublisherComp
{
public:
	typedef imtservergql::CFileSystemUploadPublisherComp BaseClass;
	I_BEGIN_COMPONENT(CTestableFileSystemUploadPublisherComp);
	I_END_COMPONENT;

	struct SentEvent
	{
		QByteArray connectionId;
		QByteArray subscriptionId;
		QByteArray commandId;
		QJsonObject event;
	};

	mutable QList<SentEvent> sentEvents;

	// Holds the subscribers as a send to another subscriber does
	void HoldSubscribers()
	{
		m_mutex.lock();
	}

	void ReleaseSubscribers()
	{
		m_mutex.unlock();
	}

	// Whether another thread holds the watches, as the delivery of a kept event does while it waits for the subscribers
	bool AreWatchesHeld()
	{
		if (!m_watchMutex.tryLock()){
			return true;
		}

		m_watchMutex.unlock();

		return false;
	}

protected:
	// reimplemented (imtservergql::CGqlPublisherCompBase)
	bool PushDataToSubscriber(
				const QByteArray& subscriptionId,
				const QByteArray& commandId,
				const QByteArray& data,
				const imthttp::IRequest& networkRequest,
				const bool /*useAwsStyle*/) const override
	{
		sentEvents.append({GetConnectionId(networkRequest), subscriptionId, commandId, QJsonDocument::fromJson(data).object()});

		return true;
	}
};


struct CPublisherFixture
{
	CProtocolEngineStub engine;
	icomp::TSimSharedComponentPtr<CScriptedStateNotifierComp> notifier;
	icomp::TSimSharedComponentPtr<CTestableFileSystemUploadPublisherComp> publisher;

	CPublisherFixture()
	{
		notifier->InitComponent();
		publisher->InsertMultiAttr("CommandIds", isdl::COnFileUploadStateChangedGqlRequest::GetCommandId());
		publisher->SetRef("StateNotifier", notifier);
		publisher->InitComponent();
	}

	// The WebSocket request of a subscription, as the servlet makes it
	std::unique_ptr<imthttp::CWebSocketRequest> MakeNetworkRequest(const QByteArray& connectionId, const QByteArray& subscriptionId)
	{
		auto requestPtr = std::make_unique<imthttp::CWebSocketRequest>(engine);
		requestPtr->SetConnectionId(connectionId);
		requestPtr->SetBody(QByteArrayLiteral("{\"type\": \"start\", \"id\": \"") + subscriptionId + QByteArrayLiteral("\"}"));

		return requestPtr;
	}

	bool Subscribe(const imthttp::CWebSocketRequest& networkRequest, const QByteArray& uploadId, QString& error)
	{
		isdl::OnFileUploadStateChangedRequestArguments arguments;
		arguments.input.emplace();
		if (!uploadId.isEmpty()){
			arguments.input->uploadId = uploadId;
		}

		imtgql::CGqlRequest gqlRequest(imtgql::IGqlRequest::RT_SUBSCRIPTION, isdl::COnFileUploadStateChangedGqlRequest::GetCommandId());
		if (!isdl::COnFileUploadStateChangedGqlRequest::SetupGqlRequest(gqlRequest, arguments)){
			error = QStringLiteral("The request cannot be built");

			return false;
		}
		gqlRequest.AddSimpleField(isdl::CFileUploadStateEvent::FileUploadStateEventFields::UploadId.toUtf8());
		gqlRequest.AddSimpleField(isdl::CFileUploadStateEvent::FileUploadStateEventFields::UploadState.toUtf8());

		return publisher->RegisterSubscription(networkRequest.GetQueryId(), gqlRequest, networkRequest, error);
	}
};


} // namespace


void CFileSystemUploadPublisherTest::SubscriptionWatchesItsUploadTest()
{
	CPublisherFixture fixture;
	const std::unique_ptr<imthttp::CWebSocketRequest> networkRequestPtr = fixture.MakeNetworkRequest("connection-1", "subscription-1");

	QString error;
	QVERIFY2(fixture.Subscribe(*networkRequestPtr, "upload-1", error), qPrintable(error));
	QCOMPARE(fixture.notifier->watchedUploads, QByteArrayList{QByteArrayLiteral("upload-1")});
	// The current state is not sent: the subscriber asks for it
	QVERIFY(fixture.publisher->sentEvents.isEmpty());
}


// Two connections use the same subscription ID; each gets the states of its own upload only
void CFileSystemUploadPublisherTest::StateReachesItsSubscriberOnlyTest()
{
	CPublisherFixture fixture;
	const std::unique_ptr<imthttp::CWebSocketRequest> firstRequestPtr = fixture.MakeNetworkRequest("connection-1", "subscription");
	const std::unique_ptr<imthttp::CWebSocketRequest> secondRequestPtr = fixture.MakeNetworkRequest("connection-2", "subscription");

	QString error;
	QVERIFY2(fixture.Subscribe(*firstRequestPtr, "upload-1", error), qPrintable(error));
	QVERIFY2(fixture.Subscribe(*secondRequestPtr, "upload-2", error), qPrintable(error));

	fixture.notifier->SendState("watch-2", UploadState::Failed, QStringLiteral("The SHA-256 differs"));

	QCOMPARE(fixture.publisher->sentEvents.size(), 1);
	const CTestableFileSystemUploadPublisherComp::SentEvent& sentEvent = fixture.publisher->sentEvents.first();
	QCOMPARE(sentEvent.connectionId, QByteArrayLiteral("connection-2"));
	QCOMPARE(sentEvent.subscriptionId, QByteArrayLiteral("subscription"));
	QCOMPARE(sentEvent.commandId, isdl::COnFileUploadStateChangedGqlRequest::GetCommandId());
	QCOMPARE(sentEvent.event.value(isdl::CFileUploadStateEvent::FileUploadStateEventFields::UploadId).toString(), QStringLiteral("upload-2"));
	QCOMPARE(sentEvent.event.value(isdl::CFileUploadStateEvent::FileUploadStateEventFields::UploadState).toString(), QStringLiteral("Failed"));
	QCOMPARE(sentEvent.event.value(isdl::CFileUploadStateEvent::FileUploadStateEventFields::Message).toString(), QStringLiteral("The SHA-256 differs"));
}


// A state reported before the watch is added reaches the subscriber once the watch is added
void CFileSystemUploadPublisherTest::StateDuringTheWatchIsSentTest()
{
	CPublisherFixture fixture;
	fixture.notifier->isStateSentDuringTheWatch = true;
	const std::unique_ptr<imthttp::CWebSocketRequest> networkRequestPtr = fixture.MakeNetworkRequest("connection-1", "subscription-1");

	QString error;
	QVERIFY2(fixture.Subscribe(*networkRequestPtr, "upload-1", error), qPrintable(error));

	QCOMPARE(fixture.publisher->sentEvents.size(), 1);
	const CTestableFileSystemUploadPublisherComp::SentEvent& sentEvent = fixture.publisher->sentEvents.first();
	QCOMPARE(sentEvent.connectionId, QByteArrayLiteral("connection-1"));
	QCOMPARE(sentEvent.event.value(isdl::CFileUploadStateEvent::FileUploadStateEventFields::UploadState).toString(), QStringLiteral("Receiving"));
	// No message is sent when there is none
	QVERIFY(!sentEvent.event.contains(isdl::CFileUploadStateEvent::FileUploadStateEventFields::Message));
}


// A state that the source reports while the state kept during the watch waits to be sent goes after it: the subscriber ends with the
// newest state
void CFileSystemUploadPublisherTest::KeptStateIsNotPassedByALaterOneTest()
{
	CPublisherFixture fixture;
	const std::unique_ptr<imthttp::CWebSocketRequest> networkRequestPtr = fixture.MakeNetworkRequest("connection-1", "subscription-1");

	// The state reported during the watch is kept; before the publisher knows the watch, a send to another subscriber holds the
	// subscribers
	QSemaphore watchAdded;
	QSemaphore subscribersHeld;
	fixture.notifier->isStateSentDuringTheWatch = true;
	fixture.notifier->onWatchAdded = [&watchAdded, &subscribersHeld](){
		watchAdded.release();
		subscribersHeld.acquire();
	};

	QString error;
	bool isSubscribed = false;
	const std::unique_ptr<QThread> subscriptionThreadPtr(QThread::create([&fixture, &networkRequestPtr, &error, &isSubscribed](){
		isSubscribed = fixture.Subscribe(*networkRequestPtr, "upload-1", error);
	}));
	subscriptionThreadPtr->start();
	QVERIFY(watchAdded.tryAcquire(1, 5000));
	fixture.publisher->HoldSubscribers();
	subscribersHeld.release();

	// The subscription sends the kept state while it holds the watches, and it keeps them while it waits for the subscribers. The source
	// reports the next state only then: the watch is known by that time, so the next state waits for the kept one instead of replacing
	// it.
	const bool areWatchesHeld = QTest::qWaitFor([&fixture](){
		return fixture.publisher->AreWatchesHeld();
	}, 5000);
	QSemaphore stateReporting;
	const std::unique_ptr<QThread> sourceThreadPtr(QThread::create([&fixture, &stateReporting](){
		stateReporting.release();
		fixture.notifier->SendState("watch-1", UploadState::Committed);
	}));
	bool areWatchesKept = false;
	if (areWatchesHeld){
		sourceThreadPtr->start();
		stateReporting.acquire();

		// The watches stay held while the source reports. Were the kept state sent after they are released, they would be free at
		// once (the check above could have seen them held for a moment), and the next state could be sent first.
		const int keptWatchesCheckMs = 100;
		areWatchesKept = !QTest::qWaitFor([&fixture](){
			return !fixture.publisher->AreWatchesHeld();
		}, keptWatchesCheckMs);
	}
	fixture.publisher->ReleaseSubscribers();

	QVERIFY(subscriptionThreadPtr->wait(5000));
	QVERIFY(sourceThreadPtr->wait(5000));
	QVERIFY2(areWatchesHeld && areWatchesKept, "The kept state is sent without the watches held");
	QVERIFY2(isSubscribed, qPrintable(error));

	QStringList sentStates;
	for (const CTestableFileSystemUploadPublisherComp::SentEvent& sentEvent : std::as_const(fixture.publisher->sentEvents)){
		sentStates.append(sentEvent.event.value(isdl::CFileUploadStateEvent::FileUploadStateEventFields::UploadState).toString());
	}

	QCOMPARE(sentStates, QStringList({QStringLiteral("Receiving"), QStringLiteral("Committed")}));
}


// An upload that cannot be watched refuses the subscription, which leaves nothing registered behind
void CFileSystemUploadPublisherTest::RefusedWatchRefusesTheSubscriptionTest()
{
	CPublisherFixture fixture;
	const std::unique_ptr<imthttp::CWebSocketRequest> networkRequestPtr = fixture.MakeNetworkRequest("connection-1", "subscription-1");
	fixture.notifier->refusal = QStringLiteral("The upload is not found");

	QString error;
	QVERIFY(!fixture.Subscribe(*networkRequestPtr, "upload-1", error));
	QCOMPARE(error, QStringLiteral("The upload is not found"));

	// The same subscription ID is free again
	fixture.notifier->refusal.clear();
	error.clear();
	QVERIFY2(fixture.Subscribe(*networkRequestPtr, "upload-1", error), qPrintable(error));
}


// A subscription has to name its upload
void CFileSystemUploadPublisherTest::SubscriptionWithoutUploadIsRefusedTest()
{
	CPublisherFixture fixture;
	const std::unique_ptr<imthttp::CWebSocketRequest> networkRequestPtr = fixture.MakeNetworkRequest("connection-1", "subscription-1");

	QString error;
	QVERIFY(!fixture.Subscribe(*networkRequestPtr, QByteArray(), error));
	QVERIFY(!error.isEmpty());
	QVERIFY(fixture.notifier->watchedUploads.isEmpty());
}


// After the subscriber unsubscribes, the watch ends, and a late state is not sent
void CFileSystemUploadPublisherTest::UnsubscribingEndsTheWatchTest()
{
	CPublisherFixture fixture;
	const std::unique_ptr<imthttp::CWebSocketRequest> networkRequestPtr = fixture.MakeNetworkRequest("connection-1", "subscription-1");

	QString error;
	QVERIFY2(fixture.Subscribe(*networkRequestPtr, "upload-1", error), qPrintable(error));
	QVERIFY(fixture.publisher->UnregisterSubscription("connection-1", "subscription-1"));
	QCOMPARE(fixture.notifier->removedWatchIds, QByteArrayList{QByteArrayLiteral("watch-1")});

	fixture.notifier->SendState("watch-1", UploadState::Committed);
	QVERIFY(fixture.publisher->sentEvents.isEmpty());
}


// A dropped connection ends the watches of its subscriptions
void CFileSystemUploadPublisherTest::DroppedConnectionEndsTheWatchTest()
{
	CPublisherFixture fixture;
	std::unique_ptr<imthttp::CWebSocketRequest> networkRequestPtr = fixture.MakeNetworkRequest("connection-1", "subscription-1");

	QString error;
	QVERIFY2(fixture.Subscribe(*networkRequestPtr, "upload-1", error), qPrintable(error));
	networkRequestPtr.reset();
	QCOMPARE(fixture.notifier->removedWatchIds, QByteArrayList{QByteArrayLiteral("watch-1")});

	fixture.notifier->SendState("watch-1", UploadState::Committed);
	QVERIFY(fixture.publisher->sentEvents.isEmpty());
}


I_ADD_TEST(CFileSystemUploadPublisherTest);
