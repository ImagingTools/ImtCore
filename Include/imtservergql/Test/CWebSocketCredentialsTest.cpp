// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "CWebSocketCredentialsTest.h"


#include <algorithm>
#include <atomic>
#include <functional>
#include <memory>
#include <thread>
#include <vector>
#include <QtCore/QElapsedTimer>
#include <QtCore/QJsonArray>
#include <QtCore/QSemaphore>
#include <ilog/CMessage.h>
#include <imod/TModelWrap.h>
#include <icomp/TSimComponentWrap.h>
#include <iprm/TParamsPtr.h>
#include <istd/CChangeNotifier.h>
#include <imtbase/CObjectCollection.h>
#include <imtbase/CCachedObjectCollectionComp.h>
#include <imtbase/IOperationContext.h>
#include <imtcol/IObjectIdFilter.h>
#include <imtclientgql/CObjectCollectionSubscriberComp.h>
#include <imtclientgql/CGqlRemoteRepresentationControllerComp.h>
#include <imtclientgql/CSubscriptionManagerComp.h>
#include <imtauth/CDocumentShareManagerComp.h>
#include <imtauth/IDocumentTenantTransfer.h>
#include <imtauth/ITenantFilterParam.h>
#include <imtauth/CUserInfo.h>
#include <imtgql/CGqlRequestContextManager.h>
#include <itest/CStandardTestExecutor.h>
#include <imtbase/imtbase.h>
#include <imtgql/CGqlContext.h>
#include <imthttp/CWebSocketProtocolEngineComp.h>
#include <imthttp/CHttpProtocolEngineComp.h>
#include <imtservergql/CHttpGraphQLServletComp.h>
#include <imtservergql/CWebSocketServletComp.h>
#include <imtservergql/imtservergql.h>
#include <imtservergql/IServerTokenReceiver.h>
#include <imtservergql/CAccessChangePublisherComp.h>
#include <imtauth/CPersonalAccessTokenManagerComp.h>
#include <imtauthgql/CConnectionCodesNotificationPublisherComp.h>
#include <imtauthgql/CTenantNotificationPublisherComp.h>
#include <imtservergql/CConnectionStatusSubscriberControllerComp.h>
#include <imtservergql/CObjectCollectionChangeNotifierComp.h>
#include <imtservergql/CGqlPublisherCompBase.h>
#include <imtservergql/CPublisherSubscriberBridgeComp.h>
#include <imtservergql/CSlaveSubscriberControllerComp.h>


namespace
{


typedef imtgql::IGqlContextCreator Creator;


class CCredentialContextComp: public icomp::CComponentBase, virtual public imtgql::IGqlContextCreator
{
public:
	typedef icomp::CComponentBase BaseClass;
	I_BEGIN_COMPONENT(CCredentialContextComp)
		I_REGISTER_INTERFACE(imtgql::IGqlContextCreator);
	I_END_COMPONENT

	mutable std::atomic<int> requestContexts{0};
	mutable std::atomic<int> newChecks{0};
	mutable std::atomic<int> establishedChecks{0};
	std::atomic<int> renewState{AS_CONFIRMED};
	// The checks of a new subscription that still meet a change of the access
	mutable std::atomic<int> staleNewChecks{0};
	std::atomic<int> refusal{CCS_FORBIDDEN};
	// The same user throughout: the access is the bound of its token
	std::atomic<int> access{0};
	std::atomic<qint64> generation{0};
	// Runs in an established check before it answers: it may read, wait or block
	std::function<void(const imtgql::IGqlContext::Headers&)> duringCheck;
	// The user the credentials stand for, as the source answers now
	QByteArray userId = "user";
	// Credentials of other users, by access token
	QHash<QByteArray, QByteArray> userOfToken;
	// The organizations the credentials are used in, by access token
	QHash<QByteArray, QByteArray> tenantOfToken;
	// Credentials an established check cannot confirm, as if its source did not answer
	std::function<bool(const imtgql::IGqlContext::Headers&)> isUnavailable;
	mutable std::atomic<int> runningChecks{0};
	mutable std::atomic<int> maxRunningChecks{0};
	QDateTime sessionExpiresAt;
	mutable QByteArrayList invalidatedTokens;
	// The request contexts are refused from this one on, none for 0
	int refusedFromContext = 0;
	QByteArray requestContextToken;

	imtgql::IGqlContextUniquePtr CreateGqlContext(const imtgql::IGqlContext::Headers& headers, ContextCreationError& error) const override
	{
		++requestContexts;
		if (refusedFromContext > 0 && requestContexts.load() >= refusedFromContext){
			error.status = static_cast<ContextCreationStatus>(refusal.load());
			error.message = QStringLiteral("Credential refused");
			return nullptr;
		}
		error.status = CCS_OK;
		auto contextPtr = CreateAccessContext(access.load());
		contextPtr->SetToken(requestContextToken.isEmpty() ? headers.value(imtbase::s_authenticationTokenHeaderId) : requestContextToken);
		return contextPtr;
	}

	void InvalidateTokenCache(const QByteArray& token) const override { invalidatedTokens.append(token); }

	imtgql::IGqlContextUniquePtr RenewGqlContext(const imtgql::IGqlContext::Headers& headers, bool isEstablished, AuthorizationState& state, ContextCreationError& error, QDateTime* sessionExpiresAtPtr = nullptr) const override
	{
		if (sessionExpiresAtPtr != nullptr){
			*sessionExpiresAtPtr = sessionExpiresAt;
		}
		++(isEstablished ? establishedChecks : newChecks);
		// The checks of established subscriptions running at once
		const int running = isEstablished ? ++runningChecks : 0;
		int maxRunning = maxRunningChecks.load();
		while (running > maxRunning && !maxRunningChecks.compare_exchange_weak(maxRunning, running)){
		}
		// The access as it was read at the start of the check
		const int accessAtStart = access.load();
		if (isEstablished && duringCheck){
			duringCheck(headers);
		}
		if (isEstablished){
			--runningChecks;
		}
		state = static_cast<AuthorizationState>(renewState.load());
		if (!isEstablished && staleNewChecks.load() > 0){
			--staleNewChecks;
			state = AS_STALE;
		}
		if (isEstablished && isUnavailable && isUnavailable(headers)){
			state = AS_UNAVAILABLE;
		}
		if (!headers.value(imtbase::s_authenticationTokenHeaderId).startsWith("user-credential") || headers.value(imtbase::s_serverTokenHeaderId) != "server-credential"){
			// Checked with what the client sent at the registration
			state = AS_DENIED;
		}
		if (state != AS_CONFIRMED){
			error.status = state == AS_DENIED ? static_cast<ContextCreationStatus>(refusal.load()) : CCS_INTERNAL_ERROR;
			error.message = QStringLiteral("Credential refused");
			return nullptr;
		}
		const QByteArray token = headers.value(imtbase::s_authenticationTokenHeaderId);
		auto contextPtr = CreateAccessContext(accessAtStart, userOfToken.value(token, userId));
		contextPtr->SetTenantId(tenantOfToken.value(token));
		return contextPtr;
	}

	qint64 GetAuthorizationGeneration() const override
	{
		return generation;
	}

	int Checks() const
	{
		return newChecks + establishedChecks;
	}

private:
	static imtgql::IGqlContextUniquePtr CreateAccessContext(int access, const QByteArray& userId = "user")
	{
		QByteArrayList permissions{"/Read"};
		for (int index = 0; index < access; ++index){
			permissions << "/Permission" + QByteArray::number(index);
		}

		imtgql::IGqlContextUniquePtr contextPtr(new imtgql::CGqlContext);
		contextPtr->SetUserId(userId);
		contextPtr->SetPermissionBoundary(permissions);
		return contextPtr;
	}
};


class CUpstreamTransportComp: public icomp::CComponentBase,
			virtual public imthttp::ITransport,
			virtual public imtcom::IConnectionStatusProvider
{
public:
	using BaseClass = icomp::CComponentBase;

	I_BEGIN_COMPONENT(CUpstreamTransportComp)
		I_REGISTER_INTERFACE(imthttp::ITransport);
		I_REGISTER_INTERFACE(imtcom::IConnectionStatusProvider);
	I_END_COMPONENT

	mutable QList<QJsonObject> frames;

	bool SendData(const QByteArray& data) const override
	{
		frames.append(QJsonDocument::fromJson(data).object());
		return true;
	}

	ConnectionStatus GetConnectionStatus() const override { return CS_CONNECTED; }
};


class CObservedBridgeComp: public imtservergql::CPublisherSubscriberBridgeComp
{
public:
	using BaseClass = imtservergql::CPublisherSubscriberBridgeComp;

	I_BEGIN_COMPONENT(CObservedBridgeComp)
	I_END_COMPONENT

	std::function<void(const QByteArray&)> onChanged;

protected:
	// reimplemented (istd::IChangeable)
	void OnEndChanges(const ChangeSet& changeSet) override
	{
		// A change set without a flag reaches no observer
		if (!changeSet.IsEmpty()){
			onChanged(changeSet.GetChangeInfo(imtbase::IObjectCollection::CN_OBJECT_DATA_CHANGED).toByteArray());
		}
	}
};


class CUpstreamHttpRefusalComp: public icomp::CComponentBase, virtual public imtclientgql::IGqlClient
{
public:
	using BaseClass = icomp::CComponentBase;

	I_BEGIN_COMPONENT(CUpstreamHttpRefusalComp)
		I_REGISTER_INTERFACE(imtclientgql::IGqlClient);
	I_END_COMPONENT

	int httpStatus = 0;
	mutable QByteArray forwardedToken;

	GqlResult SendRequest(GqlRequestPtr requestPtr, imtbase::IUrlParam*) const override
	{
		const auto* contextPtr = requestPtr->GetRequestContext();
		forwardedToken = contextPtr != nullptr ? contextPtr->GetToken() : QByteArray();
		return {{}, EC_ACCESS_DENIED, QStringLiteral("Upstream rejected the request"), httpStatus};
	}

	bool SendRequestNoWait(GqlRequestPtr, imtbase::IUrlParam*) const override { return false; }
};


class CTestableHttpServletComp: public imtservergql::CHttpGraphQLServletComp
{
public:
	using CHttpGraphQLServletComp::OnPost;
};


class CSubscriptionControllerComp: public icomp::CComponentBase, virtual public imtgql::IGqlSubscriberController
{
public:
	typedef icomp::CComponentBase BaseClass;
	I_BEGIN_COMPONENT(CSubscriptionControllerComp)
		I_REGISTER_INTERFACE(imtgql::IGqlSubscriberController);
	I_END_COMPONENT

	std::atomic<int> registrations{0};
	std::atomic<int> removals{0};
	std::function<void()> onRegister;
	// The command of a channel to its recipient whatever its permissions
	QByteArray recipientCommandId = "personal";
	// A channel that declares no subscriber: closed where undeclared channels are denied
	bool isDeclared = true;
	// A forwarded channel: the server behind it confirms the start
	bool isConfirmedLater = false;

	bool IsRequestSupported(const imtgql::CGqlRequest&) const override { return true; }
	bool IsOpenFor(SubscriberKind subscriberKind, const imtgql::CGqlRequest& gqlRequest) const override
	{
		return isDeclared && (subscriberKind != SK_RECIPIENT || gqlRequest.GetCommandId() == recipientCommandId);
	}
	bool IsStartConfirmedLater(const imtgql::CGqlRequest&) const override { return isConfirmedLater; }
	bool RegisterSubscription(const QByteArray& subscriptionId, const imtgql::CGqlRequest& gqlRequest, const imthttp::IRequest&, QString&) override
	{
		++registrations;
		{
			QMutexLocker locker(&m_mutex);
			m_commandIds.insert(subscriptionId, gqlRequest.GetCommandId());
		}
		if (onRegister){
			onRegister();
		}
		return true;
	}
	bool UnregisterSubscription(const QByteArray&, const QByteArray& subscriptionId) override
	{
		++removals;
		QMutexLocker locker(&m_mutex);
		m_commandIds.remove(subscriptionId);
		return true;
	}

	// An event of a command reaches the subscriptions registered for it now
	int Deliver(const QByteArray& commandId) const
	{
		QMutexLocker locker(&m_mutex);
		return int(std::count(m_commandIds.cbegin(), m_commandIds.cend(), commandId));
	}

private:
	QHash<QByteArray, QByteArray> m_commandIds;
	mutable QMutex m_mutex;
};


// A model of the access: a real collection, whose reads notify nobody and whose changes notify its observers
class CAccessModelComp: public icomp::CComponentBase, virtual public imod::IModel
{
public:
	typedef icomp::CComponentBase BaseClass;
	I_BEGIN_COMPONENT(CAccessModelComp)
		I_REGISTER_INTERFACE(imod::IModel);
	I_END_COMPONENT

	imod::TModelWrap<imtbase::CObjectCollection> collection;

	bool AttachObserver(imod::IObserver* observerPtr) override { return collection.AttachObserver(observerPtr); }
	void DetachObserver(imod::IObserver* observerPtr) override { collection.DetachObserver(observerPtr); }
	void DetachAllObservers() override { collection.DetachAllObservers(); }
	bool IsAttached(const imod::IObserver* observerPtr) const override { return collection.IsAttached(observerPtr); }
};


// The organizations as a collection component: it notifies as itself
class COrganizationModelComp: public icomp::CComponentBase, public imod::TModelWrap<imtbase::CObjectCollection>
{
public:
	typedef icomp::CComponentBase BaseClass;
	I_BEGIN_COMPONENT(COrganizationModelComp)
		I_REGISTER_INTERFACE(imod::IModel);
	I_END_COMPONENT
};


// The server tokens of this server, observable as their manager is in a server
class CObservableTokenManagerComp: public imtauth::CPersonalAccessTokenManagerComp, public imod::CModelBase
{
public:
	// A token revoked or changed
	void ChangeToken()
	{
		istd::IChangeable::ChangeSet changeSet(imtauth::IPersonalAccessTokenManager::CF_TOKEN_CHANGED);
		NotifyBeforeChange(changeSet, false);
		NotifyAfterChange(changeSet);
	}

protected:
	void OnBeginGlobalChanges() override {}
	void OnEndGlobalChanges(const istd::IChangeable::ChangeSet&) override {}
};


class CTokenReceiverComp: public icomp::CComponentBase, virtual public imtservergql::IServerTokenReceiver
{
public:
	typedef icomp::CComponentBase BaseClass;
	I_BEGIN_COMPONENT(CTokenReceiverComp)
		I_REGISTER_INTERFACE(imtservergql::IServerTokenReceiver);
	I_END_COMPONENT

	imtauth::IPersonalAccessTokenManager* managerPtr = nullptr;

	QByteArray GetServerProductId() const override { return "Receiver"; }
	imtauth::IPersonalAccessTokenManager* GetTokenManager() const override { return managerPtr; }
	bool IsEnabled() const override { return true; }
};


// A publisher that declares nothing of its own
class CPlainPublisherComp: public imtservergql::CGqlPublisherCompBase
{
public:
	typedef imtservergql::CGqlPublisherCompBase BaseClass;
	I_BEGIN_COMPONENT(CPlainPublisherComp)
	I_END_COMPONENT
};


// Where a dropped subscription is told so
class CResponseDispatcherComp: public icomp::CComponentBase, virtual public imthttp::IResponseDispatcher
{
public:
	typedef icomp::CComponentBase BaseClass;
	I_BEGIN_COMPONENT(CResponseDispatcherComp)
		I_REGISTER_INTERFACE(imthttp::IResponseDispatcher);
	I_END_COMPONENT

	mutable std::atomic<int> responses{0};
	std::atomic<bool> acceptResponses{true};
	std::function<void(const QByteArray&)> onResponse;

	bool SendResponse(const QByteArray&, imthttp::ConstResponsePtr& responsePtr) const override
	{
		const bool accepted = acceptResponses.load();
		++responses;
		if (onResponse && responsePtr.IsValid()){
			onResponse(responsePtr->GetData());
		}
		return accepted;
	}
	bool SendRequest(const QByteArray&, imthttp::ConstRequestPtr&) const override { return false; }
};


class CTestableWebSocketServlet: public imtservergql::CWebSocketServletComp
{
public:
	using CWebSocketServletComp::RegisterSubscription;
	mutable QByteArray response;
	mutable QByteArray error;
	mutable QByteArray errorCode;
	mutable QByteArrayList droppedCodes;
	mutable QList<bool> endedFlags;
	mutable QMutex errorMutex;

protected:
	imthttp::ConstResponsePtr CreateDataResponse(const QByteArray& data, const imthttp::IRequest&) const override
	{
		response = data;
		return imthttp::ConstResponsePtr();
	}
	imthttp::ConstResponsePtr CreateErrorResponse(const QByteArray& message, const imthttp::IRequest&, bool, const QByteArray& reasonCode, bool isEnded) const override
	{
		QMutexLocker locker(&errorMutex);
		error = message;
		errorCode = reasonCode;
		droppedCodes << reasonCode;
		endedFlags << isEnded;
		return imthttp::ConstResponsePtr();
	}
};


// The remote read facade has its own model: only subscription delivery notifies it.
class CCacheCollectionComp: public icomp::CComponentBase, public imod::TModelWrap<imtbase::CObjectCollection>
{
public:
	typedef icomp::CComponentBase BaseClass;
	I_BEGIN_COMPONENT(CCacheCollectionComp)
		I_REGISTER_INTERFACE(imtbase::IObjectCollection);
		I_REGISTER_INTERFACE(imod::IModel);
	I_END_COMPONENT

