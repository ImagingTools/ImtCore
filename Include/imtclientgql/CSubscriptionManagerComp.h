// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QFuture>
#include <QtCore/QHash>
#include <QtCore/QMutex>
#include <QtCore/QPromise>
#include <QtCore/QReadWriteLock>
#include <QtCore/QTimer>

// stdlib
#include <atomic>
#include <memory>

// ACF includes
#include <ilog/TLoggerCompWrap.h>
#include <imod/IModel.h>
#include <imod/CSingleModelObserverBase.h>

// ImtCore includes
#include <imtauth/IAccessTokenProvider.h>
#include <imtcom/IConnectionStatusProvider.h>
#include <imthttp/ITransport.h>
#include <imthttp/IResponseDispatcher.h>
#include <imthttp/IRequestServlet.h>
#include <imthttp/IProtocolEngine.h>
#include <imtgql/CGqlRequest.h>
#include <imtclientgql/IAsyncGqlClient.h>
#include <imtclientgql/IGqlSubscriptionManager.h>
#include <imtclientgql/IServerCredentialProvider.h>


namespace imtclientgql
{


/**
	Subscription manager and **asynchronous** outbound GQL client over WebSocket.

	Implements \c IAsyncGqlClient only (no nested event loop).
	For synchronous \c IGqlClient semantics, wire \c CGqlClientSyncAdapterComp
	on top of this component (see WebSocketServerFramework).
*/
class CSubscriptionManagerComp:
			public QObject,
			public ilog::CLoggerComponentBase,
			public imod::CSingleModelObserverBase,
			virtual public IGqlSubscriptionManager,
			virtual public imthttp::IRequestServlet,
			virtual public IAsyncGqlClient
{
	Q_OBJECT
public:
	typedef ilog::CLoggerComponentBase BaseClass;

	typedef IAsyncGqlClient::GqlRequestPtr GqlRequestPtr;
	typedef IAsyncGqlClient::GqlResponsePtr GqlResponsePtr;
	typedef IAsyncGqlClient::GqlResult GqlResult;

	CSubscriptionManagerComp();

	I_BEGIN_COMPONENT(CSubscriptionManagerComp);
		I_REGISTER_INTERFACE(IGqlSubscriptionManager);
		I_REGISTER_INTERFACE(IAsyncGqlClient);
		I_REGISTER_INTERFACE(imthttp::IRequestServlet);
		I_ASSIGN(m_subscriptionSenderCompPtr, "SubscriptionSender", "Subscription sender", false, "SubscriptionSender");
		I_ASSIGN(m_requestManagerCompPtr, "RequestManager", "Response dispatcher for sending a request", false, "RequestManager");
		I_ASSIGN(m_engineCompPtr, "ProtocolEngine", "Protocol engine for subscription", true, "ProtocolEngine");
		I_ASSIGN(m_connectionStatusProviderCompPtr, "WebLoginStatus", "Web login status", false, "WebLoginStatus");
		I_ASSIGN_TO(m_connectionStatusProviderModelCompPtr, m_connectionStatusProviderCompPtr, true);
		I_ASSIGN(m_accessTokenProviderCompPtr, "AccessTokenProvider", "Provider of the current access token", false, "AccessTokenProvider");
		I_ASSIGN_TO(m_accessTokenProviderModelCompPtr, m_accessTokenProviderCompPtr, false);
		I_ASSIGN(m_requestTimeoutMsAttrPtr, "RequestTimeoutMs", "Async request timeout (ms)", false, 100000);
		I_ASSIGN(m_serverCredentialCompPtr, "ServerCredentialProvider", "Token of this server, sent with every message to prove the product it comes through", false, "ServerCredentialProvider");
		I_ASSIGN_TO(m_serverCredentialModelCompPtr, m_serverCredentialCompPtr, false);
		I_ASSIGN(m_refusedRetryIntervalSecAttrPtr, "RefusedRetryIntervalSec", "Seconds after which a refused subscription is sent again, such as one made before this server was authorized at the server of the subscription", true, 10);
		I_ASSIGN(m_forwardUserTokenAttrPtr, "ForwardUserToken", "Send the token of the user of a request on. Disabled, this server acts with its own token: the server behind it does not know the users of this one", true, true);
	I_END_COMPONENT;

	// reimplemented (imtclientgql::IGqlSubscriptionManager)
	virtual QByteArray RegisterSubscription(
			const imtgql::IGqlRequest& subscriptionRequest,
			imtclientgql::IGqlSubscriptionClient& subscriptionClient) override;
	/**
		With a 'SubscriptionSender', the last client of a subscription ends it at the server as well (a "stop" message).
	*/
	virtual bool UnregisterSubscription(
			const QByteArray& subscriptionId,
			const imtclientgql::IGqlSubscriptionClient& subscriptionClient) override;
	virtual IGqlSubscriptionClient::SubscriptionStatus GetSubscriptionStatus(const QByteArray& subscriptionId) const override;

	// reimplemented (imod::CSingleModelObserverBase)
	virtual void OnUpdate(const istd::IChangeable::ChangeSet& changeSet) override;

	// reimplemented (imthttp::IRequestServlet)
	virtual bool IsCommandSupported(const QByteArray& commandId) const override;
	virtual imthttp::ConstResponsePtr ProcessRequest(const imthttp::IRequest& request, const QByteArray& subCommandId = QByteArray()) const override;

	// reimplemented (IAsyncGqlClient)
	virtual QFuture<GqlResult> SendRequest(
				GqlRequestPtr requestPtr,
				imtbase::IUrlParam* urlParamPtr = nullptr) const override;

protected:
	virtual bool SubscriptionRegister(const imtgql::CGqlRequest& subscriptionRequest, const QByteArray& subscriptionId) const;
	virtual bool SubscriptionUnregister(const imtgql::CGqlRequest& subscriptionRequest, const QByteArray& subscriptionId) const;
	virtual bool SendRequestInternal(const imtgql::IGqlRequest& request, imthttp::ConstRequestPtr& requestPtr) const;

	// reimplemented (icomp::CComponentBase)
	virtual void OnComponentCreated() override;
	virtual void OnComponentDestroyed() override;

protected:
	/**
		Re-send the "start" message of every known subscription.
		The server binds a subscription to the identity presented at registration
		time, so a replaced access token has to be carried to it explicitly.
		Every re-registration is preceded by a "stop" message with the same
		subscription ID, because server side controllers append a new
		registration instead of replacing the existing one.
	*/
	void ReregisterSubscriptions() const;

	class AccessTokenObserver: public imod::CSingleModelObserverBase
	{
	public:
		AccessTokenObserver(CSubscriptionManagerComp& parent);

	protected:
		// reimplemented (imod::CSingleModelObserverBase)
		virtual void OnUpdate(const istd::IChangeable::ChangeSet& changeSet) override;

	private:
		CSubscriptionManagerComp& m_parent;
	};

Q_SIGNALS:
	void OnQueryDataReceived(int resultCode = 1) const;

private:
	void UpdateCustomerSubscriptionStatuses(const QByteArray& subscriptionId, const QString& message = QString()) const;

	QByteArray GetServerToken() const;

	/**
		The server acts with its own token: for its own subscriptions, and for all when it does not send the tokens of its users on.
	*/
	bool IsServerPrincipal(const imtgql::IGqlContext* contextPtr) const;

	/**
		A refused subscription is sent again after a while: the reason may be gone while the connection stays.
	*/
	void ScheduleRefusedRetry() const;

	/**
		Send the refused subscriptions again, or only the one given.
	*/
	void RetryRefusedSubscriptions(const QByteArray& subscriptionId = QByteArray()) const;
	virtual imthttp::ConstResponsePtr CreateErrorResponse(const QByteArray& errorMessage, const imthttp::IRequest& request) const;

	struct PendingAsync
	{
		std::shared_ptr<QPromise<GqlResult>> promisePtr;
		GqlRequestPtr requestPtr;
	};

	void CompletePending(const QString& key, const QByteArray& body, bool isError) const;
	void FailPending(const QString& key, ErrorCategory category, const QString& message) const;

	/**
		One client's registration in one subscription. Held by shared_ptr so it outlives
		its entry in m_registeredClients, which UnregisterSubscription() can drop while a
		dispatch is still walking its copy of the client list.
	*/
	class ClientRegistration
	{
	public:
		IGqlSubscriptionClient* clientPtr = nullptr;
		int referenceCount = 1; // Guarded by m_registeredClientsMutex.

		/**
			Held across every callback to this client; UnregisterSubscription() acquires
			it to wait one out, which is the revocation guarantee of
			IGqlSubscriptionManager.

			Recursive so that unregistering from inside this client's own callback passes
			straight through instead of deadlocking on a frame that cannot be waited for.
		*/
		QRecursiveMutex dispatchMutex;

		/// Cleared by UnregisterSubscription(). Guarded by dispatchMutex.
		bool isRegistered = true;
	};

private:
	I_REF(imthttp::ITransport, m_subscriptionSenderCompPtr);
	I_REF(imthttp::IResponseDispatcher, m_requestManagerCompPtr);
	I_REF(imtcom::IConnectionStatusProvider, m_connectionStatusProviderCompPtr);
	I_REF(imod::IModel, m_connectionStatusProviderModelCompPtr);
	I_REF(imtauth::IAccessTokenProvider, m_accessTokenProviderCompPtr);
	I_REF(imod::IModel, m_accessTokenProviderModelCompPtr);
	I_REF(imthttp::IProtocolEngine, m_engineCompPtr);
	I_ATTR(int, m_requestTimeoutMsAttrPtr);
	I_ATTR(int, m_refusedRetryIntervalSecAttrPtr);
	I_ATTR(bool, m_forwardUserTokenAttrPtr);
	I_REF(IServerCredentialProvider, m_serverCredentialCompPtr);
	I_REF(imod::IModel, m_serverCredentialModelCompPtr);
	mutable std::atomic<bool> m_isRefusedRetryScheduled = false;

	AccessTokenObserver m_accessTokenObserver;
	// The subscriptions refused while this server waited for its token are sent with it
	AccessTokenObserver m_serverCredentialObserver;

	class SubscriptionHelper
	{
	public:
		imtgql::CGqlRequest m_request;
		QByteArray m_clientId;
		IGqlSubscriptionClient::SubscriptionStatus m_status = IGqlSubscriptionClient::SS_UNKNOWN;
		bool m_isRegistrationSent = false; // over the current connection, the answer is awaited
		bool m_isRefusalReported = false; // once, a retry is refused the same way
		bool m_isRefusedForCredentials = false; // only a new token helps: no retry with the same one
		QList<std::shared_ptr<ClientRegistration>> m_clients;
	};

	mutable QMap <QByteArray, SubscriptionHelper> m_registeredClients;
	// Subscription sends hold this lock, so credential getters and the queued transport must not re-enter the manager.
	mutable QMutex m_registeredClientsMutex;

	mutable QHash<QString, PendingAsync> m_pendingAsync;
	mutable QMutex m_pendingAsyncMutex;
	int m_requestTimeoutMs = 100000;
};


} // namespace imtclientgql
