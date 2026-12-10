// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "CCollectionDocumentServicePublisherTest.h"


// Qt includes
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>

// ACF includes
#include <icomp/TSimComponentWrap.h>
#include <itest/CStandardTestExecutor.h>

// ImtCore includes
#include <imtauth/CUserInfo.h>
#include <imtbase/imtbase.h>
#include <imtdoc/CDocumentChangedEvent.h>
#include <imtgql/CGqlContext.h>
#include <imtgql/CGqlRequest.h>
#include <imtgql/CGqlRequestContextManager.h>
#include <imtrest/CWebSocketRequest.h>
#include <imtrest/IProtocolEngine.h>
#include <imtservergql/imtservergql.h>
#include <GeneratedFiles/imtbasesdl/SDL/1.0/CPP/CollectionDocumentService.h>


namespace
{


const QByteArray s_requestId = QByteArrayLiteral("1b4e28ba-2fa1-11d2-883f-0016d3cca427");


class CProtocolEngineStub: virtual public imtrest::IProtocolEngine
{
public:
	// reimplemented (imtrest::IProtocolEngine)
	QByteArray GetProtocolTypeId() const override
	{
		return QByteArrayLiteral("websocket");
	}

	const iser::IVersionInfo* GetProtocolVersion() const override
	{
		return nullptr;
	}

	bool GetProtocolStatusCode(int /*statusCode*/, int& /*protocolStatusCode*/, QByteArray& /*statusCodeLiteral*/) const override
	{
		return false;
	}

	imtrest::IRequestUniquePtr CreateRequest(const imtrest::IRequestServlet& /*requestHandler*/) const override
	{
		return nullptr;
	}

	imtrest::IRequestUniquePtr CreateRequestForSend(
				const imtrest::IRequestServlet& /*requestHandler*/,
				int /*statusCode*/,
				const QByteArray& /*data*/,
				const QByteArray& /*dataTypeId*/) const override
	{
		return nullptr;
	}