	const imtbase::IObjectCollection* sourcePtr = nullptr;
	const imtgql::IGqlContextCreator* creatorPtr = nullptr;
	mutable int reads = 0;

	bool GetObjectData(const Id& objectId, DataPtr& dataPtr, const iprm::IParamsSet* paramsPtr = nullptr) const override
	{
		++reads;
		if (sourcePtr == nullptr){
			return imtbase::CObjectCollection::GetObjectData(objectId, dataPtr, paramsPtr);
		}

		Creator::ContextCreationError error;
		const auto contextPtr = creatorPtr->CreateGqlContext({}, error);
		const QByteArray permission = objectId == "expanded" ? "/Permission1" : "/Permission0";
		if (error.status != Creator::CCS_OK || !contextPtr || !contextPtr->GetPermissionBoundary().contains(permission)){
			return false;
		}

		return sourcePtr->GetObjectData(objectId, dataPtr, paramsPtr);
	}

protected:
	istd::IChangeableUniquePtr CreateObjectInstance(const QByteArray&) const override
	{
		return new imtauth::CUserInfo;
	}
};


// "system" is a system document, also after its removal, as the bindings of a database keep it
class CSystemDocumentCollectionComp: public CCacheCollectionComp
{
public:
	typedef CCacheCollectionComp BaseClass;
	I_BEGIN_COMPONENT(CSystemDocumentCollectionComp)
	I_END_COMPONENT

	bool isReadable = true;

	Ids GetElementIds(int /*offset*/, int /*count*/, const iprm::IParamsSet* selectionParamsPtr, ilog::IMessageConsumer* logPtr) const override
	{
		if (!isReadable){
			if (logPtr != nullptr){
				logPtr->AddMessage(ilog::IMessageConsumer::MessagePtr(new ilog::CMessage(istd::IInformationProvider::IC_ERROR, 0, "The collection could not be read", "Test")));
			}

			return Ids();
		}

		iprm::TParamsPtr<imtauth::ITenantFilterParam> tenantFilterPtr(selectionParamsPtr, "TenantFilter", false);
		iprm::TParamsPtr<imtcol::IObjectIdFilter> objectIdFilterPtr(selectionParamsPtr, imtcol::IObjectIdFilter::PARAM_ID, false);
		if (!tenantFilterPtr.IsValid() || !objectIdFilterPtr.IsValid()){
			return Ids();
		}

		const bool isSystemSelected = tenantFilterPtr->GetTenantId() == imtbase::s_systemTenantId.toByteArray()
					&& tenantFilterPtr->GetFilterMode() == imtauth::TFM_INCLUDE;

		if (!isSystemSelected || !objectIdFilterPtr->GetObjectIds().contains("system")){
			return Ids();
		}

		return Ids{QByteArray("system")};
	}
};


class CRemovalSharesComp: public imod::TModelWrap<imtauth::CDocumentShareManagerComp>
{
public:
	typedef imod::TModelWrap<imtauth::CDocumentShareManagerComp> BaseClass;
	I_BEGIN_COMPONENT(CRemovalSharesComp)
		I_REGISTER_INTERFACE(imod::IModel);
	I_END_COMPONENT

	imtauth::IDocumentShareInfo::AccessLevel GetEffectiveAccessLevel(
				const QByteArray& entityId, const imtauth::ITenantFilterParam& filter) const override
	{
		return entityId == "shared" && filter.GetTenantId() == "recipient"
					? imtauth::IDocumentShareInfo::DAL_VIEW : imtauth::IDocumentShareInfo::DAL_NONE;
	}
};


class CCachePublisherComp: public imtservergql::CObjectCollectionChangeNotifierComp
{
public:
	std::atomic<int> registrations{0};
	std::atomic<int> removals{0};

	const imtgql::IGqlContext* RegisteredContext() const
	{
		QMutexLocker locker(&m_mutex);
		return m_registeredSubscribers.isEmpty() ? nullptr : m_registeredSubscribers.first().gqlRequest.GetRequestContext();
	}

	bool RegisterSubscription(const QByteArray& id, const imtgql::CGqlRequest& request, const imthttp::IRequest& networkRequest, QString& error) override
	{
		++registrations;
		return CObjectCollectionChangeNotifierComp::RegisterSubscription(id, request, networkRequest, error);
	}

	bool UnregisterSubscription(const QByteArray& connectionId, const QByteArray& id) override
	{
		++removals;
		return CObjectCollectionChangeNotifierComp::UnregisterSubscription(connectionId, id);
	}
};


// In-process transport only; publisher, subscription decoder and cache remain production components.
class CCacheSubscriptionManagerComp: public icomp::CComponentBase, virtual public imtclientgql::IGqlSubscriptionManager
{
public:
	typedef icomp::CComponentBase BaseClass;
	I_BEGIN_COMPONENT(CCacheSubscriptionManagerComp)
		I_REGISTER_INTERFACE(imtclientgql::IGqlSubscriptionManager);
	I_END_COMPONENT

	imtclientgql::IGqlSubscriptionClient* clientPtr = nullptr;
	QByteArray commandId;

	QByteArray RegisterSubscription(const imtgql::IGqlRequest& request, imtclientgql::IGqlSubscriptionClient& client) override
	{
		commandId = request.GetCommandId();
		clientPtr = &client;
		return "subscription";
	}

	bool UnregisterSubscription(const QByteArray&, const imtclientgql::IGqlSubscriptionClient&) override
	{
		clientPtr = nullptr;
		return true;
	}

	imtclientgql::IGqlSubscriptionClient::SubscriptionStatus GetSubscriptionStatus(const QByteArray&) const override
	{
		return imtclientgql::IGqlSubscriptionClient::SS_IN_REGISTRATION;
	}
};


class CObservableCacheComp: public imod::TModelWrap<imtbase::CCachedObjectCollectionComp>
{
public:
	typedef imod::TModelWrap<imtbase::CCachedObjectCollectionComp> BaseClass;
	I_BEGIN_COMPONENT(CObservableCacheComp)
		I_REGISTER_INTERFACE(imod::IModel);
	I_END_COMPONENT
};


struct CSubscriptionFixture
{
	icomp::TSimSharedComponentPtr<CCredentialContextComp> creator;
	icomp::TSimSharedComponentPtr<CSubscriptionControllerComp> controller;
	icomp::TSimSharedComponentPtr<imtservergql::CAccessChangePublisherComp> accessChanges;
	icomp::TSimSharedComponentPtr<CResponseDispatcherComp> dispatcher;
	// A model of the access: a collection the authorization reads, changed when the access changes
	icomp::TSimSharedComponentPtr<CAccessModelComp> users;
	icomp::TSimSharedComponentPtr<COrganizationModelComp> organizations;
	// The users as the servlet knows them, apart from the model above of which it knows nothing
	icomp::TSimSharedComponentPtr<COrganizationModelComp> userRecords;
	icomp::TSimSharedComponentPtr<CObservableTokenManagerComp> serverTokens;
	icomp::TSimSharedComponentPtr<CTokenReceiverComp> receiver;
	icomp::TSimSharedComponentPtr<CTestableWebSocketServlet> servlet;
	imthttp::CWebSocketProtocolEngineComp engine;
	imthttp::CWebSocketRequest request{engine};
	imthttp::CWebSocketRequest otherRequest{engine};

	explicit CSubscriptionFixture(int maxCheckInterval = 1, int gracePeriod = 60,
				const icomp::TSimSharedComponentPtr<CCachePublisherComp>* publisherPtr = nullptr,
				const icomp::TSimSharedComponentPtr<CObservableCacheComp>* cachePtr = nullptr,
				bool isUndeclaredChannelDenied = false)
	{
		request.SetConnectionId("connection");
		otherRequest.SetConnectionId("otherConnection");
		creator->access = 1;
		creator->InitComponent();
		controller->InitComponent();
		dispatcher->InitComponent();
		accessChanges->SetRef("RequestManager", dispatcher);
		accessChanges->InsertMultiAttr("CommandIds", QByteArray("OnAccessChanged"));
		accessChanges->InitComponent();
		users->InitComponent();
		organizations->InitComponent();
		userRecords->InitComponent();
		serverTokens->InitComponent();
		receiver->managerPtr = &*serverTokens;
		receiver->InitComponent();
		servlet->SetRef("ServerTokenReceiver", receiver);
		servlet->SetRef("GqlContextCreator", creator);
		servlet->SetRef("RequestManager", dispatcher);
		servlet->InsertMultiRef("GqlSubscriberControllers", accessChanges);
		if (publisherPtr != nullptr){
			servlet->InsertMultiRef("GqlSubscriberControllers", *publisherPtr);
		}
		else{
			servlet->InsertMultiRef("GqlSubscriberControllers", controller);
		}
		servlet->InsertMultiRef("AccessModels", users);
		servlet->InsertMultiRef("AccessModels", organizations);
		servlet->SetRef("OrganizationModel", organizations);
		servlet->InsertMultiRef("AccessModels", userRecords);
		servlet->SetRef("UserModel", userRecords);
		if (cachePtr != nullptr){
			servlet->InsertMultiRef("AccessModels", *cachePtr);
		}
		servlet->SetIntAttr("MaxCheckInterval", maxCheckInterval);
		servlet->SetIntAttr("GracePeriod", gracePeriod);
		servlet->SetIntAttr("AccessCheckTimeout", 300);
		servlet->SetBoolAttr("DenyAnonymousSubscriptions", isUndeclaredChannelDenied);
		servlet->SetBoolAttr("DenyUndeclaredUserSubscriptions", isUndeclaredChannelDenied);
		servlet->InitComponent();
		Prepare(request, "subscription", "user-credential");
		Prepare(otherRequest, "other", "user-credential-2");
	}

	static void Prepare(imthttp::CWebSocketRequest& webSocketRequest, const QString& subscriptionId, const QString& token, const QString& commandId = QStringLiteral("changed"))
	{
		webSocketRequest.SetMethodType(imthttp::CWebSocketRequest::MT_START);
		QJsonObject headers;
		headers.insert(QString::fromUtf8(imtbase::s_authenticationTokenHeaderId), token);
		headers.insert(QString::fromUtf8(imtbase::s_serverTokenHeaderId), "server-credential");
		QJsonObject message;
		message.insert("id", subscriptionId);
		message.insert("type", "start");
		message.insert("headers", headers);
		message.insert("payload", QJsonObject{{"query", QStringLiteral("subscription { %1 { id } }").arg(commandId)}});
		webSocketRequest.SetBody(QJsonDocument(message).toJson());
	}

	// The access changed at the authorization server
	void ChangeAccess()
	{
		istd::CChangeNotifier notifier(&users->collection);
	}

	QByteArrayList DroppedCodes()
	{
		QMutexLocker locker(&servlet->errorMutex);
		return servlet->droppedCodes;
	}
};


// Lets a check go on when released; a check left waiting is released at the end
class CCheckGate
{
public:
	~CCheckGate() { m_semaphore.release(1000); }
	void Wait() { m_semaphore.tryAcquire(1, 10000); }
	void Release() { m_semaphore.release(1000); }

private:
	QSemaphore m_semaphore;
};


} // namespace


void CWebSocketCredentialsTest::RegistrationWithoutChange()
{
	CSubscriptionFixture fixture;
	fixture.servlet->RegisterSubscription(fixture.request);
	QVERIFY2(fixture.servlet->error.isEmpty(), fixture.servlet->error.constData());
	QVERIFY(fixture.servlet->response.contains("start_ack"));

	// Registered with the access read for it, as a new subscription; nothing from the cache of the requests
	QCOMPARE(fixture.creator->newChecks.load(), 1);
	QCOMPARE(fixture.creator->establishedChecks.load(), 0);
	QCOMPARE(fixture.creator->requestContexts.load(), 0);
	QCOMPARE(fixture.controller->registrations.load(), 1);
	QCOMPARE(fixture.controller->removals.load(), 0);
}


void CWebSocketCredentialsTest::AcknowledgementFollowsTheDialect_data()
{
	QTest::addColumn<QString>("type");
	QTest::addColumn<QString>("subprotocol");
	QTest::addColumn<bool>("isConfirmedLater");
	QTest::addColumn<bool>("isAcknowledged");

	QTest::newRow("imtcore-start") << "start" << "" << false << true;
	QTest::newRow("imtcore-start of a forwarded channel") << "start" << "" << true << false;
	QTest::newRow("graphql-ws-start") << "start" << "graphql-ws" << false << false;
	QTest::newRow("graphql-transport-ws-subscribe") << "subscribe" << "graphql-transport-ws" << false << false;
	QTest::newRow("subscribe-without-subprotocol") << "subscribe" << "" << false << false;
}


// The ImtCore clients get start_ack; graphql-ws and graphql-transport-ws clients only a refusal, an accepted start is silent.
// A forwarded channel confirms the start itself
void CWebSocketCredentialsTest::AcknowledgementFollowsTheDialect()
{
	QFETCH(QString, type);
	QFETCH(QString, subprotocol);
	QFETCH(bool, isConfirmedLater);
	QFETCH(bool, isAcknowledged);

	CSubscriptionFixture fixture;
	fixture.controller->isConfirmedLater = isConfirmedLater;
	QJsonObject message = QJsonDocument::fromJson(fixture.request.GetBody()).object();
	message.insert("type", type);
	fixture.request.SetBody(QJsonDocument(message).toJson());
	fixture.request.SetSubprotocol(subprotocol);

	fixture.servlet->RegisterSubscription(fixture.request);

	QVERIFY2(fixture.servlet->error.isEmpty(), fixture.servlet->error.constData());
	QCOMPARE(fixture.controller->registrations.load(), 1);
	QCOMPARE(fixture.controller->removals.load(), 0);
	QCOMPARE(fixture.servlet->response.contains("start_ack"), isAcknowledged);
	QCOMPARE(fixture.servlet->response.isEmpty(), !isAcknowledged);
}


void CWebSocketCredentialsTest::RefusedCredentialsAreNotRegistered_data()
{
	QTest::addColumn<int>("state");
	QTest::addColumn<int>("refusal");
	QTest::addColumn<QByteArray>("prefix");
	QTest::newRow("revoked") << int(Creator::AS_DENIED) << int(Creator::CCS_FORBIDDEN) << QByteArray("Forbidden: ");
	QTest::newRow("expired-access-token") << int(Creator::AS_DENIED) << int(Creator::CCS_UNAUTHORIZED) << QByteArray("Unauthorized: ");
	QTest::newRow("unavailable") << int(Creator::AS_UNAVAILABLE) << int(Creator::CCS_FORBIDDEN) << QByteArray("Credential refused");
	QTest::newRow("always-stale") << int(Creator::AS_STALE) << int(Creator::CCS_FORBIDDEN) << QByteArray("The access kept changing");
}


void CWebSocketCredentialsTest::RefusedCredentialsAreNotRegistered()
{
	QFETCH(int, state);
	QFETCH(int, refusal);
	QFETCH(QByteArray, prefix);
	CSubscriptionFixture fixture;
	fixture.creator->renewState = state;
	fixture.creator->refusal = refusal;
	fixture.servlet->RegisterSubscription(fixture.request);

	// Not even for a moment: the publisher never sees it, so it never pushes to it
	QCOMPARE(fixture.controller->registrations.load(), 0);
	QVERIFY(fixture.servlet->response.isEmpty());
	QVERIFY2(fixture.servlet->error.startsWith(prefix), fixture.servlet->error.constData());
	if (state == Creator::AS_STALE){
		// Repeated until the timeout, not a fixed number of times
		QVERIFY2(fixture.creator->newChecks.load() > 3, QByteArray::number(fixture.creator->newChecks.load()).constData());
	}
	else{
		QCOMPARE(fixture.creator->newChecks.load(), 1);
	}
}


void CWebSocketCredentialsTest::AccessChangesLongerThanThreeChecksAreWaitedOut()
{
	CSubscriptionFixture fixture;
	fixture.creator->staleNewChecks = 5;
	fixture.servlet->RegisterSubscription(fixture.request);
	QVERIFY2(fixture.servlet->error.isEmpty(), fixture.servlet->error.constData());
	QVERIFY(fixture.servlet->response.contains("start_ack"));
	QCOMPARE(fixture.controller->registrations.load(), 1);
	QCOMPARE(fixture.creator->newChecks.load(), 6);
}


