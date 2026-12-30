// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtcache/Test/CCacheCollectionChangeNotifierTest.h>


// Qt includes
#include <QtCore/QDateTime>

// ACF includes
#include <itest/CStandardTestExecutor.h>

// ImtCore includes
#include <imtgql/CGqlContext.h>
#include <imtgql/CGqlRequest.h>


constexpr qint64 s_laterMs	= 1000;


// public methods of the class CTestableCacheCollectionChangeNotifier

void CTestableCacheCollectionChangeNotifier::AddSubscriber(
			const QByteArray& subscriptionId,
			const QByteArray& commandId,
			const imthttp::IRequest& networkRequest,
			imtgql::IGqlContextSharedPtr contextPtr)
{
	RequestNetworks subscriber;
	subscriber.gqlRequest.CopyFrom(imtgql::CGqlRequest(imtgql::IGqlRequest::RT_SUBSCRIPTION, commandId));
	subscriber.gqlRequest.SetGqlContext(contextPtr);
	subscriber.networkRequests[subscriptionId].append(&networkRequest);

	m_registeredSubscribers.append(subscriber);
}


// protected methods of the class CTestableCacheCollectionChangeNotifier

// reimplemented (imtservergql::CGqlPublisherCompBase)

bool CTestableCacheCollectionChangeNotifier::PushDataToSubscriber(
			const QByteArray& subscriptionId,
			const QByteArray& commandId,
			const QByteArray& data,
			const imthttp::IRequest& /*networkRequest*/,
			const bool /*useAwsStyle*/) const
{
	const_cast<CTestableCacheCollectionChangeNotifier*>(this)->m_pushedData.append({subscriptionId, commandId, data});

	return true;
}


// private slots of the class CCacheCollectionChangeNotifierTest

void CCacheCollectionChangeNotifierTest::init()
{
	m_enginePtr = std::make_unique<CSimProtocolEngine>();
	m_requestPtr = std::make_unique<imthttp::CWebSocketRequest>(*m_enginePtr);
	m_requestPtr->SetConnectionId("connection");

	m_controllerPtr.reset(new icomp::TSimComponentWrap<CSimCacheUpdateController>);
	m_controllerPtr->InitComponent();

	m_notifierPtr.reset(new icomp::TSimComponentWrap<CTestableCacheCollectionChangeNotifier>);
	m_notifierPtr->SetRef("CacheUpdateController", m_controllerPtr);
	m_notifierPtr->InitComponent();
}


void CCacheCollectionChangeNotifierTest::cleanup()
{
	m_notifierPtr.reset();
	m_controllerPtr.reset();
	m_requestPtr.reset();
	m_enginePtr.reset();
}


void CCacheCollectionChangeNotifierTest::PublishDataIsHeldUntilCacheUpdatedTest()
{
	AddSubscriber(QByteArrayLiteral("subscription"), QByteArrayLiteral("A"));

	/**
		The publishing of the base class, which a change published without a predicate takes, is held back as well.
	*/
	m_notifierPtr->PublishData(QByteArrayLiteral("OnTestChanged"), QByteArrayLiteral("{}"));

	QCOMPARE(m_controllerPtr->requestCount, 1);
	QVERIFY(m_notifierPtr->m_pushedData.isEmpty());

	m_notifierPtr->OnCacheUpdated(true, QDateTime::currentMSecsSinceEpoch() + s_laterMs);

	QCOMPARE(m_notifierPtr->m_pushedData.count(), 1);
	QCOMPARE(m_notifierPtr->m_pushedData.first().commandId, QByteArrayLiteral("OnTestChanged"));
	QCOMPARE(m_notifierPtr->m_pushedData.first().data, QByteArrayLiteral("{}"));
}


void CCacheCollectionChangeNotifierTest::PublishDataFilteredKeepsPredicateTest()
{
	AddSubscriber(QByteArrayLiteral("subscriptionA"), QByteArrayLiteral("A"));
	AddSubscriber(QByteArrayLiteral("subscriptionB"), QByteArrayLiteral("B"));

	m_notifierPtr->PublishDataFiltered(
				QByteArrayLiteral("OnTestChanged"),
				QByteArrayLiteral("{}"),
				[](const imtgql::CGqlRequest& subscriber){
					const imtgql::IGqlContext* contextPtr = subscriber.GetRequestContext();

					return contextPtr != nullptr && contextPtr->GetTenantId() == QByteArrayLiteral("A");
				});

	QCOMPARE(m_controllerPtr->requestCount, 1);
	QVERIFY(m_notifierPtr->m_pushedData.isEmpty());

	m_notifierPtr->OnCacheUpdated(true, QDateTime::currentMSecsSinceEpoch() + s_laterMs);

	QCOMPARE(m_notifierPtr->m_pushedData.count(), 1);
	QCOMPARE(m_notifierPtr->m_pushedData.first().subscriptionId, QByteArrayLiteral("subscriptionA"));
}


void CCacheCollectionChangeNotifierTest::FailedUpdateKeepsMessagesTest()
{
	AddSubscriber(QByteArrayLiteral("subscription"), QByteArrayLiteral("A"));

	m_notifierPtr->PublishData(QByteArrayLiteral("OnTestChanged"), QByteArrayLiteral("{}"));

	m_notifierPtr->OnCacheUpdated(false, QDateTime::currentMSecsSinceEpoch() + s_laterMs);

	QVERIFY(m_notifierPtr->m_pushedData.isEmpty());

	m_notifierPtr->OnCacheUpdated(true, QDateTime::currentMSecsSinceEpoch() + s_laterMs);

	QCOMPARE(m_notifierPtr->m_pushedData.count(), 1);
}


void CCacheCollectionChangeNotifierTest::ChangeAfterUpdateStartWaitsForNextUpdateTest()
{
	AddSubscriber(QByteArrayLiteral("subscription"), QByteArrayLiteral("A"));

	const qint64 changedAtMs = QDateTime::currentMSecsSinceEpoch();
	m_notifierPtr->PublishData(QByteArrayLiteral("OnTestChanged"), QByteArrayLiteral("{}"));

	/**
		The update began before the change, so it may not have seen it.
	*/
	m_notifierPtr->OnCacheUpdated(true, changedAtMs - s_laterMs);

	QVERIFY(m_notifierPtr->m_pushedData.isEmpty());

	m_notifierPtr->OnCacheUpdated(true, changedAtMs + s_laterMs);

	QCOMPARE(m_notifierPtr->m_pushedData.count(), 1);
}


// private methods of the class CCacheCollectionChangeNotifierTest

void CCacheCollectionChangeNotifierTest::AddSubscriber(const QByteArray& subscriptionId, const QByteArray& tenantId)
{
	imtgql::IGqlContextSharedPtr contextPtr(new imtgql::CGqlContext);
	contextPtr->SetTenantId(tenantId);

	m_notifierPtr->AddSubscriber(subscriptionId, QByteArrayLiteral("OnTestChanged"), *m_requestPtr, contextPtr);
}


I_ADD_TEST(CCacheCollectionChangeNotifierTest);