	imtrest::IResponseUniquePtr CreateResponse(
				const imtrest::IRequest& /*request*/,
				int /*statusCode*/,
				const QByteArray& /*data*/,
				const QByteArray& /*dataTypeId*/) const override
	{
		return nullptr;
	}
};


// Publishes a DocumentChanged event while the thread has a request context with these headers (null: no context)
QJsonObject PublishDocumentChanged(const imtgql::IGqlContext::Headers* headersPtr)
{
	CProtocolEngineStub engine;
	imtrest::CWebSocketRequest networkRequest(engine);
	networkRequest.SetConnectionId("connection");

	icomp::TSimSharedComponentPtr<CTestableCollectionDocumentServicePublisher> publisherPtr;
	publisherPtr->SetIdAttr("CollectionId", QByteArrayLiteral("Documents"));
	publisherPtr->InsertMultiAttr("CommandIds", QString(sdl::V1_0::imtbase::COnDocumentManagerChangedGqlRequest::GetCommandId()));
	publisherPtr->SetIntAttr("CloseDocumentTimeout", 0);
	publisherPtr->InitComponent();

	publisherPtr->AddSubscriber(
				QByteArrayLiteral("subscription"),
				sdl::V1_0::imtbase::COnDocumentManagerChangedGqlRequest::GetCommandId(),
				networkRequest);

	if (headersPtr != nullptr){
		imtgql::CGqlContext context;
		context.SetHeaders(*headersPtr);
		imtgql::CGqlRequestContextManager::SetContext(&context);
	}

	istd::IChangeable document;
	imtdoc::CDocumentChangedEvent event(
				QByteArrayLiteral("user"),
				QByteArrayLiteral("document"),
				QByteArrayLiteral("type"),
				QStringLiteral("Name"),
				QByteArray(),
				true,
				document,
				istd::IChangeable::GetAnyChange());
	imtdoc::IDocumentServiceEventHandler& eventHandler = *publisherPtr;
	eventHandler.ProcessEvent(&event);

	imtgql::CGqlRequestContextManager::Clear();

	if (publisherPtr->m_pushedData.count() != 1){
		return QJsonObject();
	}

	return QJsonDocument::fromJson(publisherPtr->m_pushedData.first().data).object();
}


QByteArray GetWorkspaceIdOf(const QByteArray& login, const QByteArray& tenantId)
{
	imtauth::CIdentifiableUserInfo user;
	user.SetId(login);
	imtgql::IGqlContextSharedPtr contextPtr(new imtgql::CGqlContext);
	contextPtr->SetUserInfo(&user);
	contextPtr->SetTenantId(tenantId);

	imtgql::CGqlRequest request;
	request.SetGqlContext(contextPtr);

	return imtservergql::GetDocumentWorkspaceId(request);
}


// Counts the DocumentChanged notifications a session of 'user' in organization 'A' gets for a document of this workspace
int CountWorkspaceNotifications(const QByteArray& workspaceId)
{
	CProtocolEngineStub engine;
	imtrest::CWebSocketRequest networkRequest(engine);
	networkRequest.SetConnectionId("connection");

	icomp::TSimSharedComponentPtr<CTestableCollectionDocumentServicePublisher> publisherPtr;
	publisherPtr->SetIdAttr("CollectionId", QByteArrayLiteral("Documents"));
	publisherPtr->InsertMultiAttr("CommandIds", QString(sdl::V1_0::imtbase::COnDocumentManagerChangedGqlRequest::GetCommandId()));
	publisherPtr->SetIntAttr("CloseDocumentTimeout", 0);
	publisherPtr->InitComponent();

	imtauth::CIdentifiableUserInfo user;
	user.SetId(QByteArrayLiteral("user"));
	imtgql::IGqlContextSharedPtr contextPtr(new imtgql::CGqlContext);
	contextPtr->SetUserInfo(&user);
	contextPtr->SetTenantId(QByteArrayLiteral("A"));

	publisherPtr->AddSubscriber(
				QByteArrayLiteral("subscription"),
				sdl::V1_0::imtbase::COnDocumentManagerChangedGqlRequest::GetCommandId(),
				networkRequest,
				contextPtr);

	istd::IChangeable document;
	imtdoc::CDocumentChangedEvent event(
				workspaceId,
				QByteArrayLiteral("document"),
				QByteArrayLiteral("type"),
				QStringLiteral("Name"),
				QByteArray(),
				true,
				document,
				istd::IChangeable::GetAnyChange());
	imtdoc::IDocumentServiceEventHandler& eventHandler = *publisherPtr;
	eventHandler.ProcessEvent(&event);

	return publisherPtr->m_pushedData.count();
}


} // namespace


// public methods of the class CTestableCollectionDocumentServicePublisher

void CTestableCollectionDocumentServicePublisher::AddSubscriber(
			const QByteArray& subscriptionId,
			const QByteArray& commandId,
			const imtrest::IRequest& networkRequest,
			imtgql::IGqlContextSharedPtr contextPtr)
{
	RequestNetworks subscriber;
	subscriber.gqlRequest.CopyFrom(imtgql::CGqlRequest(imtgql::IGqlRequest::RT_SUBSCRIPTION, commandId));
	if (contextPtr.IsValid()){
		subscriber.gqlRequest.SetGqlContext(contextPtr);
	}
	subscriber.networkRequests[subscriptionId].append(&networkRequest);

	m_registeredSubscribers.append(subscriber);
}


// reimplemented (imtservergql::CGqlPublisherCompBase)

bool CTestableCollectionDocumentServicePublisher::PushDataToSubscriber(
			const QByteArray& /*subscriptionId*/,
			const QByteArray& commandId,
			const QByteArray& data,
			const imtrest::IRequest& /*networkRequest*/,
			const bool /*useAwsStyle*/) const
{
	const_cast<CTestableCollectionDocumentServicePublisher*>(this)->m_pushedData.append({commandId, data});

	return true;
}