void CWebSocketCredentialsTest::RegistrationRollback_data()
{
	QTest::addColumn<int>("failure");
	QTest::newRow("denied") << 0;
	QTest::newRow("unavailable") << 1;
	QTest::newRow("access-changed") << 2;
	QTest::newRow("always-stale") << 3;
}


void CWebSocketCredentialsTest::RegistrationRollback()
{
	QFETCH(int, failure);
	CSubscriptionFixture fixture;
	fixture.controller->onRegister = [&](){
		++fixture.creator->generation;
		if (failure == 0){
			fixture.creator->renewState = Creator::AS_DENIED;
		}
		else if (failure == 1){
			fixture.creator->renewState = Creator::AS_UNAVAILABLE;
		}
		else if (failure == 2){
			--fixture.creator->access;
		}
		else{
			fixture.creator->renewState = Creator::AS_STALE;
		}
	};
	fixture.servlet->RegisterSubscription(fixture.request);
	QCOMPARE(fixture.controller->registrations.load(), 1);
	QCOMPARE(fixture.controller->removals.load(), 1);
	QVERIFY(!fixture.servlet->error.isEmpty());
	QVERIFY(fixture.servlet->response.isEmpty());
	if (failure == 3){
		QVERIFY(fixture.creator->newChecks.load() > 1 + 3);
	}
	else{
		QCOMPARE(fixture.creator->newChecks.load(), 2);
	}
}


void CWebSocketCredentialsTest::RegistrationKeptWithSameAccess()
{
	CSubscriptionFixture fixture;
	fixture.controller->onRegister = [&](){ ++fixture.creator->generation; };
	fixture.servlet->RegisterSubscription(fixture.request);
	QVERIFY2(fixture.servlet->error.isEmpty(), fixture.servlet->error.constData());
	QVERIFY(fixture.servlet->response.contains("start_ack"));
	QCOMPARE(fixture.creator->newChecks.load(), 2);
	QCOMPARE(fixture.controller->removals.load(), 0);
}


void CWebSocketCredentialsTest::CheckOfSubscription_data()
{
	QTest::addColumn<int>("state");
	QTest::addColumn<bool>("changed");
	QTest::addColumn<bool>("dropped");
	QTest::newRow("same-access") << int(Creator::AS_CONFIRMED) << false << false;
	QTest::newRow("access-changed") << int(Creator::AS_CONFIRMED) << true << true;
	QTest::newRow("denied") << int(Creator::AS_DENIED) << false << true;
	QTest::newRow("unavailable") << int(Creator::AS_UNAVAILABLE) << true << false;
	QTest::newRow("stale") << int(Creator::AS_STALE) << true << false;
}


void CWebSocketCredentialsTest::CheckOfSubscription()
{
	QFETCH(int, state);
	QFETCH(bool, changed);
	QFETCH(bool, dropped);
	CSubscriptionFixture fixture;
	fixture.servlet->RegisterSubscription(fixture.request);
	QVERIFY(fixture.servlet->response.contains("start_ack"));

	fixture.creator->renewState = state;
	if (changed){
		--fixture.creator->access;
	}

	// An established subscription is checked as one: an expired access token may hold there
	if (dropped){
		QTRY_COMPARE_WITH_TIMEOUT(fixture.controller->removals.load(), 1, 5000);
	}
	else{
		QTRY_VERIFY_WITH_TIMEOUT(fixture.creator->establishedChecks.load() >= 1, 5000);
		QTest::qWait(300);
		QCOMPARE(fixture.controller->removals.load(), 0);
	}
	QVERIFY(fixture.creator->establishedChecks.load() >= 1);
	QCOMPARE(fixture.creator->newChecks.load(), 1);
}


void CWebSocketCredentialsTest::AnonymousSubscription()
{
	CSubscriptionFixture fixture;
	fixture.request.SetBody(R"({"id":"subscription","type":"start","payload":{"query":"subscription { changed { id } }"}})");
	fixture.controller->onRegister = [&](){ ++fixture.creator->generation; };
	fixture.servlet->RegisterSubscription(fixture.request);
	QVERIFY(fixture.servlet->error.isEmpty());
	QVERIFY(fixture.servlet->response.contains("start_ack"));
	QCOMPARE(fixture.creator->requestContexts.load(), 1);
	QTest::qWait(1200);
	QCOMPARE(fixture.creator->Checks(), 0);

	// A channel that declares no subscriber refuses for good, with the code that says so
	CSubscriptionFixture closedFixture(1, 60, nullptr, nullptr, true);
	closedFixture.controller->isDeclared = false;
	closedFixture.servlet->RegisterSubscription(closedFixture.request);
	QVERIFY(!closedFixture.servlet->error.isEmpty());
	QCOMPARE(closedFixture.servlet->errorCode, imtservergql::s_subscriptionForbiddenCode);
	QCOMPARE(closedFixture.controller->registrations.load(), 0);
}


void CWebSocketCredentialsTest::RegistrationRefusalIsTyped_data()
{
	QTest::addColumn<int>("state");
	QTest::addColumn<int>("refusal");
	QTest::addColumn<QByteArray>("code");

	QTest::newRow("unavailable") << int(Creator::AS_UNAVAILABLE) << int(Creator::CCS_INTERNAL_ERROR) << imtservergql::s_subscriptionAuthorizationUnavailableCode;
	QTest::newRow("unauthorized") << int(Creator::AS_DENIED) << int(Creator::CCS_UNAUTHORIZED) << imtservergql::s_subscriptionUnauthorizedCode;
	QTest::newRow("forbidden") << int(Creator::AS_DENIED) << int(Creator::CCS_FORBIDDEN) << imtservergql::s_subscriptionSessionForbiddenCode;
}


void CWebSocketCredentialsTest::RegistrationRefusalIsTyped()
{
	QFETCH(int, state);
	QFETCH(int, refusal);
	QFETCH(QByteArray, code);

	// A client subscribing again after an unavailable authorization is told the same, not a refusal
	CSubscriptionFixture fixture;
	fixture.creator->renewState = state;
	fixture.creator->refusal = refusal;
	fixture.servlet->RegisterSubscription(fixture.request);

	QCOMPARE(fixture.servlet->errorCode, code);
	QCOMPARE(fixture.controller->registrations.load(), 0);
}


void CWebSocketCredentialsTest::NoCheckWithoutChangeBeforeTheControl()
{
	CSubscriptionFixture fixture(300);
	fixture.servlet->RegisterSubscription(fixture.request);
	QVERIFY(fixture.servlet->response.contains("start_ack"));

	QTest::qWait(1500);
	QCOMPARE(fixture.creator->establishedChecks.load(), 0);
}


void CWebSocketCredentialsTest::ChangeOfTheAccessChecksAgain()
{
	CSubscriptionFixture fixture(300);
	fixture.servlet->RegisterSubscription(fixture.request);
	--fixture.creator->access;

	fixture.ChangeAccess();
	QTRY_COMPARE_WITH_TIMEOUT(fixture.controller->removals.load(), 1, 2000);
	QTRY_COMPARE_WITH_TIMEOUT(fixture.DroppedCodes(), QByteArrayList{imtservergql::s_subscriptionPermissionsChangedCode}, 1000);

	// The client tells the end of the accepted subscription from the answer to a later start
	fixture.creator->renewState = imtgql::IGqlContextCreator::AS_DENIED;
	fixture.servlet->RegisterSubscription(fixture.request);
	QCOMPARE(fixture.servlet->endedFlags, QList<bool>({true, false}));
}


// The channel of the changes of the access is told a granted and a taken permission, and is not ended by the narrowing
void CWebSocketCredentialsTest::AccessChangeIsToldBothWays()
{
	CSubscriptionFixture fixture(300);
	CSubscriptionFixture::Prepare(fixture.request, "access", "user-credential", "OnAccessChanged");
	fixture.servlet->RegisterSubscription(fixture.request);
	QVERIFY(fixture.servlet->response.contains("start_ack"));

	fixture.dispatcher->acceptResponses = false;
	++fixture.creator->access;
	fixture.ChangeAccess();
	QTRY_COMPARE_WITH_TIMEOUT(fixture.dispatcher->responses.load(), 1, 2000);

	// No new grant: the unaccepted notification is still due at the next check.
	fixture.dispatcher->acceptResponses = true;
	fixture.ChangeAccess();
	QTRY_COMPARE_WITH_TIMEOUT(fixture.dispatcher->responses.load(), 2, 2000);

	fixture.creator->access = 0;
	fixture.ChangeAccess();
	QTRY_COMPARE_WITH_TIMEOUT(fixture.dispatcher->responses.load(), 3, 2000);
	QVERIFY(fixture.DroppedCodes().isEmpty());

	// Told against the access of the last message, not of the registration
	++fixture.creator->access;
	fixture.ChangeAccess();
	QTRY_COMPARE_WITH_TIMEOUT(fixture.dispatcher->responses.load(), 4, 2000);
}


void CWebSocketCredentialsTest::SameAccessIsNotTold()
{
	CSubscriptionFixture fixture(300);
	CSubscriptionFixture::Prepare(fixture.request, "access", "user-credential", "OnAccessChanged");
	fixture.servlet->RegisterSubscription(fixture.request);
	const int checks = fixture.creator->establishedChecks.load();

	fixture.ChangeAccess();
	QTRY_VERIFY_WITH_TIMEOUT(fixture.creator->establishedChecks.load() > checks, 2000);
	QTest::qWait(200);
	QCOMPARE(fixture.dispatcher->responses.load(), 0);
}


void CWebSocketCredentialsTest::ChangeOfAUserChecksItsSubscriptionsOnly()
{
	CSubscriptionFixture fixture(300);
	fixture.creator->userOfToken.insert("user-credential-2", "other-user");
	fixture.servlet->RegisterSubscription(fixture.request);
	QVERIFY(fixture.servlet->response.contains("start_ack"));
	fixture.servlet->RegisterSubscription(fixture.otherRequest);
	QVERIFY(fixture.servlet->response.contains("start_ack"));

	QMutex mutex;
	QByteArrayList checkedTokens;
	fixture.creator->duringCheck = [&mutex, &checkedTokens](const imtgql::IGqlContext::Headers& headers){
		QMutexLocker locker(&mutex);
		checkedTokens << headers.value(imtbase::s_authenticationTokenHeaderId);
	};
	auto changeObject = [&fixture](const QByteArray& objectId){
		istd::IChangeable::ChangeSet changeSet(imtbase::IObjectCollection::CF_OBJECT_DATA_CHANGED);
		changeSet.SetChangeInfo(imtbase::IObjectCollection::CN_OBJECT_DATA_CHANGED, objectId);
		istd::CChangeNotifier notifier(&fixture.users->collection, &changeSet);
	};

	// The data of a subscribed user: its subscriptions only
	changeObject("other-user");
	QTRY_COMPARE_WITH_TIMEOUT(fixture.creator->establishedChecks.load(), 1, 2000);
	QTest::qWait(500);
	{
		QMutexLocker locker(&mutex);
		QCOMPARE(checkedTokens, QByteArrayList{"user-credential-2"});
	}

	// An object that is no subscribed user, a role for example: everybody
	changeObject("role");
	QTRY_COMPARE_WITH_TIMEOUT(fixture.creator->establishedChecks.load(), 3, 2000);
	QCOMPARE(fixture.controller->removals.load(), 0);
}


void CWebSocketCredentialsTest::ChangeOfAnOrganizationChecksItsSubscriptionsOnly()
{
	CSubscriptionFixture fixture(300);
	fixture.creator->tenantOfToken.insert("user-credential", "tenant");
	fixture.creator->tenantOfToken.insert("user-credential-2", "other-tenant");
	fixture.servlet->RegisterSubscription(fixture.request);
	QVERIFY(fixture.servlet->response.contains("start_ack"));
	fixture.servlet->RegisterSubscription(fixture.otherRequest);
	QVERIFY(fixture.servlet->response.contains("start_ack"));

	QMutex mutex;
	QByteArrayList checkedTokens;
	fixture.creator->duringCheck = [&mutex, &checkedTokens](const imtgql::IGqlContext::Headers& headers){
		QMutexLocker locker(&mutex);
		checkedTokens << headers.value(imtbase::s_authenticationTokenHeaderId);
	};
	auto changeOrganization = [&fixture](const QByteArray& tenantId){
		istd::IChangeable::ChangeSet changeSet(imtbase::IObjectCollection::CF_OBJECT_DATA_CHANGED);
		if (!tenantId.isEmpty()){
			changeSet.SetChangeInfo(imtbase::IObjectCollection::CN_OBJECT_DATA_CHANGED, tenantId);
		}
		imtbase::CObjectCollection* collectionPtr = &*fixture.organizations;
		istd::CChangeNotifier notifier(collectionPtr, &changeSet);
	};

	// Nobody works in it here
	changeOrganization("third-tenant");
	QTest::qWait(500);
	QCOMPARE(fixture.creator->establishedChecks.load(), 0);

	changeOrganization("other-tenant");
	QTRY_COMPARE_WITH_TIMEOUT(fixture.creator->establishedChecks.load(), 1, 2000);
	QTest::qWait(500);
	{
		QMutexLocker locker(&mutex);
		QCOMPARE(checkedTokens, QByteArrayList{"user-credential-2"});
	}

	// Not told which one: everybody
	changeOrganization(QByteArray());
	QTRY_COMPARE_WITH_TIMEOUT(fixture.creator->establishedChecks.load(), 3, 2000);

	// A user without subscriptions concerns nobody, a connected one its own only
	auto changeUser = [&fixture](const QByteArray& userId){
		istd::IChangeable::ChangeSet changeSet(imtbase::IObjectCollection::CF_OBJECT_DATA_CHANGED);
		changeSet.SetChangeInfo(imtbase::IObjectCollection::CN_OBJECT_DATA_CHANGED, userId);
		imtbase::CObjectCollection* collectionPtr = &*fixture.userRecords;
		istd::CChangeNotifier notifier(collectionPtr, &changeSet);
	};
	changeUser("offline-user");
	QTest::qWait(500);
	QCOMPARE(fixture.creator->establishedChecks.load(), 3);
	changeUser("user");
	QTRY_COMPARE_WITH_TIMEOUT(fixture.creator->establishedChecks.load(), 5, 2000);
	QCOMPARE(fixture.controller->removals.load(), 0);
}


void CWebSocketCredentialsTest::PassedSessionDeadlineIsNotUnknown()
{
	CSubscriptionFixture fixture(300);
	fixture.creator->sessionExpiresAt = QDateTime::currentDateTimeUtc().addSecs(-60);
	fixture.servlet->RegisterSubscription(fixture.request);
	QCOMPARE(fixture.controller->registrations.load(), 1);
	QTRY_COMPARE_WITH_TIMEOUT(fixture.creator->establishedChecks.load(), 1, 12000);
}


void CWebSocketCredentialsTest::ChangesDuringACheckCoalesce()
{
	CSubscriptionFixture fixture(300);
	CCheckGate gate;
	fixture.creator->duringCheck = [&gate](const imtgql::IGqlContext::Headers&){ gate.Wait(); };
	fixture.servlet->RegisterSubscription(fixture.request);

	fixture.ChangeAccess();
	QTRY_COMPARE_WITH_TIMEOUT(fixture.creator->establishedChecks.load(), 1, 2000);

	// Changes during the check: one check after it, not one for each
	for (int index = 0; index < 20; ++index){
		fixture.ChangeAccess();
	}
	fixture.creator->duringCheck = nullptr;
	gate.Release();
	QTRY_COMPARE_WITH_TIMEOUT(fixture.creator->establishedChecks.load(), 2, 2000);
	QTest::qWait(500);
	QCOMPARE(fixture.creator->establishedChecks.load(), 2);
	QCOMPARE(fixture.controller->removals.load(), 0);
}


void CWebSocketCredentialsTest::CheckDoesNotTriggerItself()
{
	// A check reads through the model of the access: reading is no change of the access
	CSubscriptionFixture fixture(300);
	imtbase::IObjectCollection& users = fixture.users->collection;
	fixture.creator->duringCheck = [&users](const imtgql::IGqlContext::Headers&){
		users.GetElementIds();
		imtbase::IObjectCollection::DataPtr dataPtr;
		users.GetObjectData("user", dataPtr);
	};
	fixture.servlet->RegisterSubscription(fixture.request);

	fixture.ChangeAccess();
	QTRY_COMPARE_WITH_TIMEOUT(fixture.creator->establishedChecks.load(), 1, 2000);
	QTest::qWait(1500);
	QCOMPARE(fixture.creator->establishedChecks.load(), 1);
}


