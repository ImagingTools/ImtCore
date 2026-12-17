#pragma once


// Qt includes
#include <QtCore/QJsonObject>
#include <QtCore/QMap>
#include <QtCore/QObject>
#include <QtCore/QUrlQuery>
#include <QtNetwork/QTcpServer>
#include <QtTest/QtTest>

// ACF includes
#include <ipackage/CComponentAccessor.h>
#include <istd/TDelPtr.h>

// ImtCore includes
#include <imtbase/IObjectCollection.h>
#include <imtauth/IExternalLoginController.h>
#include <imtauth/IExternalIdentityManager.h>
#include <imtauth/IExternalOidcProvider.h>


/**
	Identity provider answering the token and user info requests of the external login controller.
	It checks the client credentials, the redirect URI and the PKCE verifier of every code exchange.
	Under /{tenant}/oauth2/v2.0/ it plays Microsoft Entra ID, which takes only certificate client assertions, and under
	/graph/ Microsoft Graph with the accounts and groups of the directory.
*/
class CMockIdentityProvider
{
public:
	struct Grant
	{
		QByteArray codeChallenge;
		QJsonObject idTokenClaims;
		QJsonObject userInfo;
	};

	enum DirectoryState
	{
		DS_ENABLED,
		DS_DISABLED,
		/**
			Microsoft Graph fails for the account.
		*/
		DS_FAILING,
		/**
			Microsoft Graph answers 404 without saying that the account does not exist (another endpoint, a proxy).
		*/
		DS_NOT_FOUND
	};

	enum SigningMode
	{
		/**
			Signed with the published key.
		*/
		SM_VALID,

		/**
			Signed with a key that is not published, under the key ID of the published one.
		*/
		SM_FOREIGN_KEY,

		/**
			Algorithm "none", no signature.
		*/
		SM_UNSIGNED
	};

	bool Start(quint16 port);
	void AddGrant(const QByteArray& code, const Grant& grant);
	int GetRejectedTokenRequestCount() const;
	int GetKeySetRequestCount() const;
	int GetFailedDiscoveryRequestCount() const;
	void SetSigningMode(SigningMode mode);

	/**
		Replace the published key by a new one with another key ID (key rotation).
	*/
	void RotateKey();

	/**
		A token signed with the published key.
	*/
	QByteArray Sign(const QJsonObject& claims, const QByteArray& type = QByteArrayLiteral("JWT")) const;

	/**
		Public key (JWK) and SHA-256 thumbprint of the certificate the Entra client authenticates with.
	*/
	void SetClientCertificate(const QJsonObject& publicKey, const QByteArray& thumbprint);
	int GetClientAssertionCount() const;
	int GetGraphTokenRequestCount() const;

	/**
		State of the account with the object ID in the directory; an account without state does not exist.
	*/
	void SetDirectoryAccount(const QString& objectId, DirectoryState state);
	void RemoveDirectoryAccount(const QString& objectId);
	void SetDirectoryGroups(const QString& objectId, const QStringList& groups);

private:
	void OnNewConnection();
	void OnReadyRead(QTcpSocket* socketPtr);
	QByteArray CreateTokenResponse(const QByteArray& body, int& statusCode);
	QByteArray CreateUserInfoResponse(const QByteArray& authorization, int& statusCode) const;
	QByteArray CreateDiscoveryResponse() const;
	QByteArray CreateKeySetResponse();
	QByteArray CreateEntraTokenResponse(const QByteArray& path, const QByteArray& body, int& statusCode);
	QByteArray CreateGraphResponse(const QByteArray& method, const QByteArray& path, const QByteArray& authorization, const QByteArray& body, int& statusCode) const;
	bool IsClientAssertionValid(const QUrlQuery& form, const QString& audience);
	QByteArray CreateIdToken(const QJsonObject& claims) const;

	QTcpServer m_server;
	QMap<QTcpSocket*, QByteArray> m_buffers;
	QMap<QByteArray, Grant> m_grants;
	QMap<QByteArray, QJsonObject> m_userInfos;
	int m_rejectedTokenRequestCount = 0;
	int m_keySetRequestCount = 0;
	int m_failedDiscoveryRequestCount = 0;
	SigningMode m_signingMode = SM_VALID;
	QByteArray m_signingKey;
	QByteArray m_keyId;
	QByteArray m_foreignKey;
	int m_keyGeneration = 0;
	QJsonObject m_clientPublicKey;
	QByteArray m_clientThumbprint;
	int m_clientAssertionCount = 0;
	int m_graphTokenRequestCount = 0;
	QMap<QString, DirectoryState> m_directoryAccounts;
	QMap<QString, QStringList> m_directoryGroups;
};


class CExternalLoginTest: public QObject
{
	Q_OBJECT

private slots:
	void initTestCase();
	void cleanupTestCase();

