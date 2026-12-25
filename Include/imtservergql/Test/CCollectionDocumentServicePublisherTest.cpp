// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "CCollectionDocumentServicePublisherTest.h"


// Qt includes
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QVariant>

// ACF includes
#include <icomp/TSimComponentWrap.h>
#include <itest/CStandardTestExecutor.h>

// ImtCore includes
#include <imtauth/CUserInfo.h>
#include <imtbase/imtbase.h>
#include <imtdoc/CDocumentChangedEvent.h>
#include <imtdoc/CDocumentClosedEvent.h>
#include <imtdoc/CDocumentServiceBase.h>
#include <imtdoc/CDocumentUndoRedoChangedEvent.h>
#include <imtgql/CGqlContext.h>
#include <imtgql/CGqlRequest.h>
#include <imtgql/CGqlRequestContextManager.h>
#include <imthttp/CWebSocketRequest.h>
#include <imthttp/IProtocolEngine.h>
#include <imtservergql/imtservergql.h>
#include <GeneratedFiles/imtbasesdl/SDL/1.0/CPP/CollectionDocumentService.h>


namespace
{


const QByteArray s_requestId = QByteArrayLiteral("1b4e28ba-2fa1-11d2-883f-0016d3cca427");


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


class CUndoManagerStub: virtual public idoc::IUndoManager
{
public:
	int GetAvailableUndoSteps() const override { return 1; }
	int GetAvailableRedoSteps() const override { return 0; }
	QString GetUndoLevelDescription(int /*stepIndex*/) const override { return QStringLiteral("Edit"); }
	QString GetRedoLevelDescription(int /*stepIndex*/) const override { return QString(); }
	void ResetUndo() override {}
	bool DoUndo(int /*steps*/) override { return false; }
	bool DoRedo(int /*steps*/) override { return false; }
	bool HasStoredDocumentState() const override { return false; }
	bool StoreDocumentState() override { return false; }
	bool RestoreDocumentState() override { return false; }
	DocumentChangeFlag GetDocumentChangeFlag() const override { return DCF_UNKNOWN; }
};


class CCloseRecordingDocumentServiceComp:
	public icomp::CComponentBase,
	public imtdoc::CDocumentServiceBase
{
public:
	typedef icomp::CComponentBase BaseClass;

	I_BEGIN_COMPONENT(CCloseRecordingDocumentServiceComp)
		I_REGISTER_INTERFACE(imtdoc::IDocumentService)
	I_END_COMPONENT;

	QList<TaskParams> m_closedDocuments;

	QByteArray BeginDocumentTask(TaskType taskType, const TaskParams& params, Error* /*errorPtr*/) override
	{
		Q_ASSERT(taskType == TT_CLOSE);
		m_closedDocuments.append(params);

		return QByteArray::number(m_closedDocuments.count());
	}

	TaskResult WaitForTaskFinished(const QByteArray& /*taskId*/) override { return TaskResult(); }

protected:
	istd::IChangeableUniquePtr CreateObject(const QByteArray& /*typeId*/) const override { return nullptr; }
	idoc::IUndoManagerUniquePtr CreateUndoManager() const override { return nullptr; }
	bool OnDocumentCreated(
				const QByteArray& /*typeId*/,
				const iprm::IParamsSet* /*initParams*/,
				istd::IChangeable& /*document*/,
				QString& /*errorMessage*/) override
	{
		return false;
	}
};


imtgql::CGqlRequest CreateWorkspaceSubscription(
			const QByteArray& commandId,
			const QByteArray& tenantId,
			const imtauth::IUserInfo& user,
			const QByteArray& documentId = QByteArray())
{
	imtgql::IGqlContextSharedPtr contextPtr(new imtgql::CGqlContext);
	contextPtr->SetUserInfo(&user);
	contextPtr->SetTenantId(tenantId);

	imtgql::CGqlRequest request(imtgql::IGqlRequest::RT_SUBSCRIPTION, commandId);
	request.SetGqlContext(contextPtr);
	imtgql::CGqlParamObject input;
	input.InsertParam(QByteArrayLiteral("collectionId"), QVariant(QByteArrayLiteral("Documents")));
	if (!documentId.isEmpty()){
		input.InsertParam(QByteArrayLiteral("id"), QVariant(documentId));
	}
	request.AddParam(QByteArrayLiteral("input"), input);

	return request;
}


// Publishes a DocumentChanged event while the thread has a request context with these headers (null: no context)
QJsonObject PublishDocumentChanged(const imtgql::IGqlContext::Headers* headersPtr)
{
	CProtocolEngineStub engine;
	imthttp::CWebSocketRequest networkRequest(engine);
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
	imthttp::CWebSocketRequest networkRequest(engine);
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
			const imthttp::IRequest& networkRequest,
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
			const QByteArray& subscriptionId,
			const QByteArray& commandId,
			const QByteArray& data,
			const imthttp::IRequest& /*networkRequest*/,
			const bool /*useAwsStyle*/) const
{
	const_cast<CTestableCollectionDocumentServicePublisher*>(this)->m_pushedData.append({subscriptionId, commandId, data});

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


void CCollectionDocumentServicePublisherTest::CachedUndoRedoPerWorkspaceTest_data()
{
	QTest::addColumn<int>("timeout");
	QTest::addColumn<QByteArray>("closedTenantId");
	QTest::newRow("close-A") << 30 << QByteArrayLiteral("A");
	QTest::newRow("close-B") << 30 << QByteArrayLiteral("B");
	QTest::newRow("no-auto-close-A") << 0 << QByteArrayLiteral("A");
	QTest::newRow("no-auto-close-B") << 0 << QByteArrayLiteral("B");
}


void CCollectionDocumentServicePublisherTest::CachedUndoRedoPerWorkspaceTest()
{
	QFETCH(int, timeout);
	QFETCH(QByteArray, closedTenantId);

	CProtocolEngineStub engine;
	imtauth::CIdentifiableUserInfo user;
	user.SetId(QByteArrayLiteral("user"));
	icomp::TSimSharedComponentPtr<CTestableCollectionDocumentServicePublisher> publisherPtr;
	publisherPtr->SetIdAttr("CollectionId", QByteArrayLiteral("Documents"));
	publisherPtr->InsertMultiAttr("CommandIds", QString(sdl::V1_0::imtbase::COnUndoRedoChangedGqlRequest::GetCommandId()));
	publisherPtr->SetIntAttr("CloseDocumentTimeout", timeout);
	publisherPtr->InitComponent();
	imthttp::CWebSocketRequest networkRequest(engine);
	networkRequest.SetConnectionId(QByteArrayLiteral("connection"));

	CUndoManagerStub undoManager;
	imtdoc::IDocumentServiceEventHandler& eventHandler = *publisherPtr;
	for (const QByteArray& tenantId : {QByteArrayLiteral("A"), QByteArrayLiteral("B")}){
		const QByteArray workspaceId = QByteArrayLiteral("user/") + tenantId;
		publisherPtr->TrackDocument(workspaceId, QByteArrayLiteral("document"));
		imtdoc::CDocumentUndoRedoChangedEvent event(
					workspaceId, QByteArrayLiteral("document"), QByteArrayLiteral("type"),
					QStringLiteral("Name"), QByteArray(), tenantId == QByteArrayLiteral("A"), undoManager);
		QVERIFY(eventHandler.ProcessEvent(&event));
	}

	QString errorMessage;
	for (const QByteArray& tenantId : {QByteArrayLiteral("A"), QByteArrayLiteral("B")}){
		const imtgql::CGqlRequest request = CreateWorkspaceSubscription(
					sdl::V1_0::imtbase::COnUndoRedoChangedGqlRequest::GetCommandId(), tenantId, user);
		publisherPtr->m_pushedData.clear();
		QVERIFY(publisherPtr->RegisterSubscription(tenantId, request, networkRequest, errorMessage));
		QCoreApplication::sendPostedEvents(&*publisherPtr, QEvent::MetaCall);
		QCOMPARE(publisherPtr->m_pushedData.count(), 1);
		QCOMPARE(publisherPtr->m_pushedData.first().subscriptionId, tenantId);
		const QJsonObject notification = QJsonDocument::fromJson(publisherPtr->m_pushedData.first().data).object();
		QCOMPARE(notification.value(QStringLiteral("documentId")).toString(), QStringLiteral("document"));
		QCOMPARE(notification.value(QStringLiteral("isDirty")).toBool(), tenantId == QByteArrayLiteral("A"));
		QCOMPARE(notification.value(QStringLiteral("availableUndoSteps")).toInt(), 1);
	}

	imtdoc::CDocumentClosedEvent closedEvent(
				QByteArrayLiteral("user/") + closedTenantId, QByteArrayLiteral("document"),
				QByteArrayLiteral("type"), QStringLiteral("Name"), QByteArray(), false);
	QVERIFY(eventHandler.ProcessEvent(&closedEvent));
	for (const QByteArray& tenantId : {QByteArrayLiteral("A"), QByteArrayLiteral("B")}){
		publisherPtr->m_pushedData.clear();
		publisherPtr->SendCachedUndoRedoNotificationsToSubscriber(tenantId, QByteArrayLiteral("user/") + tenantId);
		QCOMPARE(publisherPtr->m_pushedData.count(), tenantId == closedTenantId ? 0 : 1);
	}
}


void CCollectionDocumentServicePublisherTest::IdleDocumentPerWorkspaceTest_data()
{
	QTest::addColumn<QByteArray>("idleTenantId");
	QTest::newRow("idle-A") << QByteArrayLiteral("A");
	QTest::newRow("idle-B") << QByteArrayLiteral("B");
}


void CCollectionDocumentServicePublisherTest::IdleDocumentPerWorkspaceTest()
{
	QFETCH(QByteArray, idleTenantId);
	const QByteArray activeTenantId = idleTenantId == QByteArrayLiteral("A") ? QByteArrayLiteral("B") : QByteArrayLiteral("A");

	CProtocolEngineStub engine;
	imtauth::CIdentifiableUserInfo user;
	user.SetId(QByteArrayLiteral("user"));
	icomp::TSimSharedComponentPtr<CCloseRecordingDocumentServiceComp> servicePtr;
	servicePtr->InitComponent();
	icomp::TSimSharedComponentPtr<CTestableCollectionDocumentServicePublisher> publisherPtr;
	publisherPtr->SetIdAttr("CollectionId", QByteArrayLiteral("Documents"));
	publisherPtr->InsertMultiAttr("CommandIds", QString(sdl::V1_0::imtbase::COnDocumentChangedGqlRequest::GetCommandId()));
	publisherPtr->SetIntAttr("CloseDocumentTimeout", 1);
	publisherPtr->SetRef("DocumentService", servicePtr);
	publisherPtr->InitComponent();
	imthttp::CWebSocketRequest networkRequest(engine);
	networkRequest.SetConnectionId(QByteArrayLiteral("connection"));

	QString errorMessage;
	for (const QByteArray& tenantId : {QByteArrayLiteral("A"), QByteArrayLiteral("B")}){
		publisherPtr->TrackDocument(QByteArrayLiteral("user/") + tenantId, QByteArrayLiteral("document"));
		const imtgql::CGqlRequest request = CreateWorkspaceSubscription(
					sdl::V1_0::imtbase::COnDocumentChangedGqlRequest::GetCommandId(),
					tenantId, user, QByteArrayLiteral("document"));
		QVERIFY(publisherPtr->RegisterSubscription(tenantId, request, networkRequest, errorMessage));
	}

	QVERIFY(publisherPtr->UnregisterSubscription(QByteArrayLiteral("connection"), idleTenantId));
	QTRY_COMPARE(servicePtr->m_closedDocuments.count(), 1);
	QCOMPARE(servicePtr->m_closedDocuments.first().workspaceId, QByteArrayLiteral("user/") + idleTenantId);
	QCOMPARE(servicePtr->m_closedDocuments.first().documentId, QByteArrayLiteral("document"));
	publisherPtr->CloseIdleDocuments();
	QCOMPARE(servicePtr->m_closedDocuments.count(), 1);

	QVERIFY(publisherPtr->UnregisterSubscription(QByteArrayLiteral("connection"), activeTenantId));
	QTRY_COMPARE(servicePtr->m_closedDocuments.count(), 2);
	QCOMPARE(servicePtr->m_closedDocuments.last().workspaceId, QByteArrayLiteral("user/") + activeTenantId);
	QCOMPARE(servicePtr->m_closedDocuments.last().documentId, QByteArrayLiteral("document"));
}


I_ADD_TEST(CCollectionDocumentServicePublisherTest);