void CWebSocketCredentialsTest::GraceEndsAsTemporarilyUnavailable()
{
	CSubscriptionFixture fixture(300, 1);
	fixture.servlet->RegisterSubscription(fixture.request);
	fixture.creator->renewState = Creator::AS_UNAVAILABLE;

	fixture.ChangeAccess();
	QTRY_COMPARE_WITH_TIMEOUT(fixture.creator->establishedChecks.load(), 1, 2000);
	QTest::qWait(600);
	QCOMPARE(fixture.controller->removals.load(), 0);

	// Not a refusal: the client subscribes again later
	QTRY_COMPARE_WITH_TIMEOUT(fixture.controller->removals.load(), 1, 2000);
	QTRY_COMPARE_WITH_TIMEOUT(fixture.DroppedCodes(), QByteArrayList{imtservergql::s_subscriptionAuthorizationUnavailableCode}, 1000);
}


void CWebSocketCredentialsTest::HungCheckHoldsBackNothing()
{
	CSubscriptionFixture fixture(300, 1);
	CCheckGate gate;
	fixture.creator->duringCheck = [&gate](const imtgql::IGqlContext::Headers& headers){
		if (headers.value(imtbase::s_authenticationTokenHeaderId) == "user-credential"){
			gate.Wait();
		}
	};
	fixture.servlet->RegisterSubscription(fixture.request);
	fixture.servlet->RegisterSubscription(fixture.otherRequest);
	QCOMPARE(fixture.controller->registrations.load(), 2);

	// The other credentials are checked meanwhile; the hung check ends its subscription at the end of the grace period
	fixture.ChangeAccess();
	QTRY_COMPARE_WITH_TIMEOUT(fixture.creator->establishedChecks.load(), 2, 2000);
	QTRY_COMPARE_WITH_TIMEOUT(fixture.controller->removals.load(), 1, 3000);
	QTRY_COMPARE_WITH_TIMEOUT(fixture.DroppedCodes(), QByteArrayList{imtservergql::s_subscriptionAuthorizationUnavailableCode}, 1000);

	// Its late answer changes nothing
	gate.Release();
	QTest::qWait(500);
	QCOMPARE(fixture.controller->removals.load(), 1);
	QCOMPARE(fixture.DroppedCodes(), QByteArrayList{imtservergql::s_subscriptionAuthorizationUnavailableCode});
}


void CWebSocketCredentialsTest::RemovalDuringACheck()
{
	CSubscriptionFixture fixture(300);
	CCheckGate gate;
	fixture.creator->duringCheck = [&gate](const imtgql::IGqlContext::Headers&){ gate.Wait(); };
	fixture.servlet->RegisterSubscription(fixture.request);
	++fixture.creator->access;

	fixture.ChangeAccess();
	QTRY_COMPARE_WITH_TIMEOUT(fixture.creator->establishedChecks.load(), 1, 2000);

	// The client goes away during the check: its answer is not used, nothing is sent to a gone request
	fixture.servlet->OnRequestDestroyed(&fixture.request);
	gate.Release();
	QTest::qWait(500);
	QCOMPARE(fixture.controller->removals.load(), 0);
	QVERIFY(fixture.DroppedCodes().isEmpty());
}


void CWebSocketCredentialsTest::LateAnswerAfterSubscribingAgain()
{
	CSubscriptionFixture fixture(300);
	CCheckGate gate;
	fixture.creator->duringCheck = [&gate](const imtgql::IGqlContext::Headers&){ gate.Wait(); };
	fixture.servlet->RegisterSubscription(fixture.request);

	// A check reads the access, then waits for the network
	fixture.ChangeAccess();
	QTRY_COMPARE_WITH_TIMEOUT(fixture.creator->establishedChecks.load(), 1, 2000);

	// Meanwhile the client goes away and subscribes again with the same credentials, its access changed
	--fixture.creator->access;
	fixture.servlet->OnRequestDestroyed(&fixture.request);
	fixture.servlet->RegisterSubscription(fixture.request);
	QCOMPARE(fixture.controller->registrations.load(), 2);

	// The answer of the earlier check is not the one of the new subscription
	fixture.creator->duringCheck = nullptr;
	gate.Release();
	QTest::qWait(500);
	QCOMPARE(fixture.controller->removals.load(), 0);
	QVERIFY(fixture.DroppedCodes().isEmpty());
}


void CWebSocketCredentialsTest::ExhaustedPoolHoldsBackNothing()
{
	CSubscriptionFixture fixture(300, 2);
	CCheckGate gate;
	const auto isHung = [](const imtgql::IGqlContext::Headers& headers){
		return headers.value(imtbase::s_authenticationTokenHeaderId) != "user-credential-5";
	};
	fixture.creator->duringCheck = [&gate, isHung](const imtgql::IGqlContext::Headers& headers){
		if (isHung(headers)){
			gate.Wait();
		}
	};
	fixture.creator->isUnavailable = isHung;

	std::vector<std::unique_ptr<imthttp::CWebSocketRequest>> requests;
	const auto subscribe = [&fixture, &requests](int index){
		requests.push_back(std::make_unique<imthttp::CWebSocketRequest>(fixture.engine));
		// Every subscription on its own socket: the server gives each request the ID of its connection
		requests.back()->SetConnectionId("connection-" + QByteArray::number(index));
		CSubscriptionFixture::Prepare(*requests.back(), QStringLiteral("subscription-%1").arg(index), QStringLiteral("user-credential-%1").arg(index));
		fixture.servlet->RegisterSubscription(*requests.back());
	};
	for (int index = 1; index <= 4; ++index){
		subscribe(index);
	}

	// Four checks hold every thread of the pool
	fixture.ChangeAccess();
	QTRY_COMPARE_WITH_TIMEOUT(fixture.creator->establishedChecks.load(), 4, 2000);

	// The fifth waits for a thread; the four running are not checked twice
	subscribe(5);
	QCOMPARE(fixture.controller->registrations.load(), 5);
	fixture.ChangeAccess();
	QTest::qWait(300);
	QCOMPARE(fixture.creator->establishedChecks.load(), 4);
	QCOMPARE(fixture.creator->maxRunningChecks.load(), 4);

	// Their requests time out: the threads are free again, the fifth is checked and confirmed
	gate.Release();
	QTRY_COMPARE_WITH_TIMEOUT(fixture.creator->establishedChecks.load(), 5, 2000);

	// The four could not be confirmed: they end with their grace period, the fifth stays
	QTRY_COMPARE_WITH_TIMEOUT(fixture.controller->removals.load(), 4, 4000);
	QTest::qWait(300);
	QCOMPARE(fixture.controller->removals.load(), 4);
	QTRY_COMPARE_WITH_TIMEOUT(fixture.DroppedCodes(), QByteArrayList(4, imtservergql::s_subscriptionAuthorizationUnavailableCode), 1000);

	fixture.creator->isUnavailable = nullptr;
	fixture.creator->duringCheck = nullptr;
}


void CWebSocketCredentialsTest::StopWithChecksRunning()
{
	auto fixturePtr = std::make_unique<CSubscriptionFixture>(300);
	CCheckGate gate;
	fixturePtr->creator->duringCheck = [&gate](const imtgql::IGqlContext::Headers&){ gate.Wait(); };
	fixturePtr->servlet->RegisterSubscription(fixturePtr->request);
	fixturePtr->servlet->RegisterSubscription(fixturePtr->otherRequest);

	// Many changes during the checks: still one check of each set at a time
	fixturePtr->ChangeAccess();
	QTRY_COMPARE_WITH_TIMEOUT(fixturePtr->creator->establishedChecks.load(), 2, 2000);
	for (int index = 0; index < 20; ++index){
		fixturePtr->ChangeAccess();
	}
	QTest::qWait(200);
	QCOMPARE(fixturePtr->creator->establishedChecks.load(), 2);
	QCOMPARE(fixturePtr->creator->maxRunningChecks.load(), 2);

	// The server stops while the checks wait for the network: it stops once their requests end, they touch nothing afterwards
	std::thread releaser([&gate](){
		std::this_thread::sleep_for(std::chrono::milliseconds(500));
		gate.Release();
	});
	auto creator = fixturePtr->creator;
	auto controller = fixturePtr->controller;
	QElapsedTimer stopTime;
	stopTime.start();
	fixturePtr.reset();
	const qint64 stopMs = stopTime.elapsed();
	releaser.join();
	QVERIFY2(stopMs >= 300 && stopMs < 5000, qPrintable(QString::number(stopMs)));
	QCOMPARE(controller->removals.load(), 0);
	QCOMPARE(creator->establishedChecks.load(), 2);
}


void CWebSocketCredentialsTest::ExpiredQueuedCheckDoesNotReadTheSource()
{
	CSubscriptionFixture fixture(300, 1);
	CCheckGate gate;
	fixture.creator->duringCheck = [&gate](const imtgql::IGqlContext::Headers&){ gate.Wait(); };
	std::vector<std::unique_ptr<imthttp::CWebSocketRequest>> requests;
	for (int index = 0; index < 5; ++index){
		requests.push_back(std::make_unique<imthttp::CWebSocketRequest>(fixture.engine));
		// Every subscription on its own socket: the server gives each request the ID of its connection
		requests.back()->SetConnectionId("connection-" + QByteArray::number(index));
		CSubscriptionFixture::Prepare(*requests.back(), QStringLiteral("queued-%1").arg(index), QStringLiteral("user-credential-%1").arg(index));
		fixture.servlet->RegisterSubscription(*requests.back());
	}

	QCOMPARE(fixture.controller->registrations.load(), 5);
	fixture.ChangeAccess();
	QTRY_COMPARE_WITH_TIMEOUT(fixture.creator->establishedChecks.load(), 4, 2000);
	QTRY_COMPARE_WITH_TIMEOUT(fixture.controller->removals.load(), 5, 3000);
	gate.Release();
	QTRY_COMPARE_WITH_TIMEOUT(fixture.creator->runningChecks.load(), 0, 2000);
	QTest::qWait(200);
	QCOMPARE(fixture.creator->establishedChecks.load(), 4);
}


void CWebSocketCredentialsTest::ChangedServerTokenChecksAgain()
{
	// The manager of the server tokens of this server is observed without being listed among the models of the access
	CSubscriptionFixture fixture(300);
	fixture.servlet->RegisterSubscription(fixture.request);
	--fixture.creator->access;

	fixture.serverTokens->ChangeToken();
	QTRY_COMPARE_WITH_TIMEOUT(fixture.controller->removals.load(), 1, 2000);
	QTRY_COMPARE_WITH_TIMEOUT(fixture.DroppedCodes(), QByteArrayList{imtservergql::s_subscriptionPermissionsChangedCode}, 1000);
}


void CWebSocketCredentialsTest::MoreAccessKeepsTheSubscription()
{
	CSubscriptionFixture fixture(300);
	fixture.servlet->RegisterSubscription(fixture.request);

	// {A} then {A, B} then {A} again: compared with the registration, nothing ends it
	for (const int change : {+1, -1}){
		fixture.creator->access += change;
		const int checksBefore = fixture.creator->establishedChecks.load();
		fixture.ChangeAccess();
		QTRY_COMPARE_WITH_TIMEOUT(fixture.creator->establishedChecks.load(), checksBefore + 1, 2000);
		QTest::qWait(200);
		QCOMPARE(fixture.controller->removals.load(), 0);
	}
	QVERIFY(fixture.DroppedCodes().isEmpty());

	// Less than at the registration ends it
	--fixture.creator->access;
	fixture.ChangeAccess();
	QTRY_COMPARE_WITH_TIMEOUT(fixture.controller->removals.load(), 1, 2000);
	QTRY_COMPARE_WITH_TIMEOUT(fixture.DroppedCodes(), QByteArrayList{imtservergql::s_subscriptionPermissionsChangedCode}, 1000);
}


void CWebSocketCredentialsTest::SharedRemovalRefreshesOnlyAffectedTenants()
{
	icomp::TSimSharedComponentPtr<CCacheCollectionComp> source;
	source->InitComponent();
	imtauth::CUserInfo user;
	QCOMPARE(source->InsertNewObject("User", "Private", "", &user, "private"), QByteArray("private"));
	QCOMPARE(source->InsertNewObject("User", "Shared", "", &user, "shared"), QByteArray("shared"));

	icomp::TSimSharedComponentPtr<CRemovalSharesComp> shares;
	shares->InitComponent();
	icomp::TSimSharedComponentPtr<CResponseDispatcherComp> delivery;
	delivery->InitComponent();
	icomp::TSimSharedComponentPtr<CCachePublisherComp> publisher;
	publisher->SetRef("ObjectCollection", source);
	publisher->SetRef("DocumentShareManager", shares);
	publisher->SetRef("RequestManager", delivery);
	publisher->SetIdAttr("CollectionId", "Users");
	publisher->SetBoolAttr("TenantScoped", true);
	publisher->InitComponent();

	imthttp::CWebSocketProtocolEngineComp engine;
	imthttp::CWebSocketRequest networkRequest(engine);
	networkRequest.SetConnectionId("connection");
	for (const QByteArray& tenant : QByteArrayList{"owner", "recipient", "other"}){
		imtgql::IGqlContextSharedPtr context(new imtgql::CGqlContext);
		context->SetTenantId(tenant);
		imtgql::CGqlRequest request(imtgql::IGqlRequest::RT_SUBSCRIPTION, "OnUsersCollectionChanged");
		request.AddField("typeOperation", imtgql::CGqlFieldObject());
		request.SetGqlContext(context);
		QString error;
		QVERIFY2(publisher->RegisterSubscription(tenant, request, networkRequest, error), qPrintable(error));
	}

	QStringList recipients;
	delivery->onResponse = [&recipients](const QByteArray& bytes){
		const auto frame = QJsonDocument::fromJson(bytes).object();
		recipients.append(frame.value("id").toString());
		const auto data = frame.value("payload").toObject().value("data").toObject();
		const QJsonObject refresh{{"typeOperation", "updated"}};
		QCOMPARE(data.value("OnUsersCollectionChanged").toObject(), refresh);
	};

	imtgql::CGqlContext owner;
	owner.SetTenantId("owner");
	imtgql::CGqlRequestContextManager::SetContext(&owner);
	const bool removed = source->RemoveElements({"private", "shared"});
	imtgql::CGqlRequestContextManager::Clear();
	QVERIFY(removed);
	recipients.sort();
	QCOMPARE(recipients, QStringList({"owner", "recipient"}));
}


void CWebSocketCredentialsTest::SystemDocumentChangeRefreshesEveryTenant_data()
{
	QTest::addColumn<QByteArray>("removedId");
	QTest::addColumn<bool>("isReadable");
	QTest::addColumn<QStringList>("expectedRecipients");

	const QStringList everyTenant = {"other", "owner", "recipient"};
	QTest::newRow("removed system document") << QByteArray("system") << true << everyTenant;
	QTest::newRow("removed ordinary document") << QByteArray("private") << true << QStringList({"owner"});
	QTest::newRow("removed document of an unknown space") << QByteArray("private") << false << everyTenant;
	QTest::newRow("moved to the system documents") << QByteArray() << true << everyTenant;
}


void CWebSocketCredentialsTest::SystemDocumentChangeRefreshesEveryTenant()
{
	QFETCH(QByteArray, removedId);
	QFETCH(bool, isReadable);
	QFETCH(QStringList, expectedRecipients);

	icomp::TSimSharedComponentPtr<CSystemDocumentCollectionComp> source;
	source->InitComponent();
	source->isReadable = isReadable;
	imtauth::CUserInfo user;
	QCOMPARE(source->InsertNewObject("User", "Private", "", &user, "private"), QByteArray("private"));
	QCOMPARE(source->InsertNewObject("User", "System", "", &user, "system"), QByteArray("system"));

	icomp::TSimSharedComponentPtr<CResponseDispatcherComp> delivery;
	delivery->InitComponent();
	icomp::TSimSharedComponentPtr<CCachePublisherComp> publisher;
	publisher->SetRef("ObjectCollection", source);
	publisher->SetRef("RequestManager", delivery);
	publisher->SetIdAttr("CollectionId", "Users");
	publisher->SetBoolAttr("TenantScoped", true);
	publisher->InitComponent();

	imthttp::CWebSocketProtocolEngineComp engine;
	imthttp::CWebSocketRequest networkRequest(engine);
	networkRequest.SetConnectionId("connection");
	for (const QByteArray& tenant : QByteArrayList{"owner", "recipient", "other"}){
		imtgql::IGqlContextSharedPtr context(new imtgql::CGqlContext);
		context->SetTenantId(tenant);
		imtgql::CGqlRequest request(imtgql::IGqlRequest::RT_SUBSCRIPTION, "OnUsersCollectionChanged");
		request.AddField("typeOperation", imtgql::CGqlFieldObject());
		request.SetGqlContext(context);
		QString error;
		QVERIFY2(publisher->RegisterSubscription(tenant, request, networkRequest, error), qPrintable(error));
	}

	// The refresh names no document
	QStringList recipients;
	delivery->onResponse = [&recipients](const QByteArray& bytes){
		const auto frame = QJsonDocument::fromJson(bytes).object();
		recipients.append(frame.value("id").toString());
		const auto data = frame.value("payload").toObject().value("data").toObject();
		const QJsonObject refresh{{"typeOperation", "updated"}};
		QCOMPARE(data.value("OnUsersCollectionChanged").toObject(), refresh);
	};

	imtgql::CGqlContext owner;
	owner.SetTenantId("owner");
	imtgql::CGqlRequestContextManager::SetContext(&owner);
	if (!removedId.isEmpty()){
		source->RemoveElements({removedId});
	}
	else{
		imtbase::ICollectionInfo::MultiElementNotifierInfo movedInfo;
		movedInfo.elementIds.push_back("private");
		istd::IChangeable::ChangeSet changes(istd::IChangeable::CF_ANY);
		changes.SetChangeInfo(imtbase::ICollectionInfo::CN_ALL_CHANGED, QVariant::fromValue(movedInfo));
		changes.SetChangeInfo(imtauth::IDocumentTenantTransfer::CN_SYSTEM_DOCUMENTS, true);
		istd::CChangeNotifier notifier(&*source, &changes);
	}
	imtgql::CGqlRequestContextManager::Clear();

	recipients.sort();
	QCOMPARE(recipients, expectedRecipients);
}