	void testOnlyConfiguredProvidersAreOffered();
	void testAuthorizationRequest();
	void testUnknownProviderIsRejected();
	void testResultIsPendingUntilCallback();
	void testFirstSignInLinksUserWithVerifiedEmail();
	void testSignInWithLinkedAccount();
	void testStateIsSingleUse();
	void testNonceMismatchIsRejected();
	void testForeignAudienceIsRejected();
	void testForeignIssuerIsRejected();
	void testExpiredIdTokenIsRejected();
	void testUserInfoOfOtherAccountIsRejected();
	void testUnverifiedEmailIsNotLinked();
	void testUnknownAccountWithoutRegistration();
	void testProviderErrorFailsLogin();
	void testDisabledUserCannotSignIn();
	void testLinkAccountToSignedInUser();
	void testAccountLinkedToOtherUserCannotBeLinked();
	void testSecondAccountOfSameProviderCannotBeLinked();
	void testLastSignInMethodCannotBeUnlinked();
	void testUnlinkAccount();
	void testDeletedUserReleasesAccount();
	void testRegistrationCreatesUserWithoutPassword();
	void testRegistrationNeedsVerifiedEmail();
	void testRegistrationDoesNotTakeUsedLogin();
	void testSettingsOverrideProviderAttributes();
	void testIdTokenOfForeignKeyIsRejected();
	void testUnsignedIdTokenIsRejected();
	void testKeyRotationIsFollowed();
	void testDiscoveryProvidesEndpoints();
	void testProviderWithoutIssuerIsNotOffered();
	void testMultiFactorSignInIsReported();
	void testProviderForEmailDomain();
	void testGroupsFollowProvider();
	void testSecondFactorRetryIsLimited();
	void testEndSessionAtProvider();
	void testBackchannelLogout();
	void testLoginContinuesOnAnotherInstance();
	void testAppleClientSecret();
	void testClientAssertion();
	void testConfiguredMicrosoftProvider();
	void testMicrosoftProviderIsOffered();
	void testMicrosoftSignInWithCertificate();
	void testMicrosoftTenantIsChecked();
	void testMicrosoftGroupsOverage();
	void testFrontchannelLogout();
	void testAccountSyncDisablesAndEnables();
	void testAccountSyncSparesSuperuser();
	void testAccountSyncGuard();
	void testGraphDirectory();
	void testSuperuserIsNotLinkedByEmail();
	void testOrganizationProviderVouchesForItsDomains();
	void testRequiredProviderIsEnforced();
	void testLogoutOfProvidersSharingAnIssuer();
	void testFailedDiscoveryIsRemembered();

private:
	struct StartedLogin
	{
		QByteArray loginId;
		QString authorizationUrl;
		QUrlQuery query;
	};

	StartedLogin StartLogin(const QByteArray& linkUserId = QByteArray(), imtauth::IExternalLoginController* controllerPtr = nullptr, const QByteArray& providerId = QByteArray());
	QJsonObject CreateClaims(const StartedLogin& login, const QString& subject, const QString& email, bool isEmailVerified) const;
	QByteArray GrantCode(const StartedLogin& login, const QJsonObject& claims, const QJsonObject& userInfo = QJsonObject());
	imtauth::IExternalLoginController::LoginResult FinishLogin(const StartedLogin& login, const QJsonObject& claims, const QJsonObject& userInfo = QJsonObject(), imtauth::IExternalLoginController* controllerPtr = nullptr);
	void AddUser(const QByteArray& userId, const QString& email, bool hasPassword, bool isEnabled);
	bool IsLinked(const QByteArray& userId, const QString& subject, const QByteArray& providerId = QByteArray()) const;
	QByteArrayList GetUserGroups(const QByteArray& userId) const;
	void SetUserGroups(const QByteArray& userId, const QByteArrayList& groupIds);
	QJsonObject CreateLogoutClaims(const QString& subject, const QString& providerSessionId) const;
	QJsonObject CreateEntraClaims(const StartedLogin& login, const QString& tenantId, const QString& objectId) const;
	imtauth::IExternalLoginController::LoginResult SignInWithEntra(const QString& objectId, const QString& email, bool isEmailDomainVerified);
	bool IsUserEnabled(const QByteArray& userId) const;
	void SetUserEnabled(const QByteArray& userId, bool isEnabled);

	QString m_registryFile;
	QString m_configFile;
	istd::TDelPtr<ipackage::CComponentAccessor> m_compositePtr;
	imtauth::IExternalLoginController* m_controllerPtr = nullptr;
	imtauth::IExternalLoginController* m_registeringControllerPtr = nullptr;
	imtauth::IExternalLoginController* m_firstInstancePtr = nullptr;
	imtauth::IExternalLoginController* m_secondInstancePtr = nullptr;
	imtauth::IExternalIdentityManager* m_identityManagerPtr = nullptr;
	imtbase::IObjectCollection* m_userCollectionPtr = nullptr;
	imtbase::IObjectCollection* m_groupCollectionPtr = nullptr;
	imtauth::IExternalLoginController* m_entraControllerPtr = nullptr;
	CMockIdentityProvider m_identityProvider;

	/**
		Browser key of the last callback.
	*/
	QByteArray m_browserKey;
	int m_codeCounter = 0;
};


