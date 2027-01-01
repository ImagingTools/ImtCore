// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QDateTime>
#include <QtCore/QList>
#include <QtCore/QString>

// ImtCore includes
#include <imtauth/IExternalLoginCallbackHandler.h>


namespace imtauth
{


/**
	Sign-in with external identity providers (authorization code flow) and the external
	accounts linked to the users.

	A login is started by the UI client with BeginLogin, which returns the provider URL the
	user opens in a browser and a login ID known only to the client. The provider redirects
	the browser to the server callback (HandleCallback); the client polls TakeLoginResult
	with the login ID until the login is finished.

	\ingroup Authorization
*/
class IExternalLoginController: virtual public IExternalLoginCallbackHandler
{
public:
	struct ProviderInfo
	{
		QByteArray id;
		QString name;
		QByteArray type;
	};

	typedef QList<ProviderInfo> Providers;

	struct LinkedAccount
	{
		QByteArray providerId;
		QString email;
		QDateTime linkedAt;
		QDateTime lastSignInAt;
	};

	typedef QList<LinkedAccount> LinkedAccounts;

	enum LoginStatus
	{
		/**
			Unknown or expired login ID, or the result was already taken.
		*/
		LS_UNKNOWN,
		/**
			The provider has not redirected the browser back yet.
		*/
		LS_PENDING,
		/**
			The user is authenticated, the result holds the user ID.
		*/
		LS_SIGNED_IN,
		/**
			The external account was linked to the user who started the login.
		*/
		LS_LINKED,
		LS_FAILED
	};

	struct LoginResult
	{
		LoginStatus status = LS_UNKNOWN;
		QByteArray userId;
		QByteArray productId;
		/// Language of the application that started the login, e.g. "de_DE"; empty if it named none.
		QByteArray languageId;
		QString message;

		QByteArray providerId;

		/**
			The provider reported a sign-in with more than one factor ('amr' or 'acr' claim).
		*/
		bool isMultiFactorAuthenticated = false;

		/**
			This server has checked the local second factor during the login already (sign-in with an account of the server
			itself, CAccountLoginControllerComp), so the code is not asked for again.
		*/
		bool isSecondFactorChecked = false;

		/**
			Times the login was given back to wait for the code of the local second factor (see ReturnLoginResult).
		*/
		int secondFactorAttempts = 0;

		/**
			Account at the provider ('sub'), its session at the provider ('sid', if sent) and the ID token, kept on
			the server for the sign-out at the provider. Never sent to the client.
		*/
		QString subject;
		QString providerSessionId;
		QString idToken;

		/**
			Hash of the browser key of the sign-in (see IExternalLoginCallbackHandler::HandleCallback). Never sent to the client.
		*/
		QByteArray browserKeyHash;
	};

	/**
		Result of a comparison of the linked accounts with the directories of their providers.
	*/
	struct AccountSyncResult
	{
		/**
			Accounts the directories answered for.
		*/
		int checkedCount = 0;

		/**
			Users disabled because their account was disabled or deleted in the directory.
		*/
		int disabledCount = 0;

		/**
			Users enabled again: the comparison had disabled them, and their account is enabled again.
		*/
		int enabledCount = 0;

		/**
			Accounts the directories could not answer for; nothing was changed for them.
		*/
		int unknownCount = 0;

		/**
			False if not every linked account could be read, or a provider was skipped.
		*/
		bool isComplete = true;
	};

	virtual Providers GetProviders() const = 0;

	/**
		Start a login with the provider.
		\param linkUserId	empty to sign in, otherwise the user the external account is linked to.
		\param languageId	language of the application, in which a page of this server is shown; empty for the language of the browser.
		\param loginId		[out] secret ID of the login, used to take the result.
		\param authorizationUrl	[out] URL of the provider the user has to open.
	*/
	virtual bool BeginLogin(
				const QByteArray& providerId,
				const QByteArray& productId,
				const QByteArray& linkUserId,
				const QByteArray& languageId,
				QByteArray& loginId,
				QString& authorizationUrl,
				QString& errorMessage) const = 0;

	/**
		Current state of the login. A finished login (signed in, linked or failed) is returned once.
	*/
	virtual LoginResult TakeLoginResult(const QByteArray& loginId) const = 0;

	virtual LinkedAccounts GetLinkedAccounts(const QByteArray& userId) const = 0;

	/**
		Remove the link of the user's account at the provider. Refused for the last sign-in method of a user without password.
	*/
	virtual bool UnlinkAccount(const QByteArray& userId, const QByteArray& providerId, QString& errorMessage) const = 0;

	/**
		Provider of the organization owning the domain of the e-mail (home realm discovery), empty ID if none.
	*/
	virtual ProviderInfo FindProviderForEmail(const QString& email) const = 0;

	/**
		Provider that is the only way to sign in for the domain of the e-mail, empty ID if the password may be used.
	*/
	virtual ProviderInfo GetRequiredProviderForEmail(const QString& email) const = 0;

	/**
		Give a signed-in login back after its result was taken, so the client can still enter the code of the local
		second factor. The caller counts each return in secondFactorAttempts; refused from the fifth on, so a login
		cannot be kept open.
	*/
	virtual bool ReturnLoginResult(const QByteArray& loginId, const LoginResult& result) const = 0;

	/**
		Remember the session opened with the result of a sign-in, for the sign-out at the provider.
	*/
	virtual bool RegisterSession(const QByteArray& sessionId, const LoginResult& result, const QDateTime& expiresAt) const = 0;

	/**
		Forget the session and return the URL that signs the user out at the provider (OpenID Connect RP-Initiated
		Logout 1.0); empty if the session was not opened by an external account or the provider has no such endpoint.
	*/
	virtual QString EndSession(const QByteArray& sessionId) const = 0;

	/**
		Verify a logout token the provider sent (OpenID Connect Back-Channel Logout 1.0) and forget the sessions it ends.
		\param sessionIds	[out] the sessions to close.
		\return false if the token is invalid or the sessions cannot be read.
	*/
	virtual bool HandleBackchannelLogout(const QByteArray& logoutToken, QByteArrayList& sessionIds, QString& errorMessage) const = 0;

	/**
		Forget the sessions a front-channel sign-out at the provider ends (the provider loads the logout page of the
		server in the browser; OpenID Connect Front-Channel Logout 1.0, as Microsoft Entra ID does it).
		\param browserKey			browser key from the cookie set at the sign-in, empty if the browser sent none.
		\param issuer				'iss' parameter of the request, with providerSessionId; empty if not sent.
		\param providerSessionId	'sid' parameter of the request: the session at the provider.
		\param sessionIds			[out] the sessions to close.
		\return false if the sessions cannot be read.
	*/
	virtual bool HandleFrontchannelLogout(
				const QByteArray& browserKey,
				const QString& issuer,
				const QString& providerSessionId,
				QByteArrayList& sessionIds,
				QString& errorMessage) const = 0;

	/**
		Compare the linked accounts with the directories of their providers (e.g. Microsoft Graph). A user whose account
		was disabled or deleted there is disabled and signed out; once the account is enabled again, the user is enabled,
		if this comparison had disabled it. Only explicit answers of a directory change a user; the superuser is never
		disabled. A provider for which the directory reports most accounts as gone is skipped as misconfigured.
	*/
	virtual AccountSyncResult SynchronizeAccounts() const = 0;
};


} // namespace imtauth


