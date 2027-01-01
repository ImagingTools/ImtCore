// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QDateTime>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonObject>
#include <QtCore/QMap>
#include <QtCore/QMutex>

// ACF includes
#include <ilog/TLoggerCompWrap.h>
#include <iprm/ITextParam.h>

// ImtCore includes
#include <imtbase/IObjectCollection.h>
#include <imtauth/IUserInfo.h>
#include <imtauth/IExternalOidcProvider.h>
#include <imtauth/IExternalOidcProviderList.h>
#include <imtauth/IExternalDirectory.h>
#include <imtauth/IExternalIdentityManager.h>
#include <imtauth/IExternalLoginController.h>
#include <imtauth/CExternalLoginRecordStore.h>


namespace imtauth
{


/**
	Settings of the external sign-in: addresses, linking and registration rules, timeouts. A class of its own: one
	component function can hold only a limited number of static objects (MSVC C2603), and the controller reached it.
*/
class CExternalLoginSettingsCompBase: public ilog::CLoggerComponentBase
{
public:
	typedef ilog::CLoggerComponentBase BaseClass;

	I_BEGIN_BASE_COMPONENT(CExternalLoginSettingsCompBase);
		I_ASSIGN(m_callbackUrlAttrPtr, "CallbackUrl", "Public URL of the callback servlet, registered at the providers as redirect URI", true, "");
		I_ASSIGN(m_callbackUrlParamCompPtr, "CallbackUrlParam", "Callback URL from the settings, used instead of CallbackUrl if not empty", false, "CallbackUrlParam");
		I_ASSIGN(m_postLogoutRedirectUrlAttrPtr, "PostLogoutRedirectUrl", "URL the provider returns to after the sign-out, registered at the providers", false, "");
		I_ASSIGN(m_postLogoutRedirectUrlParamCompPtr, "PostLogoutRedirectUrlParam", "Post-logout URL from the settings, used instead of PostLogoutRedirectUrl if not empty", false, "PostLogoutRedirectUrlParam");
		I_ASSIGN(m_linkByVerifiedEmailAttrPtr, "LinkByVerifiedEmail", "Link an external account at its first sign-in to the user with the same verified e-mail", true, true);
		I_ASSIGN(m_allowRegistrationAttrPtr, "AllowRegistration", "Create a user for an external account with a verified e-mail that matches no user", true, false);
		I_ASSIGN(m_verifyIdTokenSignatureAttrPtr, "VerifyIdTokenSignature", "Verify the signature of the ID tokens with the keys of the provider", true, true);
		I_ASSIGN(m_loginTimeoutAttrPtr, "LoginTimeout", "Seconds a started login waits for the provider", true, 600);
		I_ASSIGN(m_requestTimeoutAttrPtr, "RequestTimeout", "Timeout of the requests to the provider in milliseconds", true, 15000);
		I_ASSIGN(m_metadataCacheTimeAttrPtr, "MetadataCacheTime", "Seconds the discovery documents and keys of the providers are kept", true, 3600);
		I_ASSIGN(m_superuserIdAttrPtr, "SuperuserId", "Login of the superuser, never disabled by the comparison with the directories", true, "su");
	I_END_COMPONENT;

protected:
	I_ATTR(QString, m_callbackUrlAttrPtr);
	I_REF(iprm::ITextParam, m_callbackUrlParamCompPtr);
	I_ATTR(QString, m_postLogoutRedirectUrlAttrPtr);
	I_REF(iprm::ITextParam, m_postLogoutRedirectUrlParamCompPtr);
	I_ATTR(bool, m_linkByVerifiedEmailAttrPtr);
	I_ATTR(bool, m_allowRegistrationAttrPtr);
	I_ATTR(bool, m_verifyIdTokenSignatureAttrPtr);
	I_ATTR(int, m_loginTimeoutAttrPtr);
	I_ATTR(int, m_requestTimeoutAttrPtr);
	I_ATTR(int, m_metadataCacheTimeAttrPtr);
	I_ATTR(QByteArray, m_superuserIdAttrPtr);
};


/**
	Sign-in with external identity providers as a confidential OAuth 2.0 / OpenID Connect client.

	The pending logins are kept for LoginTimeout seconds, in memory or, with RecordCollection, in a collection
	shared by the instances of a server. The provider redirects to CallbackUrl, the callback servlet passes the
	code to HandleCallback, which exchanges it with the provider, verifies the ID token (signature with the keys
	of the provider, issuer, audience, expiration, nonce) and resolves the local user:
	- the user the external account is linked to;
	- otherwise, if LinkByVerifiedEmail is set, the only user with the verified e-mail of the account;
	- otherwise, if AllowRegistration is set, a new user without password.

	Providers come from the Providers components and from ProviderList (configured at run time). Endpoints and
	keys an OpenID Connect provider does not name are read from the discovery document of its issuer; an OpenID
	Connect provider without issuer is not offered.
*/
class CExternalLoginControllerComp:
			public CExternalLoginSettingsCompBase,
			virtual public IExternalLoginController
{
public:
	typedef CExternalLoginSettingsCompBase BaseClass;

	I_BEGIN_COMPONENT(CExternalLoginControllerComp);
		I_REGISTER_INTERFACE(IExternalLoginController);
		I_REGISTER_INTERFACE(IExternalLoginCallbackHandler);
		I_ASSIGN_MULTI_0(m_providersCompPtr, "Providers", "External identity providers, the ones without client ID are not offered", false);
		I_ASSIGN(m_providerListCompPtr, "ProviderList", "Providers configured at run time, e.g. one per customer organization", false, "ProviderList");
		I_ASSIGN(m_identityManagerCompPtr, "IdentityManager", "Links between external accounts and users", true, "ExternalIdentityManager");
		I_ASSIGN(m_userCollectionCompPtr, "UserCollection", "User collection", true, "UserCollection");
		I_ASSIGN(m_userFactoryCompPtr, "UserFactory", "Factory of the users created with AllowRegistration", false, "UserFactory");
		I_ASSIGN(m_roleCollectionCompPtr, "RoleCollection", "Role collection, the default role of the product is given to registered users", false, "RoleCollection");
		I_ASSIGN(m_groupCollectionCompPtr, "GroupCollection", "User groups; a group given by the groups claim must exist in it", false, "GroupCollection");
		I_ASSIGN(m_recordCollectionCompPtr, "RecordCollection", "Pending logins and external sessions shared by the instances of the server, kept in memory if not set", false, "RecordCollection");
		I_ASSIGN_MULTI_0(m_directoriesCompPtr, "Directories", "Directories of the providers: groups a token cannot carry, accounts disabled or deleted there", false);
		I_ASSIGN(m_sessionCollectionCompPtr, "SessionCollection", "Sessions of the users, closed when the directory disabled an account", false, "SessionCollection");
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

protected:
	// reimplemented (icomp::CComponentBase)
	virtual void OnComponentCreated() override;

private:
	struct PendingLogin
	{
		QByteArray providerId;
		QString callbackUrl;
		QByteArray state;
		QByteArray nonce;
		QByteArray codeVerifier;
		QByteArray productId;
		QByteArray linkUserId;
		QDateTime expiresAt;
		LoginResult result;
	};

	struct ExternalAccount
	{
		QString subject;
		QString email;
		bool isEmailVerified = false;
		QString name;
		bool isMultiFactorAuthenticated = false;
		QString providerSessionId;
		QString idToken;

		/**
			Groups of the groups claim; isGroupsClaimPresent is false if the token did not carry the claim.
		*/
		QStringList groups;
		bool isGroupsClaimPresent = false;

		/**
			The account has more groups than the token holds (Entra ID: '_claim_names' or 'hasgroups' instead of the claim).
		*/
		bool isGroupsOverage = false;
	};

	struct Endpoints
	{
		QString authorization;
		QString token;
		QString userInfo;
		QString jwks;
		QString endSession;
	};

	struct ProviderEntry
	{
		const IExternalOidcProvider* providerPtr = nullptr;

		/**
			Keeps a provider of the run-time list alive while it is used.
		*/
		IExternalOidcProviderSharedPtr ownerPtr;
	};

	typedef QList<ProviderEntry> ProviderEntries;

	struct CachedDocument
	{
		QJsonObject document;
		QDateTime fetchedAt;

		/// Last failed read and its error, while no document was read
		QDateTime failedAt;
		QString failure;
	};

	ProviderEntries CollectProviders() const;
	bool FindProvider(const QByteArray& providerId, ProviderEntry& entry) const;
	bool IsProviderUsable(const IExternalOidcProvider& provider, QString* reasonPtr = nullptr) const;
	static ProviderInfo CreateProviderInfo(const IExternalOidcProvider& provider);
	QString GetCallbackUrl() const;
	QString GetPostLogoutRedirectUrl() const;

	bool ResolveEndpoints(const IExternalOidcProvider& provider, Endpoints& endpoints, QString& errorMessage) const;
	bool ReadDiscoveryDocument(const QString& issuer, QJsonObject& document, QString& errorMessage) const;
	bool ReadKeys(const QString& jwksUri, bool isRefreshForced, QJsonArray& keys, QString& errorMessage) const;
	bool VerifyTokenSignature(const IExternalOidcProvider& provider, const Endpoints& endpoints, const QByteArray& token, QJsonObject& claims, QJsonObject& header, QString& errorMessage) const;

	bool RequestAccount(const IExternalOidcProvider& provider, const PendingLogin& login, const QByteArray& code, ExternalAccount& account, QString& errorMessage) const;
	bool ReadIdTokenClaims(const IExternalOidcProvider& provider, const Endpoints& endpoints, const PendingLogin& login, const QString& idToken, QJsonObject& claims, QString& errorMessage) const;
	bool SendRequest(const QString& url, const QByteArray& postData, const QByteArray& bearerToken, QJsonObject& response, QString& errorMessage) const;
	const IExternalDirectory* FindDirectory(const IExternalOidcProvider& provider) const;
	ProviderEntries FindProvidersByIssuer(const QString& issuer, const QString& tenantId) const;
	void ForgetSession(const QByteArray& sessionId) const;
	bool SynchronizeProviderAccounts(const IExternalOidcProvider& provider, const IExternalDirectory& directory, AccountSyncResult& result) const;
	bool SetUserEnabled(const QByteArray& userId, bool isEnabled) const;
	LoginResult ResolveUser(const ProviderEntry& entry, const PendingLogin& login, const ExternalAccount& account) const;

	/**
		Check whether the provider may vouch for the domain of an e-mail: one of its e-mail domains, or any domain for a
		provider of the configuration without domains; a provider of the run-time list without domains for none.
	*/
	bool IsEmailDomainOfProvider(const ProviderEntry& entry, const QString& email) const;

	/**
		Message refusing the sign-in if the organization of the e-mail signs in with another provider; empty otherwise.
	*/
	QString GetRequiredProviderRefusal(const IExternalOidcProvider& provider, const QString& email) const;

	/**
		Check whether a user is the superuser (SuperuserId) or an administrator.
	*/
	bool IsSuperuser(const QByteArray& userId, const IUserInfo& user) const;
	LoginResult LinkAccount(const IExternalOidcProvider& provider, const QByteArray& userId, const ExternalAccount& account) const;
	LoginResult RegisterUser(const IExternalOidcProvider& provider, const PendingLogin& login, const ExternalAccount& account) const;
	bool SynchronizeGroups(const IExternalOidcProvider& provider, const QByteArray& userId, const ExternalAccount& account, QString& errorMessage) const;
	IUserInfoSharedPtr GetUser(const QByteArray& userId) const;
	bool IsLoginUsed(const QByteArray& login) const;
	void RemoveExpiredRecords() const;

	bool StoreLogin(const QByteArray& loginId, const PendingLogin& login, bool isNew) const;
	bool ReadLogin(const QByteArray& loginId, PendingLogin& login) const;
	static QByteArray GetLoginRecordId(const QByteArray& loginId);
	static QByteArray GetStateLookupKey(const QByteArray& state);
	static QByteArray SerializeLogin(const PendingLogin& login);
	static bool DeserializeLogin(const QByteArray& data, PendingLogin& login);
	static QByteArray GetSessionLookupKey(const QByteArray& providerId, const QString& subject);
	static QByteArray GetProviderSessionLookupKey(const QByteArray& providerId, const QString& providerSessionId);
	static QByteArray GetBrowserLookupKey(const QByteArray& browserKeyHash);

	/**
		Account identifier of the claims: the value of the subject claim, or the values of several claims joined by '/'.
		Empty if a claim is missing.
	*/
	static QString ReadSubject(const IExternalOidcProvider& provider, const QJsonObject& claims);

	/**
		True if the issuer is one of the provider, an issuer with "{tenantid}" completed with the tenant of the token.
	*/
	static bool IsIssuerAccepted(const IExternalOidcProvider& provider, const QString& issuer, const QString& tenantId);

	/**
		True if the tenant of the token ('tid') is one of the provider, or the provider names none.
	*/
	static bool IsTenantAccepted(const IExternalOidcProvider& provider, const QString& tenantId);
	static bool IsClaimTrue(const QJsonValue& value);
	static bool IsMultiFactorAuthenticated(const IExternalOidcProvider& provider, const QJsonObject& claims);
	static QStringList ReadGroups(const QJsonValue& value);
	static QString GetEmailDomain(const QString& email);
	static bool IsAllowedEndpoint(const QString& url);
	static QByteArray CreateRandomString();
	static LoginResult CreateFailedResult(const QString& message);

private:
	I_MULTIREF(IExternalOidcProvider, m_providersCompPtr);
	I_REF(IExternalOidcProviderList, m_providerListCompPtr);
	I_REF(IExternalIdentityManager, m_identityManagerCompPtr);
	I_REF(imtbase::IObjectCollection, m_userCollectionCompPtr);
	I_FACT(IUserInfo, m_userFactoryCompPtr);
	I_REF(imtbase::IObjectCollection, m_roleCollectionCompPtr);
	I_REF(imtbase::IObjectCollection, m_groupCollectionCompPtr);
	I_REF(imtbase::IObjectCollection, m_recordCollectionCompPtr);
	I_MULTIREF(IExternalDirectory, m_directoriesCompPtr);
	I_REF(imtbase::IObjectCollection, m_sessionCollectionCompPtr);

	mutable CExternalLoginRecordStore m_recordStore;

	mutable QMutex m_cacheMutex;
	mutable QMap<QString, CachedDocument> m_discoveryDocuments;
	mutable QMap<QString, CachedDocument> m_keySets;
	mutable QMap<QString, QDateTime> m_forcedKeyRefreshes;
	mutable QMap<QByteArray, QString> m_reportedProviderProblems;
	mutable QDateTime m_lastCleanup;
};


} // namespace imtauth