void CWebSocketCredentialsTest::MoreAccessKeepsTheCacheFresh()
{
	icomp::TSimSharedComponentPtr<CCacheCollectionComp> source;
	source->InitComponent();
	imtauth::CUserInfo initial;
	initial.SetMail("before");
	QCOMPARE(source->InsertNewObject("User", "Original", "", &initial, "original"), QByteArray("original"));
	QCOMPARE(source->InsertNewObject("User", "Expanded", "", &initial, "expanded"), QByteArray("expanded"));

	icomp::TSimSharedComponentPtr<CResponseDispatcherComp> delivery;
	delivery->InitComponent();
	icomp::TSimSharedComponentPtr<CCachePublisherComp> publisher;
	publisher->SetRef("ObjectCollection", source);
	publisher->SetRef("RequestManager", delivery);
	publisher->SetIdAttr("CollectionId", "Users");
	publisher->SetBoolAttr("OpenToUsers", true);
	publisher->InitComponent();

	CSubscriptionFixture fixture(300, 60, &publisher);
	icomp::TSimSharedComponentPtr<CCacheCollectionComp> remote;
	remote->sourcePtr = &*source;
	remote->creatorPtr = &*fixture.creator;
	remote->InitComponent();
	icomp::TSimSharedComponentPtr<imtbase::CCachedObjectCollectionComp> cache;
	cache->SetRef("ObjectCollection", remote);
	cache->SetIntAttr("ObjectCacheLimit", 100);
	cache->SetIntAttr("MetaInfoCacheLimit", 100);
	cache->InitComponent();
	icomp::TSimSharedComponentPtr<CCacheSubscriptionManagerComp> transport;
	transport->InitComponent();
	icomp::TSimSharedComponentPtr<imtclientgql::CObjectCollectionSubscriberComp> subscriber;
	subscriber->SetRef("ObjectCollection", remote);
	subscriber->SetRef("SubscriptionManager", transport);
	subscriber->InsertMultiAttr("Command", QByteArray("OnUsersCollectionChanged"));
	subscriber->InitComponent();
	QVERIFY(transport->clientPtr != nullptr);
	QCOMPARE(transport->commandId, QByteArray("OnUsersCollectionChanged"));

	CSubscriptionFixture::Prepare(fixture.request, "subscription", "user-credential", QString::fromUtf8(transport->commandId));
	fixture.servlet->RegisterSubscription(fixture.request);
	QVERIFY2(fixture.servlet->error.isEmpty(), fixture.servlet->error.constData());
	QVERIFY(fixture.servlet->response.contains("start_ack"));
	QVERIFY(transport->clientPtr != nullptr);
	transport->clientPtr->OnSubscriptionStatusChanged("subscription", imtclientgql::IGqlSubscriptionClient::SS_REGISTERED, {});
	const auto* registeredContextPtr = publisher->RegisteredContext();
	QVERIFY(registeredContextPtr != nullptr);
	QVERIFY(!registeredContextPtr->GetPermissionBoundary().contains("/Permission1"));

	QJsonObject notification;
	delivery->onResponse = [&transport, &notification](const QByteArray& bytes){
		const auto message = QJsonDocument::fromJson(bytes).object();
		notification = message;
		transport->clientPtr->OnResponseReceived(message.value("id").toString().toUtf8(),
					QJsonDocument(message.value("payload").toObject()).toJson());
	};

	imtbase::IObjectCollection::DataPtr data;
	QVERIFY(cache->GetObjectData("original", data));
	const int warmReads = remote->reads;
	QVERIFY(cache->GetObjectData("original", data));
	QCOMPARE(remote->reads, warmReads);
	QVERIFY(!cache->GetObjectData("expanded", data));

	// Authorization expands, but neither a new subscription nor a cache reset is requested.
	++fixture.creator->access;
	fixture.ChangeAccess();
	QTRY_COMPARE_WITH_TIMEOUT(fixture.creator->establishedChecks.load(), 1, 2000);
	QTest::qWait(200);
	QCOMPARE(publisher->registrations.load(), 1);
	QCOMPARE(publisher->removals.load(), 0);
	QCOMPARE(publisher->RegisteredContext(), registeredContextPtr);
	QVERIFY(fixture.DroppedCodes().isEmpty());
	QCOMPARE(delivery->responses.load(), 0);

	const int readsBeforeDiscovery = remote->reads;
	QVERIFY(cache->GetObjectData("original", data));
	QCOMPARE(remote->reads, readsBeforeDiscovery);
	QVERIFY(cache->GetObjectData("expanded", data));
	QCOMPARE(remote->reads, readsBeforeDiscovery + 1);
	const auto* userPtr = dynamic_cast<const imtauth::IUserInfo*>(data.GetPtr());
	QVERIFY(userPtr != nullptr);
	QCOMPARE(userPtr->GetMail(), QString("before"));
	QVERIFY(cache->GetObjectData("expanded", data));
	QCOMPARE(remote->reads, readsBeforeDiscovery + 1);

	// A real source change must travel through the original server subscription to the remote model.
	imtauth::CUserInfo changed;
	changed.SetMail("after");
	QVERIFY(source->SetObjectData("expanded", changed));
	QCOMPARE(delivery->responses.load(), 1);
	QCOMPARE(notification.value("id").toString(), QString("subscription"));
	const auto event = notification.value("payload").toObject().value("data").toObject().value("OnUsersCollectionChanged").toObject();
	QCOMPARE(event.value("itemId").toString(), QString("expanded"));
	QCOMPARE(event.value("typeOperation").toString(), QString("updated"));
	QCOMPARE(publisher->registrations.load(), 1);
	QCOMPARE(publisher->removals.load(), 0);
	QCOMPARE(publisher->RegisteredContext(), registeredContextPtr);
	QVERIFY(!registeredContextPtr->GetPermissionBoundary().contains("/Permission1"));

	QVERIFY(cache->GetObjectData("expanded", data));
	userPtr = dynamic_cast<const imtauth::IUserInfo*>(data.GetPtr());
	QVERIFY(userPtr != nullptr);
	QCOMPARE(userPtr->GetMail(), QString("after"));
	QCOMPARE(remote->reads, readsBeforeDiscovery + 2);
	QVERIFY(cache->GetObjectData("expanded", data));
	QCOMPARE(remote->reads, readsBeforeDiscovery + 2);

	delivery->onResponse = {};
}


void CWebSocketCredentialsTest::RecipientChannelOutlivesANarrowing_data()
{
	QTest::addColumn<bool>("isDeliveredFirst");

	QTest::newRow("notification before the check") << true;
	QTest::newRow("check before the notification") << false;
}


void CWebSocketCredentialsTest::RecipientChannelOutlivesANarrowing()
{
	QFETCH(bool, isDeliveredFirst);

	// The data of the organization and the personal notifications, with the same credentials
	CSubscriptionFixture fixture(300);
	CSubscriptionFixture::Prepare(fixture.otherRequest, "personal-subscription", "user-credential", "personal");
	fixture.servlet->RegisterSubscription(fixture.request);
	fixture.servlet->RegisterSubscription(fixture.otherRequest);
	QCOMPARE(fixture.controller->Deliver("changed"), 1);
	QCOMPARE(fixture.controller->Deliver("personal"), 1);

	// The access is taken away and the user is told so, in either order
	--fixture.creator->access;
	if (isDeliveredFirst){
		QCOMPARE(fixture.controller->Deliver("personal"), 1);
	}
	fixture.ChangeAccess();
	QTRY_COMPARE_WITH_TIMEOUT(fixture.controller->removals.load(), 1, 2000);

	// The data subscription ended at once; the personal one still reaches its recipient
	QTRY_COMPARE_WITH_TIMEOUT(fixture.DroppedCodes(), QByteArrayList{imtservergql::s_subscriptionPermissionsChangedCode}, 1000);
	QCOMPARE(fixture.controller->Deliver("changed"), 0);
	QCOMPARE(fixture.controller->Deliver("personal"), 1);
	QTest::qWait(300);
	QCOMPARE(fixture.controller->removals.load(), 1);

	// Subscribed again once the access is stable, on the access of now
	fixture.servlet->response.clear();
	fixture.servlet->RegisterSubscription(fixture.request);
	QVERIFY(fixture.servlet->response.contains("start_ack"));
	QCOMPARE(fixture.controller->Deliver("changed"), 1);
}


void CWebSocketCredentialsTest::RecipientChannelEndsWhenRefused()
{
	CSubscriptionFixture fixture(300);
	CSubscriptionFixture::Prepare(fixture.request, "personal-subscription", "user-credential", "personal");
	fixture.servlet->RegisterSubscription(fixture.request);

	fixture.creator->renewState = Creator::AS_DENIED;
	fixture.ChangeAccess();
	QTRY_COMPARE_WITH_TIMEOUT(fixture.controller->removals.load(), 1, 2000);
	QTRY_COMPARE_WITH_TIMEOUT(fixture.DroppedCodes(), QByteArrayList{imtservergql::s_subscriptionSessionForbiddenCode}, 1000);
}


void CWebSocketCredentialsTest::RecipientChannelEndsWithTheGrace()
{
	// No exception from a confirmed access: a personal channel waits as long as any other
	CSubscriptionFixture fixture(300, 1);
	CSubscriptionFixture::Prepare(fixture.request, "personal-subscription", "user-credential", "personal");
	fixture.servlet->RegisterSubscription(fixture.request);

	fixture.creator->renewState = Creator::AS_UNAVAILABLE;
	fixture.ChangeAccess();
	QTRY_COMPARE_WITH_TIMEOUT(fixture.controller->removals.load(), 1, 3000);
	QTRY_COMPARE_WITH_TIMEOUT(fixture.DroppedCodes(), QByteArrayList{imtservergql::s_subscriptionAuthorizationUnavailableCode}, 1000);
}


void CWebSocketCredentialsTest::RecipientChannelsAreDeclaredByCommand()
{
	typedef imtgql::IGqlSubscriberController Controller;
	const auto request = [](const QByteArray& commandId){
		return imtgql::CGqlRequest(imtgql::IGqlRequest::RT_SUBSCRIPTION, commandId);
	};
	const auto IsOpen = [](const Controller& controller, Controller::SubscriberKind subscriberKind, const imtgql::CGqlRequest& gqlRequest){
		return controller.IsOpenFor(subscriberKind, gqlRequest);
	};

	// The personal notifications are open to their recipient whatever its permissions, by their own command only
	icomp::TSimSharedComponentPtr<imtauthgql::CTenantNotificationPublisherComp> membership;
	membership->InsertMultiAttr("CommandIds", QString("OnMembershipNotification"));
	membership->InitComponent();
	QVERIFY(IsOpen(*membership, Controller::SK_RECIPIENT, request("OnMembershipNotification")));
	QVERIFY(IsOpen(*membership, Controller::SK_USER, request("OnMembershipNotification")));
	QVERIFY(!IsOpen(*membership, Controller::SK_RECIPIENT, request("OnOrganizationMembersChanged")));

	icomp::TSimSharedComponentPtr<imtauthgql::CConnectionCodesNotificationPublisherComp> connectionCodes;
	connectionCodes->InsertMultiAttr("CommandIds", QString("OnConnectionCodesNotification"));
	connectionCodes->InitComponent();
	QVERIFY(IsOpen(*connectionCodes, Controller::SK_RECIPIENT, request("OnConnectionCodesNotification")));
	// The changes of the connections are addressed to the organization of the session
	QVERIFY(IsOpen(*connectionCodes, Controller::SK_RECIPIENT, request("OnOrganizationConnectionsChanged")));
	QVERIFY(!IsOpen(*connectionCodes, Controller::SK_RECIPIENT, request("OnMembershipNotification")));

	icomp::TSimSharedComponentPtr<imtauthgql::CTenantNotificationPublisherComp> restrictedMembership;
	restrictedMembership->InsertMultiAttr("CommandIds", QString("OnMembershipNotification"));
	restrictedMembership->InsertMultiAttr("ReadPermissions", QByteArray("/Read"));
	restrictedMembership->InitComponent();
	QVERIFY(!IsOpen(*restrictedMembership, Controller::SK_RECIPIENT, request("OnMembershipNotification")));

	icomp::TSimSharedComponentPtr<imtauthgql::CConnectionCodesNotificationPublisherComp> restrictedCodes;
	restrictedCodes->InsertMultiAttr("CommandIds", QString("OnConnectionCodesNotification"));
	restrictedCodes->InsertMultiAttr("ReadPermissions", QByteArray("/Read"));
	restrictedCodes->InitComponent();
	QVERIFY(!IsOpen(*restrictedCodes, Controller::SK_RECIPIENT, request("OnConnectionCodesNotification")));
	QVERIFY(!IsOpen(*restrictedCodes, Controller::SK_RECIPIENT, request("OnOrganizationConnectionsChanged")));

	// Not by default
	icomp::TSimSharedComponentPtr<CPlainPublisherComp> plain;
	plain->InsertMultiAttr("CommandIds", QString("OnPlainChanged"));
	plain->InitComponent();
	QVERIFY(IsOpen(*plain, Controller::SK_USER, request("OnPlainChanged")));
	QVERIFY(!IsOpen(*plain, Controller::SK_RECIPIENT, request("OnPlainChanged")));

	// Nothing else declares it: neither an open channel nor one a user may read
	icomp::TSimSharedComponentPtr<imtservergql::CObjectCollectionChangeNotifierComp> collection;
	collection->InsertMultiAttr("CommandIds", QString("OnUsersCollectionChanged"));
	collection->SetBoolAttr("OpenToUsers", true);
	collection->InitComponent();
	QVERIFY(IsOpen(*collection, Controller::SK_USER, request("OnUsersCollectionChanged")));
	QVERIFY(!IsOpen(*collection, Controller::SK_RECIPIENT, request("OnUsersCollectionChanged")));

	icomp::TSimSharedComponentPtr<imtservergql::CConnectionStatusSubscriberControllerComp> connectionStatus;
	connectionStatus->InitComponent();
	QVERIFY(IsOpen(*connectionStatus, Controller::SK_ANONYMOUS, request("OnConnectionStatusChanged")));
	QVERIFY(!IsOpen(*connectionStatus, Controller::SK_RECIPIENT, request("OnConnectionStatusChanged")));

	icomp::TSimSharedComponentPtr<CResponseDispatcherComp> statusDelivery;
	statusDelivery->InitComponent();
	icomp::TSimSharedComponentPtr<imtservergql::CConnectionStatusSubscriberControllerComp> restrictedStatus;
	restrictedStatus->SetRef("RequestManager", statusDelivery);
	restrictedStatus->InsertMultiAttr("CommandIds", QByteArray("OnConnectionStatusChanged"));
	restrictedStatus->InsertMultiAttr("ReadPermissions", QByteArray("/Read"));
	restrictedStatus->InitComponent();
	QVERIFY(!IsOpen(*restrictedStatus, Controller::SK_ANONYMOUS, request("OnConnectionStatusChanged")));
	QVERIFY(IsOpen(*restrictedStatus, Controller::SK_USER, request("OnConnectionStatusChanged")));
	QVERIFY(!IsOpen(*restrictedStatus, Controller::SK_RECIPIENT, request("OnConnectionStatusChanged")));
	imthttp::CWebSocketProtocolEngineComp engine;
	imthttp::CWebSocketRequest networkRequest(engine);
	networkRequest.SetConnectionId("connection");
	imtgql::CGqlRequest restrictedRequest = request("OnConnectionStatusChanged");
	restrictedRequest.AddField("status", imtgql::CGqlFieldObject());
	QString error;
	Controller& controller = *restrictedStatus;
	QVERIFY(!controller.RegisterSubscription("restricted", restrictedRequest, networkRequest, error));
	QVERIFY(!error.isEmpty());
	QCOMPARE(statusDelivery->responses.load(), 0);
	const QByteArray connectionId = networkRequest.GetConnectionId();
	Q_ASSERT(!connectionId.isEmpty());
	QVERIFY(!controller.UnregisterSubscription(connectionId, "restricted"));
}