// private slots of the class CCollectionDocumentServicePublisherTest

void CCollectionDocumentServicePublisherTest::cleanup()
{
	imtgql::CGqlRequestContextManager::Clear();
}


void CCollectionDocumentServicePublisherTest::RequestIdOfTheRequestContextTest()
{
	imtgql::IGqlContext::Headers headers;
	headers.insert(imtbase::s_requestIdHeaderId.toLower(), s_requestId);

	const QJsonObject notification = PublishDocumentChanged(&headers);

	QCOMPARE(notification.value(QStringLiteral("documentOperation")).toString(), QStringLiteral("DocumentChanged"));
	QCOMPARE(notification.value(QStringLiteral("requestId")).toString().toUtf8(), s_requestId);
}


void CCollectionDocumentServicePublisherTest::NoRequestContextTest()
{
	const QJsonObject notification = PublishDocumentChanged(nullptr);

	QCOMPARE(notification.value(QStringLiteral("documentOperation")).toString(), QStringLiteral("DocumentChanged"));
	QVERIFY2(!notification.contains(QStringLiteral("requestId")), "A change made outside of a request names no request");
}


void CCollectionDocumentServicePublisherTest::RequestContextWithoutRequestIdTest()
{
	imtgql::IGqlContext::Headers headers;
	headers.insert(QByteArrayLiteral("productid"), QByteArrayLiteral("product"));

	const QJsonObject notification = PublishDocumentChanged(&headers);

	QCOMPARE(notification.value(QStringLiteral("documentOperation")).toString(), QStringLiteral("DocumentChanged"));
	QVERIFY(!notification.contains(QStringLiteral("requestId")));
}


void CCollectionDocumentServicePublisherTest::InvalidRequestIdTest()
{
	imtgql::IGqlContext::Headers headers;
	headers.insert(imtbase::s_requestIdHeaderId.toLower(), QByteArrayLiteral("not-a-uuid"));

	const QJsonObject notification = PublishDocumentChanged(&headers);

	QCOMPARE(notification.value(QStringLiteral("documentOperation")).toString(), QStringLiteral("DocumentChanged"));
	QVERIFY2(!notification.contains(QStringLiteral("requestId")), "The notification reaches other sessions: only a UUID is passed on");
}


void CCollectionDocumentServicePublisherTest::OrganizationWorkspaceTest()
{
	QCOMPARE(CountWorkspaceNotifications(QByteArrayLiteral("user/A")), 1);
	QCOMPARE(CountWorkspaceNotifications(QByteArrayLiteral("user/B")), 0);
	QCOMPARE(CountWorkspaceNotifications(QByteArrayLiteral("user")), 0);
}


void CCollectionDocumentServicePublisherTest::WorkspaceIdOfLoginWithSeparatorTest()
{
	QCOMPARE(GetWorkspaceIdOf(QByteArrayLiteral("alice"), QByteArray()), QByteArrayLiteral("alice"));
	QCOMPARE(GetWorkspaceIdOf(QByteArrayLiteral("alice"), QByteArrayLiteral("T")), QByteArrayLiteral("alice/T"));

	// A login is free text: the personal space of 'alice/T' is not the space of 'alice' in organization 'T'
	QVERIFY(GetWorkspaceIdOf(QByteArrayLiteral("alice/T"), QByteArray()) != GetWorkspaceIdOf(QByteArrayLiteral("alice"), QByteArrayLiteral("T")));
	QVERIFY(GetWorkspaceIdOf(QByteArrayLiteral("a/b"), QByteArrayLiteral("c")) != GetWorkspaceIdOf(QByteArrayLiteral("a"), QByteArrayLiteral("b/c")));
	QVERIFY(GetWorkspaceIdOf(QByteArrayLiteral("alice%2FT"), QByteArray()) != GetWorkspaceIdOf(QByteArrayLiteral("alice/T"), QByteArray()));
}


I_ADD_TEST(CCollectionDocumentServicePublisherTest);
