// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QElapsedTimer>
#include <QtCore/QMutex>
#include <QtCore/QObject>
#include <QtCore/QTimer>

// ACF includes
#include <ibase/IApplicationInfo.h>
#include <ilog/TLoggerCompWrap.h>
#include <iprm/ITextParam.h>

// ImtCore includes
#include <imtclientgql/IAsyncGqlClient.h>
#include <imtclientgql/IServerCredentialProvider.h>
#include <imtcrypt/ISecretStore.h>
#include <GeneratedFiles/imtauthsdl/SDL/1.0/CPP/ServerTokens_fwd.h>


namespace imtclientgql
{


/**
	Token of this server for a remote server, obtained by registering this server there.

	At its first start the server generates its instance ID and a secret and keeps them in its secret store. It registers
	itself at the remote server and asks again until an administrator there authorizes it, then it gets its token and keeps
	it in the store too. Only the server that knows the secret gets the token. A rejected or removed server drops its token
	and waits for a new authorization, for which it asks more often. The administrator compares the verification code this server logs with the one shown there.
	A new, loaded or dropped token is announced to the model observers; register the component with icomp::TModelCompWrap.
*/
class CEnrollingServerCredentialProviderComp:
			public QObject,
			public ilog::CLoggerComponentBase,
			virtual public IServerCredentialProvider
{
	Q_OBJECT
public:
	typedef ilog::CLoggerComponentBase BaseClass;

	I_BEGIN_COMPONENT(CEnrollingServerCredentialProviderComp);
		I_REGISTER_INTERFACE(IServerCredentialProvider);
		I_ASSIGN(m_serverProductIdAttrPtr, "ServerProductId", "Product of the remote server; it names the secrets of this server for it", true, "");
		I_ASSIGN(m_productIdAttrPtr, "ProductId", "Product of this server", true, "");
		I_ASSIGN(m_applicationInfoCompPtr, "ApplicationInfo", "Name and version of this product shown to the administrator of the remote server", false, "ApplicationInfo");
		I_ASSIGN(m_productNameAttrPtr, "ProductName", "Name of this product for its users, shown by the remote server; the product name of ApplicationInfo when it is empty", false, "");
		I_ASSIGN(m_instanceNameCompPtr, "InstanceNameParam", "Name of this server shown there, a setting; the host name when it is empty. A catalog of installations takes it as the client ID", false, "InstanceNameParam");
		I_ASSIGN(m_secretStoreCompPtr, "SecretStore", "Secret store of this server: instance ID, secret and token; without it this server does not register and has no token", false, "SecretStore");
		I_ASSIGN(m_asyncClientCompPtr, "AsyncClient", "Client of the remote server sending no token", true, "AsyncClient");
		I_ASSIGN(m_pollIntervalAttrPtr, "PollInterval", "Pause in ms between the requests to the remote server: an authorization, a rejection or a removal there reaches this server within it", true, 30000);
	I_END_COMPONENT;

	// reimplemented (imtclientgql::IServerCredentialProvider)
	virtual QByteArray GetServerToken() const override;
	virtual AuthorizationStatus GetAuthorizationStatus() const override;
	virtual void CheckAuthorization() override;

protected:
	// reimplemented (icomp::CComponentBase)
	virtual void OnComponentCreated() override;
	virtual void OnComponentDestroyed() override;

private:
	QByteArray GetSecretName(const char* key) const;

	/**
		Read the identity of this server from the store, creating it at the first start.
	*/
	bool LoadIdentity();
	QString GetInstanceName() const;
	void SendRequest();
	void OnRequestFinished(const GqlModelResult<sdl::V1_0::imtauth::CRequestServerEnrollmentPayload>& result);
	/**
		Keep and announce a new token; returns false if it is the token already held.
	*/
	bool SetToken(const QByteArray& token);
	void ScheduleRequest();
	void CheckNow();

private:
	I_ATTR(QByteArray, m_serverProductIdAttrPtr);
	I_ATTR(QByteArray, m_productIdAttrPtr);
	I_REF(ibase::IApplicationInfo, m_applicationInfoCompPtr);
	I_ATTR(QString, m_productNameAttrPtr);
	I_REF(iprm::ITextParam, m_instanceNameCompPtr);
	I_REF(imtcrypt::ISecretStore, m_secretStoreCompPtr);
	I_REF(IAsyncGqlClient, m_asyncClientCompPtr);
	I_ATTR(int, m_pollIntervalAttrPtr);

	mutable QMutex m_mutex;
	QByteArray m_token;
	QByteArray m_instanceId;
	QByteArray m_secret;
	bool m_isIdentityLoaded = false;
	QString m_lastStatus;
	QString m_lastError;
	QByteArrayList m_scopes;
	bool m_areScopesKnown = false;
	AuthorizationStatus m_authorizationStatus = AS_UNKNOWN;
	QTimer m_requestTimer;
	QElapsedTimer m_lastRequestClock;
};


} // namespace imtclientgql