void CWebSocketCredentialsTest::RefusalOfTheFirstControllerIsFinal()
{
	icomp::TSimSharedComponentPtr<CResponseDispatcherComp> delivery;
	delivery->InitComponent();
	icomp::TSimSharedComponentPtr<CPlainPublisherComp> restricted;
	restricted->SetRef("RequestManager", delivery);
	restricted->InsertMultiAttr("CommandIds", QByteArray("OnPlainChanged"));
	restricted->InsertMultiAttr("ReadPermissions", QByteArray("/Read"));
	restricted->InitComponent();
	icomp::TSimSharedComponentPtr<CSubscriptionControllerComp> open;
	open->InitComponent();

	icomp::TSimSharedComponentPtr<imtservergql::CSlaveSubscriberControllerComp> joined;
	joined->InsertMultiRef("SubscriberController", restricted);
	joined->InsertMultiRef("SubscriberController", open);
	joined->InitComponent();
	imtgql::IGqlSubscriberController& controller = *joined;

	imthttp::CWebSocketProtocolEngineComp engine;
	imthttp::CWebSocketRequest networkRequest(engine);
	networkRequest.SetConnectionId("connection");
	const auto createRequest = [](const QByteArray& commandId){
		imtgql::CGqlRequest retVal(imtgql::IGqlRequest::RT_SUBSCRIPTION, commandId);
		retVal.AddField("status", imtgql::CGqlFieldObject());

		return retVal;
	};

	// The second controller answers every command, but the first one of this command has refused the subscriber
	QString error;
	QVERIFY(!controller.RegisterSubscription("refused", createRequest("OnPlainChanged"), networkRequest, error));
	QVERIFY(!error.isEmpty());
	QCOMPARE(open->registrations.load(), 0);

	// A command the first controller does not support still reaches the second one
	QVERIFY(controller.RegisterSubscription("accepted", createRequest("OnOtherChanged"), networkRequest, error));
	QCOMPARE(open->registrations.load(), 1);
}


void CWebSocketCredentialsTest::MoreAccessDuringTheRegistration()
{
	// The access grows while the subscription is registered: the second check finds more, not less
	CSubscriptionFixture fixture;
	fixture.controller->onRegister = [&](){
		++fixture.creator->generation;
		++fixture.creator->access;
	};
	fixture.servlet->RegisterSubscription(fixture.request);

	QVERIFY(fixture.servlet->response.contains("start_ack"));
	QCOMPARE(fixture.controller->removals.load(), 0);
	QCOMPARE(fixture.creator->newChecks.load(), 2);
}


void CWebSocketCredentialsTest::RecipientChannelEndsForAnotherRecipient()
{
	// The same credentials stand for another user now: the personal channel is not its own
	CSubscriptionFixture fixture(300);
	CSubscriptionFixture::Prepare(fixture.request, "personal-subscription", "user-credential", "personal");
	fixture.servlet->RegisterSubscription(fixture.request);

	fixture.creator->userId = "another-user";
	fixture.ChangeAccess();
	QTRY_COMPARE_WITH_TIMEOUT(fixture.controller->removals.load(), 1, 2000);
	QTRY_COMPARE_WITH_TIMEOUT(fixture.DroppedCodes(), QByteArrayList{imtservergql::s_subscriptionPermissionsChangedCode}, 1000);
}


void CWebSocketCredentialsTest::DataSpaceCollectionNotifications_data()
{
	QTest::addColumn<QByteArray>("command");
	QTest::addColumn<QByteArray>("sourceId");
	QTest::addColumn<QString>("sourceType");
	QTest::addColumn<bool>("relayed");
	QTest::addColumn<bool>("remove");
	QTest::addColumn<QStringList>("recipients");
	QTest::newRow("roles-created-in-org") << QByteArray("OnRolesCollectionChanged") << QByteArray("org-a") << QString("Organization") << false << false << QStringList{"org-a", "service"};
	QTest::newRow("groups-removed-in-org") << QByteArray("OnGroupsCollectionChanged") << QByteArray("org-a") << QString("Organization") << false << true << QStringList{"org-a", "service"};
	QTest::newRow("roles-relayed-to-org") << QByteArray("OnRolesCollectionChanged") << QByteArray("org-a") << QString("Organization") << true << false << QStringList{"org-a", "service"};
	QTest::newRow("groups-removed-and-relayed-to-org") << QByteArray("OnGroupsCollectionChanged") << QByteArray("org-a") << QString("Organization") << true << true << QStringList{"org-a", "service"};
	QTest::newRow("personal-space-same-id-different-type") << QByteArray("OnGroupsCollectionChanged") << QByteArray("org-a") << QString("User") << true << false << QStringList{"personal", "service"};
	QTest::newRow("no-scope-service-cache-only") << QByteArray("OnGroupsCollectionChanged") << QByteArray() << QString() << false << false << QStringList{"service"};
	QTest::newRow("unknown-relay-type-is-denied") << QByteArray("OnRolesCollectionChanged") << QByteArray("org-a") << QString("unknown") << true << false << QStringList{"service"};
	QTest::newRow("user-actions-refresh-in-same-tenant-and-product-only") << QByteArray("OnUserActionsCollectionChanged") << QByteArray("org-a") << QString("Organization") << false << false << QStringList{"org-a", "service"};
	QTest::newRow("user-actions-do-not-refresh-for-unscoped-write") << QByteArray("OnUserActionsCollectionChanged") << QByteArray() << QString() << false << false << QStringList{"service"};
	QTest::newRow("user-actions-do-not-refresh-on-relay") << QByteArray("OnUserActionsCollectionChanged") << QByteArray("org-a") << QString("Organization") << true << false << QStringList{"service"};
}


void CWebSocketCredentialsTest::DataSpaceCollectionNotifications()
{
	QFETCH(QByteArray, command);
	QFETCH(QByteArray, sourceId);
	QFETCH(QString, sourceType);
	QFETCH(bool, relayed);
	QFETCH(bool, remove);
	QFETCH(QStringList, recipients);
	icomp::TSimSharedComponentPtr<CCacheCollectionComp> source;
	source->InitComponent();
	icomp::TSimSharedComponentPtr<CResponseDispatcherComp> delivery;
	delivery->InitComponent();
	icomp::TSimSharedComponentPtr<CCachePublisherComp> publisher;
	publisher->SetRef("ObjectCollection", source);
	publisher->SetRef("RequestManager", delivery);
	publisher->InsertMultiAttr("CommandIds", command);
	publisher->SetBoolAttr("DataSpaceScoped", true);
	const bool refreshOnly = command == "OnUserActionsCollectionChanged";
	publisher->SetBoolAttr("ScopedRefreshOnly", refreshOnly);
	publisher->InitComponent();
	imthttp::CWebSocketProtocolEngineComp engine;
	imthttp::CWebSocketRequest networkRequest(engine);
	networkRequest.SetConnectionId("connection");
	for (const QByteArray& id : (refreshOnly ? QByteArrayList{"org-a", "org-b", "other-product", "personal", "service", "anonymous"} : QByteArrayList{"org-a", "org-b", "personal", "service", "anonymous"})){
		imtgql::IGqlContextSharedPtr context(new imtgql::CGqlContext);
		if (id == "other-product"){
			context->SetPrincipalKind(imtgql::IGqlContext::PK_USER);
			context->SetTenantId("org-a");
			context->SetProductId("other-product");
		}
		else if (id == "org-a" || id == "org-b"){
			context->SetPrincipalKind(imtgql::IGqlContext::PK_USER);
			context->SetTenantId(id);
			context->SetProductId("product");
		}
		else if (id == "personal"){
			context->SetPrincipalKind(imtgql::IGqlContext::PK_USER);
			context->SetUserId("org-a");
		}
		else if (id == "service"){
			context->SetPrincipalKind(imtgql::IGqlContext::PK_SERVICE);
		}
		imtgql::CGqlRequest request(imtgql::IGqlRequest::RT_SUBSCRIPTION, command);
		request.AddField("typeOperation", imtgql::CGqlFieldObject());
		request.SetGqlContext(context);
		QString error;
		QVERIFY2(publisher->RegisterSubscription(id, request, networkRequest, error), qPrintable(error));
	}
	QStringList actual;
	const bool expectedScope = !sourceId.isEmpty() && sourceType != "unknown";
	delivery->onResponse = [&](const QByteArray& bytes){
		const QJsonObject frame = QJsonDocument::fromJson(bytes).object();
		const QString id = frame.value("id").toString();
		actual.append(id);
		const QJsonObject data = frame.value("payload").toObject().value("data").toObject().value(command).toObject();
		if (refreshOnly && id != "service"){
			QCOMPARE(data, QJsonObject({{QStringLiteral("typeOperation"), QStringLiteral("updated")}}));
		}
		else{
			QCOMPARE(data.value("typeOperation").toString(), remove ? QString("removed") : QString("inserted"));
		}
		const QJsonObject scope = data.value("dataSpace").toObject();
		if (id == "service" && expectedScope && !(refreshOnly && relayed)){
			QCOMPARE(scope.value("id").toString(), QString::fromUtf8(sourceId));
			QCOMPARE(scope.value("type").toString(), sourceType);
		}
		else{
			QVERIFY(scope.isEmpty());
		}
	};
	istd::IChangeable::ChangeSet changes(remove ? imtbase::ICollectionInfo::CF_REMOVED : imtbase::ICollectionInfo::CF_ADDED);
	if (remove){
		imtbase::ICollectionInfo::MultiElementNotifierInfo removed;
		removed.elementIds = {"fixture"};
		changes.SetChangeInfo(imtbase::IObjectCollection::CN_ELEMENTS_REMOVED, QVariant::fromValue(removed));
	}
	else{
		changes.SetChangeInfo(imtbase::IObjectCollection::CN_ELEMENT_INSERTED, QByteArray("fixture"));
	}
	if (relayed){
		changes.SetChangeInfo("CollectionDataSpace", QVariantMap{{"id", sourceId}, {"type", sourceType}});
	}
	else if (expectedScope){
		imtgql::CGqlContext sourceContext;
		sourceContext.SetPrincipalKind(imtgql::IGqlContext::PK_USER);
		sourceContext.SetTenantId(sourceId);
		sourceContext.SetProductId("product");
		imtgql::CGqlRequestContextManager::SetContext(&sourceContext);
	}
	{
		istd::CChangeNotifier notify(&*source, &changes);
	}
	imtgql::CGqlRequestContextManager::Clear();
	actual.sort();
	QCOMPARE(actual, recipients);
}


void CWebSocketCredentialsTest::PublisherReadPermissions_data()
{
	QTest::addColumn<bool>("hasUser");
	QTest::addColumn<bool>("isSu");
	QTest::addColumn<QByteArray>("tenantId");
	QTest::addColumn<bool>("hasBoundary");
	QTest::addColumn<QByteArrayList>("boundary");
	QTest::addColumn<QByteArrayList>("required");
	QTest::addColumn<QByteArrayList>("held");
	QTest::addColumn<QByteArrayList>("organization");
	QTest::addColumn<bool>("allowed");
	QTest::newRow("unrestricted") << false << false << QByteArray() << false << QByteArrayList{} << QByteArrayList{} << QByteArrayList{} << QByteArrayList{} << true;
	QTest::newRow("no-user") << false << false << QByteArray() << false << QByteArrayList{} << QByteArrayList{"/Read"} << QByteArrayList{"/Read"} << QByteArrayList{} << false;
	QTest::newRow("missing-permission") << true << false << QByteArray() << false << QByteArrayList{} << QByteArrayList{"/Read"} << QByteArrayList{} << QByteArrayList{} << false;
	QTest::newRow("wrong-permission") << true << false << QByteArray() << false << QByteArrayList{} << QByteArrayList{"/Read"} << QByteArrayList{"/Write"} << QByteArrayList{} << false;
	QTest::newRow("user-permission") << true << false << QByteArray() << false << QByteArrayList{} << QByteArrayList{"/Read"} << QByteArrayList{"/Read"} << QByteArrayList{} << true;
	QTest::newRow("organization-permission") << true << false << QByteArray() << false << QByteArrayList{} << QByteArrayList{"/Read"} << QByteArrayList{} << QByteArrayList{"/Read"} << true;
	QTest::newRow("second-alternative") << true << false << QByteArray() << false << QByteArrayList{} << QByteArrayList{"/Write", "/Read"} << QByteArrayList{"/Read"} << QByteArrayList{} << true;
	const QByteArray roles = "/OrganizationManagement/Roles/View";
	const QByteArray groups = "/OrganizationManagement/Groups/View";
	const QByteArray members = "/OrganizationManagement/Members/View";
	const QByteArray productRoles = "/Administration/Roles/View";
	const QByteArray productGroups = "/Administration/Groups/View";
	const QByteArrayList owner{imtauth::s_organizationManagementPermission};
	const QByteArray tenant = "org-a";
	QTest::newRow("owner-roles") << true << false << tenant << false << QByteArrayList{} << QByteArrayList{productRoles, roles} << QByteArrayList{} << owner << true;
	QTest::newRow("owner-groups") << true << false << tenant << false << QByteArrayList{} << QByteArrayList{productGroups, groups} << QByteArrayList{} << owner << true;
	QTest::newRow("owner-members") << true << false << tenant << false << QByteArrayList{} << QByteArrayList{"/Administration/Users/View", members} << QByteArrayList{} << owner << true;
	QTest::newRow("member-roles") << true << false << tenant << false << QByteArrayList{} << QByteArrayList{productRoles, roles} << QByteArrayList{} << QByteArrayList{roles} << true;
	QTest::newRow("member-wrong-right") << true << false << tenant << false << QByteArrayList{} << QByteArrayList{productGroups, groups} << QByteArrayList{} << QByteArrayList{roles} << false;
	QTest::newRow("other-organization-without-grant") << true << false << QByteArray("org-b") << false << QByteArrayList{} << QByteArrayList{productRoles, roles} << QByteArrayList{} << QByteArrayList{} << false;
	QTest::newRow("product-right-not-tenant-right") << true << false << tenant << false << QByteArrayList{} << QByteArrayList{productRoles, roles} << QByteArrayList{productRoles} << QByteArrayList{} << false;
	QTest::newRow("tenant-right-not-product-right") << true << false << QByteArray() << false << QByteArrayList{} << QByteArrayList{productRoles, roles} << QByteArrayList{} << QByteArrayList{roles} << false;
	QTest::newRow("personal-space-product-right") << true << false << QByteArray() << false << QByteArrayList{} << QByteArrayList{productRoles, roles} << QByteArrayList{productRoles} << QByteArrayList{} << true;
	QTest::newRow("product-role-cannot-supply-org-right") << true << false << tenant << false << QByteArrayList{} << QByteArrayList{roles} << QByteArrayList{roles} << QByteArrayList{} << false;
	QTest::newRow("owner-no-product-administration") << true << false << tenant << false << QByteArrayList{} << QByteArrayList{productRoles} << QByteArrayList{} << owner << false;
	QTest::newRow("owner-boundary-allows-role") << true << false << tenant << true << QByteArrayList{"/OrganizationManagement/Roles"} << QByteArrayList{roles} << QByteArrayList{} << owner << true;
	QTest::newRow("owner-boundary-denies-role") << true << false << tenant << true << QByteArrayList{groups} << QByteArrayList{roles} << QByteArrayList{} << owner << false;
	QTest::newRow("member-boundary-denies-role") << true << false << tenant << true << QByteArrayList{groups} << QByteArrayList{roles} << QByteArrayList{} << QByteArrayList{roles} << false;
	QTest::newRow("superuser") << true << true << tenant << false << QByteArrayList{} << QByteArrayList{roles} << QByteArrayList{} << QByteArrayList{} << true;
}


