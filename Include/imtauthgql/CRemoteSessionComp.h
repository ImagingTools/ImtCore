// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QDeadlineTimer>
#include <QtCore/QMutex>
#include <QtCore/QObject>
#include <QtCore/QWaitCondition>

// ACF includes
#include <ilog/TLoggerCompWrap.h>
#include <iprm/ITextParam.h>

// ImtCore includes
#include <imtauth/IAccessTokenProvider.h>
#include <imtbase/IUrlParam.h>
#include <imtclientgql/IGqlClient.h>
#include <imtclientgql/IRemoteSession.h>


namespace imtauthgql
{


/**
	Session of this application with a remote server under an account of its own, signed in by its login and password.

	It signs in for the first request and again after the remote server refused the token; the requests of other threads
	wait for that sign-in and take its outcome. No lock is held across the sign-in: a synchronous request waits in a nested
	event loop of its thread, and a request that comes from that loop fails at once instead of waiting for ever.
	After a refused sign-in it does not try again with the same login and password for 'RefusedSignInPause': a server may
	lock an account after a few failed attempts. The refusal is not kept for ever, because a GraphQL error of the sign-in
	is not always final (the authorization server is restarting, the account is locked for a while). Another login or
	password is tried at once. A failed connection is no refusal: the next request tries again.
	When the login or the password changes, the next request drops the token of the previous ones and signs in again.

	The token is issued for the product of the remote server ('ProductId'), and the requests name that product,
	not the product of this application. A new token is announced to the model observers (subscription managers)
	in the thread of the application, which needs an event loop; register the component with icomp::TModelCompWrap.
	The thread that creates the component does not matter: ACF creates a referenced component when it is first used,
	e.g. in the thread of a WebSocket connection, which ends with the connection.
*/
class CRemoteSessionComp:
			public ilog::CLoggerComponentBase,
			virtual public imtclientgql::IRemoteSession,
			virtual public imtauth::IAccessTokenProvider
{
public:
	typedef ilog::CLoggerComponentBase BaseClass;

	I_BEGIN_COMPONENT(CRemoteSessionComp);
		I_REGISTER_INTERFACE(imtclientgql::IRemoteSession);
		I_REGISTER_INTERFACE(imtauth::IAccessTokenProvider);
		I_ASSIGN(m_apiClientCompPtr, "ApiClient", "API client connected to the remote server", true, "ApiClient");
		I_ASSIGN(m_urlParamCompPtr, "UrlParam", "Optional URL override of the remote server, the same as for its requests", false, "UrlParam");
		I_ASSIGN(m_loginParamCompPtr, "LoginParam", "Login of the account of this application on the remote server", true, "LoginParam");
		I_ASSIGN(m_passwordParamCompPtr, "PasswordParam", "Password of the account of this application on the remote server", true, "PasswordParam");
		I_ASSIGN(m_productIdAttrPtr, "ProductId", "ID of the product of the remote server: the token is issued for it", true, "");
		I_ASSIGN(m_refusedSignInPauseAttrPtr, "RefusedSignInPause", "Time in s within which a refused sign-in is not tried again with the same login and password; not shorter than the lockout period of the remote server", true, 900);
	I_END_COMPONENT;

	// reimplemented (imtclientgql::IRemoteSession)
	virtual imtgql::IGqlContextSharedPtr CreateRequestContext(QString& error) override;
	virtual void OnTokenRejected(const QByteArray& token) override;

	// reimplemented (imtauth::IAccessTokenProvider)
	/**
		The current token; empty before the first sign-in. It never signs in itself.
	*/
	virtual QByteArray GetToken(const QByteArray& userId) const override;

protected:
	// reimplemented (icomp::CComponentBase)
	virtual void OnComponentCreated() override;

private:
	/**
		The current token, or the token of a new sign-in; a token of another login or password is not used.
		The login and the password are read once: a request that waits for the sign-in of another account takes neither
		its token nor its failure, it signs in itself.
		\return empty on failure
	*/
	QByteArray ObtainToken(QString& error);
	/**
		Signs in with the login and the password and keeps the outcome. It is called with stateLocker locked
		and unlocks it for the time of the request.
		\return the new token, empty on failure
	*/
	QByteArray SignIn(const QString& login, const QString& password, QMutexLocker<QMutex>& stateLocker, QString& error);
	/**
		Sends the sign-in request; it touches no state of the session.
		\param isRefused [OUTPUT] - the remote server refused the login and the password (not a failed connection)
		\return the token, empty on failure
	*/
	QByteArray RequestToken(const QString& login, const QString& password, bool& isRefused, QString& error) const;
	void AnnounceTokenChange();

private:
	I_REF(imtclientgql::IGqlClient, m_apiClientCompPtr);
	I_REF(imtbase::IUrlParam, m_urlParamCompPtr);
	I_REF(iprm::ITextParam, m_loginParamCompPtr);
	I_REF(iprm::ITextParam, m_passwordParamCompPtr);
	I_ATTR(QByteArray, m_productIdAttrPtr);
	I_ATTR(int, m_refusedSignInPauseAttrPtr);

	mutable QMutex m_stateMutex;
	QByteArray m_token;
	// The login and the password the token was issued for (hashed)
	QByteArray m_tokenCredentialsHash;
	// The thread of the sign-in in progress, if there is one; the other threads wait for its end
	QThread* m_signInThreadPtr = nullptr;
	QWaitCondition m_signInFinished;
	quint64 m_finishedSignInCount = 0;
	// The login and the password of the last sign-in (hashed), and why it failed; the error is empty after a successful one
	QByteArray m_lastSignInCredentialsHash;
	QString m_lastSignInError;
	// The login and the password the remote server refused (hashed), and why; they are not sent again before the deadline
	QByteArray m_refusedCredentialsHash;
	QString m_refusalMessage;
	QDeadlineTimer m_refusalDeadline;
	// Lives in the thread of the application: the observers get the token change there
	QObject m_announcementContext;
};


} // namespace imtauthgql
