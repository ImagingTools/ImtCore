// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QMutex>

// ACF includes
#include <ibase/IApplicationInfo.h>
#include <ilog/TLoggerCompWrap.h>
#include <iprm/ITextParam.h>

// ImtCore includes
#include <imtauth/CExternalLoginRecordStore.h>
#include <imtauth/IAccountSignInController.h>
#include <imtauth/IExternalLoginController.h>
#include <imtauth/IJwtSessionController.h>
#include <imtauth/IMfaManager.h>
#include <imtbase/IObjectCollection.h>


namespace imtauth
{


/**
	Makes the server itself a sign-in provider: applications offer "Sign in with <server>" next to the external providers,
	and the user signs in once in the browser for all of them (single sign-on).

	The provider is offered while SignInUrl is set: the public URL of the sign-in page (AccountSignInServlet), with HTTPS
	or on the loopback address. All other providers are passed on to ExternalLoginController.

	The sign-in of the browser lasts as long as the session the page opened, at most BrowserSessionLifetime: a new password,
	a disabled account and a session closed by the administrator end it too. It also ends when the user signs out in an
	application it opened.

	\ingroup Authorization
*/
class CAccountLoginControllerComp:
			public ilog::CLoggerComponentBase,
			virtual public IExternalLoginController,
			virtual public IAccountSignInController
{
public:
	typedef ilog::CLoggerComponentBase BaseClass;

	/**
		Type of this provider in ProviderInfo.
	*/
	static const QByteArray s_providerType;

	I_BEGIN_COMPONENT(CAccountLoginControllerComp);
		I_REGISTER_INTERFACE(IExternalLoginController);
		I_REGISTER_INTERFACE(IExternalLoginCallbackHandler);
		I_REGISTER_INTERFACE(IAccountSignInController);
		I_ASSIGN(m_externalLoginControllerCompPtr, "ExternalLoginController", "Sign-in with the external providers, offered as well", false, "ExternalLoginController");
		I_ASSIGN(m_signInUrlParamCompPtr, "SignInUrlParam", "Public URL of the sign-in page from the settings, e.g. https://auth.example.com/Puma/SignIn; the provider is off while it is empty", false, "SignInUrlParam");
		I_ASSIGN(m_providerIdAttrPtr, "ProviderId", "ID of the provider", true, "account");
		I_ASSIGN(m_providerNameAttrPtr, "ProviderName", "Name of the provider shown to the users; empty: the name of the application", true, "");
		I_ASSIGN(m_applicationInfoCompPtr, "ApplicationInfo", "Application, its name is shown to the users", false, "ApplicationInfo");
		I_ASSIGN(m_userCollectionCompPtr, "UserCollection", "Users of the server", true, "UserCollection");
		I_ASSIGN(m_jwtSessionControllerCompPtr, "JwtSessionController", "Sessions of the users; the provider is off without it", false, "JwtSessionController");
		I_ASSIGN(m_mfaManagerCompPtr, "MfaManager", "Second factors of the users", false, "MfaManager");
		I_ASSIGN(m_recordCollectionCompPtr, "RecordCollection", "Pending logins and signed-in browsers shared by the instances of the server, kept in memory if not set", false, "RecordCollection");
		I_ASSIGN(m_loginTimeoutAttrPtr, "LoginTimeout", "Seconds a started login waits for the user", true, 600);
		I_ASSIGN(m_browserSessionLifetimeAttrPtr, "BrowserSessionLifetime", "Seconds a browser stays signed in at most; 0: the user signs in each time", true, 28800);
	I_END_COMPONENT;

	// reimplemented (imtauth::IExternalLoginController)
	virtual Providers GetProviders() const override;
	virtual bool BeginLogin(
				const QByteArray& providerId,
				const QByteArray& productId,
				const QByteArray& linkUserId,
				const QByteArray& languageId,
				QByteArray& loginId,
				QString& authorizationUrl,
				QString& errorMessage) const override;
	virtual LoginResult TakeLoginResult(const QByteArray& loginId) const override;
	virtual LinkedAccounts GetLinkedAccounts(const QByteArray& userId) const override;
	virtual bool UnlinkAccount(const QByteArray& userId, const QByteArray& providerId, QString& errorMessage) const override;
	virtual ProviderInfo FindProviderForEmail(const QString& email) const override;
	virtual ProviderInfo GetRequiredProviderForEmail(const QString& email) const override;
	virtual bool ReturnLoginResult(const QByteArray& loginId, const LoginResult& result) const override;
	virtual bool RegisterSession(const QByteArray& sessionId, const LoginResult& result, const QDateTime& expiresAt) const override;
	virtual QString EndSession(const QByteArray& sessionId) const override;
	virtual bool HandleBackchannelLogout(const QByteArray& logoutToken, QByteArrayList& sessionIds, QString& errorMessage) const override;
	virtual bool HandleFrontchannelLogout(
				const QByteArray& browserKey,
				const QString& issuer,
				const QString& providerSessionId,
				QByteArrayList& sessionIds,
				QString& errorMessage) const override;
	virtual AccountSyncResult SynchronizeAccounts() const override;

	// reimplemented (imtauth::IExternalLoginCallbackHandler)
	virtual bool HandleCallback(
				const QByteArray& state,
				const QByteArray& code,
				const QString& providerError,
				QString& message,
				QByteArray& browserKey) const override;

	// reimplemented (imtauth::IAccountSignInController)
	virtual QString GetSignInUrl() const override;
	virtual bool FindSignIn(const QByteArray& state, PendingSignIn& signIn) const override;
	virtual bool FindBrowserAccount(const QByteArray& browserKey, BrowserAccount& account) const override;
	virtual SignInStatus CompleteSignIn(
				const QByteArray& state,
				const QByteArray& accessToken,
				bool isSecondFactorEntered,
				QByteArray& browserKey) const override;
	virtual SignInStatus ContinueSignIn(const QByteArray& state, const QByteArray& browserKey) const override;
	virtual bool CancelSignIn(const QByteArray& state) const override;

protected:
	// reimplemented (icomp::CComponentBase)
	virtual void OnComponentCreated() override;

private:
	/**
		Sign-in of a browser, stored under the hash of its key.
	*/
	struct BrowserSession
	{
		QByteArray userId;
		/// Session the page opened; the browser is signed in only while it exists
		QByteArray sessionId;
		bool isSecondFactorChecked = false;
	};

	bool IsOwnProvider(const QByteArray& providerId) const;
	bool FindPendingLogin(const QByteArray& state, CExternalLoginRecord& record) const;

	/**
		Store the result of a pending login. The state is cleared: the page cannot finish the same login again.
	*/
	bool FinishLogin(CExternalLoginRecord record, LoginResult result) const;

	bool FindBrowserSession(const QByteArray& browserKey, BrowserSession& session, BrowserAccount& account) const;

	/**
		Forget the sign-in of a browser and close its session.
	*/
	void RemoveBrowserSession(const QByteArray& recordId) const;
	void RemoveExpiredRecords() const;

	static QByteArray SerializeResult(const LoginResult& result);
	static bool DeserializeResult(const QByteArray& data, LoginResult& result);
	static QByteArray CreateRandomString();

private:
	I_REF(IExternalLoginController, m_externalLoginControllerCompPtr);
	I_REF(iprm::ITextParam, m_signInUrlParamCompPtr);
	I_ATTR(QByteArray, m_providerIdAttrPtr);
	I_TEXTATTR(m_providerNameAttrPtr);
	I_REF(ibase::IApplicationInfo, m_applicationInfoCompPtr);
	I_REF(imtbase::IObjectCollection, m_userCollectionCompPtr);
	I_REF(IJwtSessionController, m_jwtSessionControllerCompPtr);
	I_REF(IMfaManager, m_mfaManagerCompPtr);
	I_REF(imtbase::IObjectCollection, m_recordCollectionCompPtr);
	I_ATTR(int, m_loginTimeoutAttrPtr);
	I_ATTR(int, m_browserSessionLifetimeAttrPtr);

	mutable CExternalLoginRecordStore m_recordStore;
	mutable QMutex m_cleanupMutex;
	mutable QDateTime m_lastCleanup;
};


} // namespace imtauth