void CWebSocketCredentialsTest::PublisherReadPermissions()
{
	QFETCH(bool, hasUser);
	QFETCH(bool, isSu);
	QFETCH(QByteArray, tenantId);
	QFETCH(bool, hasBoundary);
	QFETCH(QByteArrayList, boundary);
	QFETCH(QByteArrayList, required);
	QFETCH(QByteArrayList, held);
	QFETCH(QByteArrayList, organization);
	QFETCH(bool, allowed);

		class CSubscriptionTestUser: public imtauth::CUserInfo
	{
	public:
		bool isAdmin = false;
		bool IsAdmin() const override { return isAdmin; }
		istd::IChangeableUniquePtr CloneMe(CompatibilityMode mode = CM_WITHOUT_REFS) const override
		{
			auto* clonePtr = new CSubscriptionTestUser;
			if (!clonePtr->CopyFrom(*this, mode)){
				delete clonePtr;
				return istd::IChangeableUniquePtr();
			}
			clonePtr->isAdmin = isAdmin;
			return istd::IChangeableUniquePtr(clonePtr);
		}
	};

	CSubscriptionTestUser user;
	user.SetLocalPermissions("Product", held);
	user.isAdmin = isSu;
	imtgql::IGqlContextSharedPtr context(new imtgql::CGqlContext);
	context->SetProductId("Product");
	context->SetOrganizationPermissions(organization);
	context->SetTenantId(tenantId);
	if (hasBoundary){
		context->SetPermissionBoundary(boundary);
	}
	if (hasUser){
		context->SetUserInfo(&user);
	}
	imthttp::CWebSocketProtocolEngineComp engine;
	icomp::TSimSharedComponentPtr<CPlainPublisherComp> publisher;
	publisher->InsertMultiAttr("CommandIds", QByteArray("OnPlainChanged"));
	for (const QByteArray& permission: required){
		publisher->InsertMultiAttr("ReadPermissions", permission);
	}
	publisher->InitComponent();
	imthttp::CWebSocketRequest networkRequest(engine);
	networkRequest.SetConnectionId("connection");
	imtgql::CGqlRequest request(imtgql::IGqlRequest::RT_SUBSCRIPTION, "OnPlainChanged");
	request.AddField("id", imtgql::CGqlFieldObject());
	request.SetGqlContext(context);
	QString error;
	QCOMPARE(publisher->RegisterSubscription("subscription", request, networkRequest, error), allowed);
	QCOMPARE(error.isEmpty(), allowed);
	const QByteArray connectionId = networkRequest.GetConnectionId();
	Q_ASSERT(!connectionId.isEmpty());
	QCOMPARE(publisher->UnregisterSubscription(connectionId, "subscription"), allowed);
}


void CWebSocketCredentialsTest::CollectionNotificationContainsOnlyIdentifiers_data()
{
	QTest::addColumn<int>("change");
	QTest::addColumn<QByteArray>("infoKey");
	QTest::addColumn<QString>("operation");
	QTest::newRow("insert") << int(imtbase::ICollectionInfo::CF_ADDED) << imtbase::ICollectionInfo::CN_ELEMENT_INSERTED << QString("inserted");
	QTest::newRow("update") << int(imtbase::IObjectCollection::CF_OBJECT_DATA_CHANGED) << imtbase::IObjectCollection::CN_OBJECT_DATA_CHANGED << QString("updated");
	QTest::newRow("remove") << int(imtbase::ICollectionInfo::CF_REMOVED) << imtbase::ICollectionInfo::CN_ELEMENTS_REMOVED << QString("removed");
}


void CWebSocketCredentialsTest::CollectionNotificationContainsOnlyIdentifiers()
{
	QFETCH(int, change);
	QFETCH(QByteArray, infoKey);
	QFETCH(QString, operation);
	icomp::TSimSharedComponentPtr<CCacheCollectionComp> source;
	source->InitComponent();
	imtauth::CUserInfo user;
	user.SetMail("private-content");
	QCOMPARE(source->InsertNewObject("User", "Private name", "", &user, "object"), QByteArray("object"));
	icomp::TSimSharedComponentPtr<CResponseDispatcherComp> delivery;
	delivery->InitComponent();
	imthttp::CWebSocketProtocolEngineComp engine;
	icomp::TSimSharedComponentPtr<CCachePublisherComp> publisher;
	publisher->SetRef("ObjectCollection", source);
	publisher->SetRef("RequestManager", delivery);
	publisher->SetIdAttr("CollectionId", "Users");
	publisher->InitComponent();
	imthttp::CWebSocketRequest networkRequest(engine);
	networkRequest.SetConnectionId("connection");
	imtgql::CGqlRequest request(imtgql::IGqlRequest::RT_SUBSCRIPTION, "OnUsersCollectionChanged");
	QString error;
	QVERIFY2(publisher->RegisterSubscription("subscription", request, networkRequest, error), qPrintable(error));
	QJsonObject payload;
	delivery->onResponse = [&payload](const QByteArray& bytes){
		payload = QJsonDocument::fromJson(bytes).object().value("payload").toObject()
					.value("data").toObject().value("OnUsersCollectionChanged").toObject();
	};
	istd::IChangeable::ChangeSet changes(change);
	if (operation == "removed"){
		imtbase::ICollectionInfo::MultiElementNotifierInfo info;
		info.elementIds = {"object", "another"};
		changes.SetChangeInfo(infoKey, QVariant::fromValue(info));
	}
	else{
		changes.SetChangeInfo(infoKey, QByteArray("object"));
	}
	changes.SetChangeInfo(imtbase::IOperationContext::OPERATION_CONTEXT_INFO,
				QVariant::fromValue(imtbase::IOperationContext::OperationContextInfo("owner", "Private owner name")));
	const int readsBeforeNotification = source->reads;
	{
		istd::CChangeNotifier notifier(&*source, &changes);
	}
	QCOMPARE(delivery->responses.load(), 1);
	QCOMPARE(source->reads, readsBeforeNotification);
	QCOMPARE(payload.keys(), (QStringList{operation == "removed" ? "itemIds" : "itemId", "operationContext", "typeOperation"}));
	QCOMPARE(payload.value("typeOperation").toString(), operation);
	QCOMPARE(payload.value("operationContext").toObject(), (QJsonObject{{"ownerId", "owner"}}));
	if (operation == "removed"){
		QCOMPARE(payload.value("itemIds").toArray(), (QJsonArray{"object", "another"}));
	}
	else{
		QCOMPARE(payload.value("itemId").toString(), QString("object"));
	}
	const QByteArray connectionId = networkRequest.GetConnectionId();
	Q_ASSERT(!connectionId.isEmpty());
	QVERIFY(publisher->UnregisterSubscription(connectionId, "subscription"));
}


void CWebSocketCredentialsTest::ReconnectInvalidatesCacheAndRechecksAccess()
{
	icomp::TSimSharedComponentPtr<CCacheCollectionComp> source;
	source->InitComponent();
	imtauth::CUserInfo user;
	user.SetMail("before");
	QCOMPARE(source->InsertNewObject("User", "Original", "", &user, "original"), QByteArray("original"));
	icomp::TSimSharedComponentPtr<CCredentialContextComp> reader;
	reader->access = 1;
	reader->InitComponent();
	icomp::TSimSharedComponentPtr<CCacheCollectionComp> remote;
	remote->sourcePtr = &*source;
	remote->creatorPtr = &*reader;
	remote->InitComponent();
	icomp::TSimSharedComponentPtr<CObservableCacheComp> cache;
	cache->SetRef("ObjectCollection", remote);
	cache->SetIntAttr("ObjectCacheLimit", 100);
	cache->InitComponent();
	icomp::TSimSharedComponentPtr<CCacheSubscriptionManagerComp> transport;
	transport->InitComponent();
	icomp::TSimSharedComponentPtr<imtclientgql::CObjectCollectionSubscriberComp> subscriber;
	subscriber->SetRef("ObjectCollection", remote);
	subscriber->SetRef("SubscriptionManager", transport);
	subscriber->InsertMultiAttr("Command", QByteArray("OnUsersCollectionChanged"));
	subscriber->InitComponent();
	QVERIFY(transport->clientPtr != nullptr);
	transport->clientPtr->OnSubscriptionStatusChanged("subscription", imtclientgql::IGqlSubscriptionClient::SS_REGISTERED, {});

	CSubscriptionFixture fixture(300, 60, nullptr, &cache);
	fixture.servlet->RegisterSubscription(fixture.request);
	QVERIFY(fixture.servlet->response.contains("start_ack"));
	imtbase::IObjectCollection::DataPtr data;
	QVERIFY(cache->GetObjectData("original", data));
	const int warmReads = remote->reads;
	QVERIFY(cache->GetObjectData("original", data));
	QCOMPARE(remote->reads, warmReads);

	transport->clientPtr->OnSubscriptionStatusChanged("subscription", imtclientgql::IGqlSubscriptionClient::SS_IN_REGISTRATION, {});
	QTRY_COMPARE_WITH_TIMEOUT(fixture.creator->establishedChecks.load(), 1, 2000);
	user.SetMail("during-gap");
	QVERIFY(source->SetObjectData("original", user));
	QVERIFY(cache->GetObjectData("original", data));
	const auto* currentUser = dynamic_cast<const imtauth::IUserInfo*>(data.GetPtr());
	QVERIFY(currentUser != nullptr);
	QCOMPARE(currentUser->GetMail(), QString("during-gap"));
	const int unwatchedReads = remote->reads;
	QVERIFY(cache->GetObjectData("original", data));
	QCOMPARE(remote->reads, unwatchedReads + 1);

	fixture.creator->access = 0;
	transport->clientPtr->OnSubscriptionStatusChanged("subscription", imtclientgql::IGqlSubscriptionClient::SS_REGISTERED, {});
	QTRY_COMPARE_WITH_TIMEOUT(fixture.controller->removals.load(), 1, 2000);
	QTRY_COMPARE_WITH_TIMEOUT(fixture.DroppedCodes(), QByteArrayList{imtservergql::s_subscriptionPermissionsChangedCode}, 1000);
	QVERIFY(cache->GetObjectData("original", data));
	const int resumedReads = remote->reads;
	QVERIFY(cache->GetObjectData("original", data));
	QCOMPARE(remote->reads, resumedReads);
}


void CWebSocketCredentialsTest::ForwardedRefusalKeepsItsCode()
{
	// A refusal of the server behind reaches the client with its reason: a retry or a new subscription is told from a refusal
	icomp::TSimSharedComponentPtr<CCacheSubscriptionManagerComp> transport;
	transport->InitComponent();
	icomp::TSimSharedComponentPtr<CResponseDispatcherComp> dispatcher;
	QByteArrayList sent;
	dispatcher->onResponse = [&sent](const QByteArray& data){ sent << data; };
	dispatcher->InitComponent();
	icomp::TSimSharedComponentPtr<imtservergql::CPublisherSubscriberBridgeComp> bridge;
	bridge->InsertMultiAttr("CommandIds", QByteArray("OnChanged"));
	bridge->SetRef("SubscriptionManager", transport);
	bridge->SetRef("RequestManager", dispatcher);
	bridge->InitComponent();

	imthttp::CWebSocketProtocolEngineComp engine;
	imthttp::CWebSocketRequest request(engine);
	request.SetConnectionId("connection");
	request.SetBody(R"({"id":"client","type":"start"})");
	imtgql::CGqlRequest gqlRequest(imtgql::IGqlRequest::RT_SUBSCRIPTION, "OnChanged");
	imtgql::CGqlFieldObject field;
	field.InsertField("id");
	gqlRequest.AddField("data", field);
	QString errorMessage;
	QVERIFY2(bridge->RegisterSubscription("client", gqlRequest, request, errorMessage), qPrintable(errorMessage));
	QVERIFY(transport->clientPtr != nullptr);

	for (const QByteArray& code : {imtservergql::s_subscriptionPermissionsChangedCode, imtservergql::s_subscriptionAuthorizationUnavailableCode,
				imtservergql::s_subscriptionSessionForbiddenCode, QByteArray()}){
		sent.clear();
		QJsonObject extensions{{"type", "Warning"}};
		if (!code.isEmpty()){
			extensions.insert("code", QString::fromUtf8(code));
		}
		const QJsonObject frame{{"id", "subscription"}, {"type", "error"}, {"payload", QJsonArray{QJsonObject{{"message", "Refused"}, {"extensions", extensions}}}}};
		transport->clientPtr->OnSubscriptionStatusChanged("subscription", imtclientgql::IGqlSubscriptionClient::SS_REFUSED, QString::fromUtf8(QJsonDocument(frame).toJson()));
		QCOMPARE(sent.size(), 1);
		const QByteArray& data = sent.first();
		const QJsonObject forwarded = QJsonDocument::fromJson(data.mid(data.indexOf('{'))).object();
		QCOMPARE(forwarded.value("id").toString(), QString("client"));
		const QJsonObject forwardedExtensions = forwarded.value("payload").toArray().first().toObject().value("extensions").toObject();
		// The session refused by the server behind is the one of this server: the client keeps its own
		const QByteArray expectedCode = code == imtservergql::s_subscriptionSessionForbiddenCode ? imtservergql::s_subscriptionForbiddenCode : code;
		QCOMPARE(forwardedExtensions.value("code").toString().toUtf8(), expectedCode);
	}
}


void CWebSocketCredentialsTest::BridgeTellsTheAccessChangeBeforeItsMessage()
{
	icomp::TSimSharedComponentPtr<CCacheSubscriptionManagerComp> transport;
	transport->InitComponent();
	icomp::TSimSharedComponentPtr<CResponseDispatcherComp> dispatcher;
	QStringList events;
	dispatcher->onResponse = [&events](const QByteArray&){ events << QStringLiteral("message"); };
	dispatcher->InitComponent();
	icomp::TSimSharedComponentPtr<CObservedBridgeComp> bridge;
	bridge->onChanged = [&events](const QByteArray& userId){ events << QString::fromUtf8(userId); };
	bridge->InsertMultiAttr("CommandIds", QByteArray("OnAccess"));
	bridge->InsertMultiAttr("CommandIds", QByteArray("OnOther"));
	bridge->InsertMultiAttr("AccessCommandIds", QByteArray("OnAccess"));
	bridge->SetRef("SubscriptionManager", transport);
	bridge->SetRef("RequestManager", dispatcher);
	bridge->InitComponent();

	imthttp::CWebSocketProtocolEngineComp engine;
	for (const QByteArray& commandId : {QByteArray("OnAccess"), QByteArray("OnOther")}){
		events.clear();
		imthttp::CWebSocketRequest request(engine);
		request.SetConnectionId("connection");
		request.SetBody(QByteArray(R"({"id":"client-)") + commandId + QByteArray(R"(","type":"start"})"));
		imtgql::CGqlRequest gqlRequest(imtgql::IGqlRequest::RT_SUBSCRIPTION, commandId);
		imtgql::CGqlFieldObject field;
		field.InsertField("id");
		gqlRequest.AddField("data", field);
		imtgql::IGqlContextSharedPtr contextPtr(new imtgql::CGqlContext);
		contextPtr->SetUserId("user");
		gqlRequest.SetGqlContext(contextPtr);
		QString errorMessage;
		QVERIFY2(bridge->RegisterSubscription(QByteArray("client-") + commandId, gqlRequest, request, errorMessage), qPrintable(errorMessage));

		transport->clientPtr->OnResponseReceived("subscription", QByteArray(R"({")") + commandId + QByteArray(R"(":{"id":"object"}})"));
		QCOMPARE(events, commandId == "OnAccess" ? (QStringList{"user", "message"}) : QStringList{"message"});
		QVERIFY(bridge->UnregisterSubscription("connection", QByteArray("client-") + commandId));
	}
}


void CWebSocketCredentialsTest::SharedBridgeSubscriptionsDeliverOnceAndStopAtLastRelease()
{
	icomp::TSimSharedComponentPtr<CUpstreamTransportComp> transport;
	transport->InitComponent();
	icomp::TSimSharedComponentPtr<imthttp::CWebSocketProtocolEngineComp> engine;
	engine->InitComponent();
	icomp::TSimSharedComponentPtr<imtclientgql::CSubscriptionManagerComp> manager;
	manager->SetRef("SubscriptionSender", transport);
	manager->SetRef("WebLoginStatus", transport);
	manager->SetRef("ProtocolEngine", engine);
	manager->InitComponent();

	QByteArrayList sent;
	icomp::TSimSharedComponentPtr<CResponseDispatcherComp> dispatcher;
	dispatcher->onResponse = [&sent](const QByteArray& data){ sent << data; };
	dispatcher->InitComponent();
	icomp::TSimSharedComponentPtr<imtservergql::CPublisherSubscriberBridgeComp> bridge;
	bridge->InsertMultiAttr("CommandIds", QByteArray("OnChanged"));
	bridge->SetRef("SubscriptionManager", manager);
	bridge->SetRef("RequestManager", dispatcher);
	bridge->InitComponent();

	imthttp::CWebSocketRequest first(*engine);
	first.SetConnectionId("connection");
	first.SetBody(R"({"id":"first","type":"start"})");
	imthttp::CWebSocketRequest second(*engine);
	second.SetConnectionId("connection");
	second.SetBody(R"({"id":"second","type":"start"})");
	imthttp::CWebSocketRequest third(*engine);
	third.SetConnectionId("connection");
	third.SetBody(R"({"id":"third","type":"start"})");
	imthttp::CWebSocketRequest restartedFirst(*engine);
	restartedFirst.SetConnectionId("connection");
	restartedFirst.SetBody(R"({"id":"first","type":"start"})");
	imthttp::CWebSocketRequest restartedThird(*engine);
	restartedThird.SetConnectionId("connection");
	restartedThird.SetBody(R"({"id":"third","type":"start"})");

	const auto setToken = [](imtgql::CGqlRequest& request, const QByteArray& token){
		imtgql::IGqlContextSharedPtr contextPtr(new imtgql::CGqlContext);
		contextPtr->SetToken(token);
		contextPtr->SetHeaders({{imtbase::s_authenticationTokenHeaderId, token}});
		request.SetGqlContext(contextPtr);
	};

	imtgql::CGqlRequest gqlRequest(imtgql::IGqlRequest::RT_SUBSCRIPTION, "OnChanged");
	imtgql::CGqlFieldObject field;
	field.InsertField("id");
	gqlRequest.AddField("data", field);
	setToken(gqlRequest, "original-credential");
	QString errorMessage;
	QVERIFY2(bridge->RegisterSubscription("first", gqlRequest, first, errorMessage), qPrintable(errorMessage));
	QVERIFY2(bridge->RegisterSubscription("second", gqlRequest, second, errorMessage), qPrintable(errorMessage));
	QCOMPARE(transport->frames.size(), 1);
	QCOMPARE(transport->frames.first().value("type").toString(), QString("start"));
	const QString upstreamId = transport->frames.first().value("id").toString();
	QVERIFY(!upstreamId.isEmpty());

	imthttp::CWebSocketRequest update(*engine);
	QJsonObject frame{{"id", upstreamId}, {"type", "data"},
		{"payload", QJsonObject{{"data", QJsonObject{{"OnChanged", QJsonObject{{"id", "object"}}}}}}}};
	update.SetBody(QJsonDocument(frame).toJson(QJsonDocument::Compact));
	const auto deliveredIds = [&sent](){
		QStringList ids;
		for (const QByteArray& data : sent){
			ids.append(QJsonDocument::fromJson(data.mid(data.indexOf('{'))).object().value("id").toString());
		}
		ids.sort();
		return ids;
	};

	manager->ProcessRequest(update);
	QCOMPARE(deliveredIds(), (QStringList{"first", "second"}));
	QVERIFY(bridge->UnregisterSubscription("connection", "second"));
	QVERIFY2(bridge->RegisterSubscription("third", gqlRequest, third, errorMessage), qPrintable(errorMessage));
	QCOMPARE(transport->frames.size(), 1);
	sent.clear();
	manager->ProcessRequest(update);
	QCOMPARE(deliveredIds(), (QStringList{"first", "third"}));
	QVERIFY(bridge->UnregisterSubscription("connection", "first"));
	QCOMPARE(transport->frames.size(), 1);
	QVERIFY(bridge->UnregisterSubscription("connection", "third"));
	QCOMPARE(transport->frames.size(), 2);
	QCOMPARE(transport->frames.last().value("type").toString(), QString("stop"));
	QCOMPARE(transport->frames.last().value("id").toString(), upstreamId);
	sent.clear();
	manager->ProcessRequest(update);
	QVERIFY(sent.isEmpty());

	setToken(gqlRequest, "renewed-credential");
	QVERIFY2(bridge->RegisterSubscription("first", gqlRequest, restartedFirst, errorMessage), qPrintable(errorMessage));
	QVERIFY2(bridge->RegisterSubscription("third", gqlRequest, restartedThird, errorMessage), qPrintable(errorMessage));
	QCOMPARE(transport->frames.size(), 3);
	const auto restartedFrame = transport->frames.last();
	QCOMPARE(restartedFrame.value("type").toString(), QString("start"));
	QCOMPARE(restartedFrame.value("headers").toObject().value(QString(imtbase::s_authenticationTokenHeaderId)).toString(), QString("renewed-credential"));
	const QString restartedUpstreamId = restartedFrame.value("id").toString();
	QVERIFY(!restartedUpstreamId.isEmpty() && restartedUpstreamId != upstreamId);

	manager->ProcessRequest(update);
	QVERIFY(sent.isEmpty());
	frame.insert("id", restartedUpstreamId);
	update.SetBody(QJsonDocument(frame).toJson(QJsonDocument::Compact));
	manager->ProcessRequest(update);
	QCOMPARE(deliveredIds(), (QStringList{"first", "third"}));
	QVERIFY(bridge->UnregisterSubscription("connection", "first"));
	QCOMPARE(transport->frames.size(), 3);
	QVERIFY(bridge->UnregisterSubscription("connection", "third"));
	QCOMPARE(transport->frames.size(), 4);
	QCOMPARE(transport->frames.last().value("type").toString(), QString("stop"));
	QCOMPARE(transport->frames.last().value("id").toString(), restartedUpstreamId);
}


void CWebSocketCredentialsTest::ForwardedStartIsConfirmedByTheServerBehind()
{
	// ImtCore#1393: a client told of its subscription too early loses the events of the server behind until that one knows it
	icomp::TSimSharedComponentPtr<CUpstreamTransportComp> transport;
	transport->InitComponent();
	icomp::TSimSharedComponentPtr<imthttp::CWebSocketProtocolEngineComp> engine;
	engine->InitComponent();
	icomp::TSimSharedComponentPtr<imtclientgql::CSubscriptionManagerComp> manager;
	manager->SetRef("SubscriptionSender", transport);
	manager->SetRef("WebLoginStatus", transport);
	manager->SetRef("ProtocolEngine", engine);
	manager->InitComponent();

	QByteArrayList sent;
	icomp::TSimSharedComponentPtr<CResponseDispatcherComp> dispatcher;
	dispatcher->onResponse = [&sent](const QByteArray& data){ sent << data; };
	dispatcher->InitComponent();
	icomp::TSimSharedComponentPtr<imtservergql::CPublisherSubscriberBridgeComp> bridge;
	bridge->InsertMultiAttr("CommandIds", QByteArray("OnChanged"));
	bridge->SetRef("SubscriptionManager", manager);
	bridge->SetRef("RequestManager", dispatcher);
	bridge->InitComponent();

	imtgql::CGqlRequest gqlRequest(imtgql::IGqlRequest::RT_SUBSCRIPTION, "OnChanged");
	imtgql::CGqlFieldObject field;
	field.InsertField("id");
	gqlRequest.AddField("data", field);
	QVERIFY(bridge->IsStartConfirmedLater(gqlRequest));

	std::vector<std::unique_ptr<imthttp::CWebSocketRequest>> starts;
	const auto start = [&](const QByteArray& id, const QString& subprotocol = QString()){
		starts.push_back(std::make_unique<imthttp::CWebSocketRequest>(*engine));
		starts.back()->SetConnectionId("connection");
		starts.back()->SetSubprotocol(subprotocol);
		starts.back()->SetBody(R"({"id":")" + id + R"(","type":"start"})");
		QString errorMessage;
		return bridge->RegisterSubscription(id, gqlRequest, *starts.back(), errorMessage);
	};
	// The messages of the clients since the last call, as "type id"
	const auto takeSent = [&sent](){
		QStringList messages;
		for (const QByteArray& data : std::as_const(sent)){
			const QJsonObject message = QJsonDocument::fromJson(data.mid(data.indexOf('{'))).object();
			messages << message.value("type").toString() + ' ' + message.value("id").toString();
		}
		sent.clear();
		messages.sort();
		return messages;
	};

	QVERIFY(start("first"));
	QVERIFY(start("second"));
	QVERIFY(start("standard", "graphql-transport-ws"));
	QCOMPARE(transport->frames.size(), 1);
	const QString upstreamId = transport->frames.first().value("id").toString();
	QCOMPARE(takeSent(), QStringList());

	const auto answer = [&](const QString& type){
		imthttp::CWebSocketRequest message(*engine);
		message.SetBody(QJsonDocument(QJsonObject{{"id", upstreamId}, {"type", type}, {"payload", QJsonArray{QJsonObject{{"message", "Refused"}}}}}).toJson(QJsonDocument::Compact));
		manager->ProcessRequest(message);
	};
	answer("start_ack");
	QCOMPARE(takeSent(), (QStringList{"start_ack first", "start_ack second"}));

	// The server behind confirmed it already
	QVERIFY(start("third"));
	QCOMPARE(transport->frames.size(), 1);
	QCOMPARE(takeSent(), QStringList{"start_ack third"});

	// Confirmed again, e.g. after the connection to the server behind was restored: the clients know it
	answer("start_ack");
	QCOMPARE(takeSent(), QStringList());

	answer("error");
	QCOMPARE(takeSent(), (QStringList{"error first", "error second", "error standard", "error third"}));
	QVERIFY(start("fourth"));
	QCOMPARE(takeSent(), QStringList{"error fourth"});

	// Taken after all, e.g. with renewed credentials of this server
	answer("start_ack");
	QCOMPARE(takeSent(), (QStringList{"start_ack first", "start_ack fourth", "start_ack second", "start_ack third"}));

	for (const QByteArray& id : {"first", "second", "standard", "third", "fourth"}){
		QVERIFY(bridge->UnregisterSubscription("connection", id));
	}
}


void CWebSocketCredentialsTest::EndedForChangedAccessStartsAgainAtOnce_data()
{
	QTest::addColumn<QByteArray>("code");
	QTest::addColumn<bool>("isStartedAgain");
	QTest::newRow("permissions changed") << imtservergql::s_subscriptionPermissionsChangedCode << true;
	QTest::newRow("forbidden") << imtservergql::s_subscriptionForbiddenCode << false;
	QTest::newRow("session forbidden") << imtservergql::s_subscriptionSessionForbiddenCode << false;
	QTest::newRow("unauthorized") << imtservergql::s_subscriptionUnauthorizedCode << false;
}


void CWebSocketCredentialsTest::EndedForChangedAccessStartsAgainAtOnce()
{
	QFETCH(QByteArray, code);
	QFETCH(bool, isStartedAgain);

	icomp::TSimSharedComponentPtr<CUpstreamTransportComp> transport;
	transport->InitComponent();
	icomp::TSimSharedComponentPtr<imthttp::CWebSocketProtocolEngineComp> engine;
	engine->InitComponent();
	icomp::TSimSharedComponentPtr<imtclientgql::CSubscriptionManagerComp> manager;
	manager->SetRef("SubscriptionSender", transport);
	manager->SetRef("WebLoginStatus", transport);
	manager->SetRef("ProtocolEngine", engine);
	manager->InitComponent();

	icomp::TSimSharedComponentPtr<CResponseDispatcherComp> dispatcher;
	dispatcher->InitComponent();
	icomp::TSimSharedComponentPtr<imtservergql::CPublisherSubscriberBridgeComp> bridge;
	bridge->InsertMultiAttr("CommandIds", QByteArray("OnChanged"));
	bridge->SetRef("SubscriptionManager", manager);
	bridge->SetRef("RequestManager", dispatcher);
	bridge->InitComponent();

	imthttp::CWebSocketRequest start(*engine);
	start.SetConnectionId("connection");
	start.SetBody(R"({"id":"client","type":"start"})");
	imtgql::CGqlRequest gqlRequest(imtgql::IGqlRequest::RT_SUBSCRIPTION, "OnChanged");
	imtgql::CGqlFieldObject field;
	field.InsertField("id");
	gqlRequest.AddField("data", field);
	QString errorMessage;
	QVERIFY2(bridge->RegisterSubscription("client", gqlRequest, start, errorMessage), qPrintable(errorMessage));
	QCOMPARE(transport->frames.size(), 1);
	const QString upstreamId = transport->frames.first().value("id").toString();

	// The server ends the subscription with the code of its reason
	imthttp::CWebSocketRequest ended(*engine);
	const QJsonObject frame{{"id", upstreamId}, {"type", "error"},
		{"payload", QJsonArray{QJsonObject{{"message", "Ended"}, {"extensions", QJsonObject{{"type", "Warning"}, {"code", QString::fromUtf8(code)}}}}}}};
	ended.SetBody(QJsonDocument(frame).toJson(QJsonDocument::Compact));
	manager->ProcessRequest(ended);

	QCOMPARE(transport->frames.size(), isStartedAgain ? 2 : 1);
	if (isStartedAgain){
		QCOMPARE(transport->frames.last().value("type").toString(), QString("start"));
		QCOMPARE(transport->frames.last().value("id").toString(), upstreamId);
	}

	QVERIFY(bridge->UnregisterSubscription("connection", "client"));
}


void CWebSocketCredentialsTest::ForwardedHttpRefusal_data()
{
	QTest::addColumn<int>("upstreamStatus");
	QTest::addColumn<QByteArray>("requestContextToken");
	QTest::addColumn<int>("checkedAgain");
	QTest::addColumn<int>("expectedStatus");
	const int allowed = imtgql::IGqlContextCreator::CCS_OK;
	const int forbidden = imtgql::IGqlContextCreator::CCS_FORBIDDEN;
	const int unreadable = imtgql::IGqlContextCreator::CCS_INTERNAL_ERROR;
	QTest::newRow("unauthorized") << 401 << QByteArray() << allowed << int(imthttp::IProtocolEngine::SC_UNAUTHORIZED);
	QTest::newRow("forbidden") << 403 << QByteArray() << allowed << int(imthttp::IProtocolEngine::SC_OK);
	// The access cached here was older than the refusal, for example of an organization closed meanwhile
	QTest::newRow("forbidden here too") << 403 << QByteArray() << forbidden << int(imthttp::IProtocolEngine::SC_FORBIDDEN);
	QTest::newRow("forbidden, not checked again") << 403 << QByteArray() << unreadable << int(imthttp::IProtocolEngine::SC_OK);
	QTest::newRow("forbidden for another token") << 403 << QByteArray("upstream-credential-test") << forbidden << int(imthttp::IProtocolEngine::SC_OK);
	QTest::newRow("unauthorized for another token") << 401 << QByteArray("upstream-credential-test") << allowed << int(imthttp::IProtocolEngine::SC_OK);
}


void CWebSocketCredentialsTest::ForwardedHttpRefusal()
{
	QFETCH(int, upstreamStatus);
	QFETCH(QByteArray, requestContextToken);
	QFETCH(int, checkedAgain);
	QFETCH(int, expectedStatus);
	icomp::TSimSharedComponentPtr<CCredentialContextComp> creator;
	creator->requestContextToken = requestContextToken;
	creator->refusal = checkedAgain;
	creator->refusedFromContext = checkedAgain == imtgql::IGqlContextCreator::CCS_OK ? 0 : 2;
	creator->InitComponent();
	icomp::TSimSharedComponentPtr<CUpstreamHttpRefusalComp> client;
	client->httpStatus = upstreamStatus;
	client->InitComponent();
	icomp::TSimSharedComponentPtr<imtclientgql::CGqlRemoteRepresentationControllerComp> proxy;
	proxy->InsertMultiAttr("CommandIds", QByteArray("GetTenantList"));
	proxy->SetRef("ApiClient", client);
	proxy->InitComponent();
	icomp::TSimSharedComponentPtr<CTestableHttpServletComp> servlet;
	servlet->SetRef("GqlContextCreator", creator);
	servlet->InsertMultiRef("GqlRequestHandler", proxy);
	servlet->InitComponent();

	imthttp::CHttpProtocolEngineComp engine;
	imthttp::CHttpRequest request(*servlet, engine);
	request.SetBody(R"({"query":"query GetTenantList { GetTenantList { id } }"})");
	const QByteArray token = "user-credential-test";
	const auto response = servlet->OnPost({}, {}, {{imtbase::s_authenticationTokenHeaderId, token}}, request);
	QVERIFY(response.IsValid());
	QCOMPARE(client->forwardedToken, requestContextToken.isEmpty() ? token : requestContextToken);
	QCOMPARE(response->GetStatusCode(), expectedStatus);
	const QByteArrayList expectedInvalidations = requestContextToken.isEmpty() ? QByteArrayList{token} : QByteArrayList();
	QCOMPARE(creator->invalidatedTokens, expectedInvalidations);
	if (expectedStatus == imthttp::IProtocolEngine::SC_OK){
		const auto errors = QJsonDocument::fromJson(response->GetData()).object().value("errors").toArray();
		QCOMPARE(errors.first().toObject().value("message").toString(), QString("Upstream rejected the request"));
		QCOMPARE(errors.first().toObject().value("extensions").toObject().value("type").toString(), QString("Warning"));
	}
}


I_ADD_TEST(CWebSocketCredentialsTest);
