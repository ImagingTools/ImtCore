#include "CExternalLoginTest.h"


// STL includes
#include <memory>

// Qt includes
#include <QtCore/QCryptographicHash>
#include <QtCore/QDateTime>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QUuid>
#include <QtNetwork/QTcpSocket>

// OpenSSL includes
#include <openssl/evp.h>
#include <openssl/pem.h>

// ACF includes
#include <itest/CStandardTestExecutor.h>

// ImtCore includes
#include <imtauth/CAppleOidcProviderComp.h>
#include <imtauth/CUserGroupInfo.h>
#include <imtauth/CUserInfo.h>
#include <imtcrypt/CJsonWebSignature.h>


constexpr quint16 s_providerPort = 18931;
static const QByteArray s_providerId = QByteArrayLiteral("testidp");
static const QByteArray s_organizationProviderId = QByteArrayLiteral("corp");
static const QString s_backchannelLogoutEvent = QStringLiteral("http://schemas.openid.net/event/backchannel-logout");
static const QString s_issuer = QStringLiteral("http://127.0.0.1:18931");
static const QString s_clientId = QStringLiteral("test-client");
static const QString s_clientSecret = QStringLiteral("test-secret");
static const QString s_callbackUrl = QStringLiteral("https://app.example.com/ExternalLogin/Callback");


static QByteArray CreateEcPrivateKey()
{
	std::unique_ptr<EVP_PKEY, decltype(&EVP_PKEY_free)> key(EVP_EC_gen("P-256"), &EVP_PKEY_free);
	std::unique_ptr<BIO, decltype(&BIO_free)> bio(BIO_new(BIO_s_mem()), &BIO_free);
	if (!key || !bio || PEM_write_bio_PrivateKey(bio.get(), key.get(), nullptr, nullptr, 0, nullptr, nullptr) <= 0){
		return QByteArray();
	}

	char* dataPtr = nullptr;
	const long length = BIO_get_mem_data(bio.get(), &dataPtr);

	return QByteArray(dataPtr, int(length));
}


static QByteArray ToBase64Url(const QByteArray& data)
{
	return data.toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals);
}


// CMockIdentityProvider

bool CMockIdentityProvider::Start(quint16 port)
{
	m_signingKey = imtcrypt::CJsonWebSignature::GenerateRsaPrivateKey();
	m_foreignKey = imtcrypt::CJsonWebSignature::GenerateRsaPrivateKey();
	m_keyGeneration = 1;
	m_keyId = QByteArrayLiteral("key-1");
	if (m_signingKey.isEmpty() || m_foreignKey.isEmpty()){
		return false;
	}

	QObject::connect(&m_server, &QTcpServer::newConnection, [this](){ OnNewConnection(); });

	return m_server.listen(QHostAddress::LocalHost, port);
}


void CMockIdentityProvider::AddGrant(const QByteArray& code, const Grant& grant)
{
	m_grants.insert(code, grant);
}


int CMockIdentityProvider::GetRejectedTokenRequestCount() const
{
	return m_rejectedTokenRequestCount;
}


int CMockIdentityProvider::GetKeySetRequestCount() const
{
	return m_keySetRequestCount;
}


void CMockIdentityProvider::SetSigningMode(SigningMode mode)
{
	m_signingMode = mode;
}


void CMockIdentityProvider::RotateKey()
{
	m_signingKey = imtcrypt::CJsonWebSignature::GenerateRsaPrivateKey();
	m_keyId = QByteArrayLiteral("key-") + QByteArray::number(++m_keyGeneration);
}


QByteArray CMockIdentityProvider::Sign(const QJsonObject& claims, const QByteArray& type) const
{
	QJsonObject header;
	header.insert(QStringLiteral("alg"), QStringLiteral("RS256"));
	header.insert(QStringLiteral("kid"), QString::fromLatin1(m_keyId));
	header.insert(QStringLiteral("typ"), QString::fromLatin1(type));

	return imtcrypt::CJsonWebSignature::Sign(header, claims, m_signingKey);
}


void CMockIdentityProvider::OnNewConnection()
{
	while (m_server.hasPendingConnections()){
		QTcpSocket* socketPtr = m_server.nextPendingConnection();
		QObject::connect(socketPtr, &QTcpSocket::readyRead, [this, socketPtr](){ OnReadyRead(socketPtr); });
		QObject::connect(socketPtr, &QTcpSocket::disconnected, socketPtr, &QObject::deleteLater);
		QObject::connect(socketPtr, &QObject::destroyed, [this, socketPtr](){ m_buffers.remove(socketPtr); });
	}
}


void CMockIdentityProvider::OnReadyRead(QTcpSocket* socketPtr)
{
	QByteArray& buffer = m_buffers[socketPtr];
	buffer.append(socketPtr->readAll());

	const int headerEnd = buffer.indexOf("\r\n\r\n");
	if (headerEnd < 0){
		return;
	}

	const QList<QByteArray> headerLines = buffer.left(headerEnd).split('\n');
	const QList<QByteArray> requestLine = headerLines.first().trimmed().split(' ');

	int contentLength = 0;
	QByteArray authorization;
	for (const QByteArray& line : headerLines){
		const int separator = line.indexOf(':');
		if (separator > 0){
			const QByteArray name = line.left(separator).trimmed().toLower();
			const QByteArray value = line.mid(separator + 1).trimmed();
			if (name == "content-length"){
				contentLength = value.toInt();
			}
			else if (name == "authorization"){
				authorization = value;
			}
		}
	}

	const QByteArray body = buffer.mid(headerEnd + 4);
	if (body.size() < contentLength){
		return;
	}

	const QByteArray path = requestLine.value(1);

	int statusCode = 404;
	QByteArray response = QByteArrayLiteral("{}");
	if (requestLine.value(0) == "POST" && (path == "/token" || path == "/oauth2/token")){
		response = CreateTokenResponse(body.left(contentLength), statusCode);
	}
	else if (requestLine.value(0) == "GET" && path == "/userinfo"){
		response = CreateUserInfoResponse(authorization, statusCode);
	}
	else if (requestLine.value(0) == "GET" && path == "/.well-known/openid-configuration"){
		response = CreateDiscoveryResponse();
		statusCode = 200;
	}
	else if (requestLine.value(0) == "GET" && path == "/jwks"){
		response = CreateKeySetResponse();
		statusCode = 200;
	}

	QByteArray reply = QByteArrayLiteral("HTTP/1.1 ") + QByteArray::number(statusCode) + (statusCode == 200 ? " OK" : " Error") + "\r\n";
	reply += "Content-Type: application/json\r\n";
	reply += "Content-Length: " + QByteArray::number(response.size()) + "\r\n";
	reply += "Connection: close\r\n\r\n";
	reply += response;

	socketPtr->write(reply);
	socketPtr->disconnectFromHost();
}


QByteArray CMockIdentityProvider::CreateTokenResponse(const QByteArray& body, int& statusCode)
{
	const QUrlQuery form(QString::fromUtf8(body));
	auto value = [&form](const QString& key){ return form.queryItemValue(key, QUrl::FullyDecoded); };

	const QByteArray code = value(QStringLiteral("code")).toUtf8();
	const QByteArray codeVerifier = value(QStringLiteral("code_verifier")).toUtf8();

	// A code is single-use, as at a real provider.
	const Grant grant = m_grants.take(code);

	const bool isValid =
				value(QStringLiteral("grant_type")) == QStringLiteral("authorization_code") &&
				value(QStringLiteral("client_id")) == s_clientId &&
				value(QStringLiteral("client_secret")) == s_clientSecret &&
				value(QStringLiteral("redirect_uri")) == s_callbackUrl &&
				!grant.codeChallenge.isEmpty() &&
				ToBase64Url(QCryptographicHash::hash(codeVerifier, QCryptographicHash::Sha256)) == grant.codeChallenge;
	if (!isValid){
		++m_rejectedTokenRequestCount;
		statusCode = 400;

		return QByteArrayLiteral(R"({"error":"invalid_grant","error_description":"The code, the client or the verifier is invalid"})");
	}

	QByteArray idToken;
	switch (m_signingMode){
	case SM_VALID:
		idToken = Sign(grant.idTokenClaims);
		break;

	case SM_FOREIGN_KEY:{
		QJsonObject header;
		header.insert(QStringLiteral("alg"), QStringLiteral("RS256"));
		header.insert(QStringLiteral("kid"), QString::fromLatin1(m_keyId));
		idToken = imtcrypt::CJsonWebSignature::Sign(header, grant.idTokenClaims, m_foreignKey);
		break;
	}

	case SM_UNSIGNED:
		idToken =
					ToBase64Url(QByteArrayLiteral(R"({"alg":"none","kid":")") + m_keyId + QByteArrayLiteral(R"("})")) + '.' +
					ToBase64Url(QJsonDocument(grant.idTokenClaims).toJson(QJsonDocument::Compact)) + '.';
		break;
	}

	const QByteArray accessToken = QUuid::createUuid().toByteArray(QUuid::WithoutBraces);

	m_userInfos.insert(accessToken, grant.userInfo);

	QJsonObject response;
	response.insert(QStringLiteral("access_token"), QString::fromLatin1(accessToken));
	response.insert(QStringLiteral("token_type"), QStringLiteral("Bearer"));
	response.insert(QStringLiteral("expires_in"), 3600);
	response.insert(QStringLiteral("id_token"), QString::fromLatin1(idToken));

	statusCode = 200;

	return QJsonDocument(response).toJson(QJsonDocument::Compact);
}


QByteArray CMockIdentityProvider::CreateUserInfoResponse(const QByteArray& authorization, int& statusCode) const
{
	const QByteArray accessToken = authorization.startsWith("Bearer ") ? authorization.mid(7) : QByteArray();
	if (!m_userInfos.contains(accessToken)){
		statusCode = 401;

		return QByteArrayLiteral(R"({"error":"invalid_token"})");
	}

	statusCode = 200;

	return QJsonDocument(m_userInfos.value(accessToken)).toJson(QJsonDocument::Compact);
}


QByteArray CMockIdentityProvider::CreateDiscoveryResponse() const
{
	// Other paths than the ones set at the test provider, so a test sees where an endpoint came from
	QJsonObject document;
	document.insert(QStringLiteral("issuer"), s_issuer);
	document.insert(QStringLiteral("authorization_endpoint"), s_issuer + QStringLiteral("/oauth2/authorize"));
	document.insert(QStringLiteral("token_endpoint"), s_issuer + QStringLiteral("/oauth2/token"));
	document.insert(QStringLiteral("userinfo_endpoint"), s_issuer + QStringLiteral("/userinfo"));
	document.insert(QStringLiteral("jwks_uri"), s_issuer + QStringLiteral("/jwks"));
	document.insert(QStringLiteral("end_session_endpoint"), s_issuer + QStringLiteral("/oauth2/logout"));

	return QJsonDocument(document).toJson(QJsonDocument::Compact);
}


QByteArray CMockIdentityProvider::CreateKeySetResponse()
{
	++m_keySetRequestCount;

	QJsonObject key = imtcrypt::CJsonWebSignature::GetPublicKey(m_signingKey, m_keyId, QByteArrayLiteral("RS256"));
	key.insert(QStringLiteral("use"), QStringLiteral("sig"));

	QJsonObject keySet;
	keySet.insert(QStringLiteral("keys"), QJsonArray() << key);

	return QJsonDocument(keySet).toJson(QJsonDocument::Compact);
}


// CExternalLoginTest

void CExternalLoginTest::initTestCase()
{
	const QString imtCorePath = qEnvironmentVariable("IMTCOREDIR");
	m_registryFile = imtCorePath + QStringLiteral("/Tests/ExternalLoginTest/Partitura/ExternalLoginTest.acc");
	m_configFile = imtCorePath + QStringLiteral("/Config/ImtCoreTest.awc");

	m_compositePtr.SetPtr(new ipackage::CComponentAccessor(m_registryFile, m_configFile));
	QVERIFY2(m_compositePtr.IsValid(), "Failed to create component accessor");

	m_controllerPtr = m_compositePtr->GetComponentInterface<imtauth::IExternalLoginController>();
	QVERIFY2(m_controllerPtr != nullptr, "ExternalLoginController is not available");

	m_registeringControllerPtr = m_compositePtr->GetComponentInterface<imtauth::IExternalLoginController>("RegisteringLoginController");
	QVERIFY2(m_registeringControllerPtr != nullptr, "RegisteringLoginController is not available");

	m_identityManagerPtr = m_compositePtr->GetComponentInterface<imtauth::IExternalIdentityManager>("ExternalIdentityManager");
	QVERIFY2(m_identityManagerPtr != nullptr, "ExternalIdentityManager is not available");

	m_userCollectionPtr = m_compositePtr->GetComponentInterface<imtbase::IObjectCollection>("UserCollection");
	QVERIFY2(m_userCollectionPtr != nullptr, "UserCollection is not available");

	m_groupCollectionPtr = m_compositePtr->GetComponentInterface<imtbase::IObjectCollection>("GroupCollection");
	QVERIFY2(m_groupCollectionPtr != nullptr, "GroupCollection is not available");

	// Two instances of a server sharing the pending logins and sessions in one collection
	m_firstInstancePtr = m_compositePtr->GetComponentInterface<imtauth::IExternalLoginController>("DirectoryLoginController");
	QVERIFY2(m_firstInstancePtr != nullptr, "DirectoryLoginController is not available");

	m_secondInstancePtr = m_compositePtr->GetComponentInterface<imtauth::IExternalLoginController>("SecondInstanceLoginController");
	QVERIFY2(m_secondInstancePtr != nullptr, "SecondInstanceLoginController is not available");

	QVERIFY2(m_identityProvider.Start(s_providerPort), "The mock identity provider cannot listen on its port");

	AddUser("alice", QStringLiteral("Alice@Example.com"), true, true);
	AddUser("bob", QStringLiteral("bob@example.com"), false, true);
	AddUser("carol", QStringLiteral("carol@example.com"), true, false);
	AddUser("erin", QStringLiteral("erin@corp.example"), false, true);

	imtauth::CIdentifiableUserGroupInfo group;
	group.SetObjectUuid("admins");
	group.SetName(QStringLiteral("Administrators"));
	QCOMPARE(m_groupCollectionPtr->InsertNewObject("Group", QStringLiteral("Administrators"), QString(), &group, "admins"), QByteArrayLiteral("admins"));
}


void CExternalLoginTest::cleanupTestCase()
{
	// Every code exchange of the tests must carry valid client credentials, redirect URI and PKCE verifier.
	QCOMPARE(m_identityProvider.GetRejectedTokenRequestCount(), 0);

	m_registeringControllerPtr = nullptr;
	m_firstInstancePtr = nullptr;
	m_secondInstancePtr = nullptr;
	m_groupCollectionPtr = nullptr;
	m_controllerPtr = nullptr;
	m_identityManagerPtr = nullptr;
	m_userCollectionPtr = nullptr;
	m_compositePtr.SetPtr(nullptr);
}


void CExternalLoginTest::testOnlyConfiguredProvidersAreOffered()
{
	const imtauth::IExternalLoginController::Providers providers = m_controllerPtr->GetProviders();

	QCOMPARE(providers.count(), 1);
	QCOMPARE(providers.first().id, s_providerId);
	QCOMPARE(providers.first().name, QStringLiteral("Test IdP"));
	QCOMPARE(providers.first().type, QByteArrayLiteral("Generic"));
}


void CExternalLoginTest::testAuthorizationRequest()
{
	QByteArray loginId;
	QString authorizationUrl;
	QString errorMessage;
	QVERIFY(m_controllerPtr->BeginLogin(s_providerId, "product", QByteArray(), loginId, authorizationUrl, errorMessage));

	const QUrl url(authorizationUrl);
	QCOMPARE(url.toString(QUrl::RemoveQuery), QStringLiteral("http://127.0.0.1:18931/authorize"));

	const QUrlQuery query(url);
	QCOMPARE(query.queryItemValue(QStringLiteral("response_type")), QStringLiteral("code"));
	QCOMPARE(query.queryItemValue(QStringLiteral("client_id")), s_clientId);
	QCOMPARE(query.queryItemValue(QStringLiteral("redirect_uri"), QUrl::FullyDecoded), s_callbackUrl);
	QCOMPARE(query.queryItemValue(QStringLiteral("scope"), QUrl::FullyDecoded), QStringLiteral("openid email profile"));
	QCOMPARE(query.queryItemValue(QStringLiteral("code_challenge_method")), QStringLiteral("S256"));
	QCOMPARE(query.queryItemValue(QStringLiteral("code_challenge")).size(), 43);
	QVERIFY(query.queryItemValue(QStringLiteral("state")).size() >= 43);
	QVERIFY(query.queryItemValue(QStringLiteral("nonce")).size() >= 43);

	// The login ID is the client's secret and never goes to the provider.
	QVERIFY(loginId.size() >= 43);
	QVERIFY(!authorizationUrl.contains(QString::fromLatin1(loginId)));
}


void CExternalLoginTest::testUnknownProviderIsRejected()
{
	QByteArray loginId;
	QString authorizationUrl;
	QString errorMessage;

	QVERIFY(!m_controllerPtr->BeginLogin("unknown", QByteArray(), QByteArray(), loginId, authorizationUrl, errorMessage));
	QVERIFY(!errorMessage.isEmpty());

	// A provider without client ID is not usable either.
	errorMessage.clear();
	QVERIFY(!m_controllerPtr->BeginLogin("google", QByteArray(), QByteArray(), loginId, authorizationUrl, errorMessage));
	QVERIFY(!errorMessage.isEmpty());
}


void CExternalLoginTest::testResultIsPendingUntilCallback()
{
	const StartedLogin login = StartLogin();

	QCOMPARE(m_controllerPtr->TakeLoginResult(login.loginId).status, imtauth::IExternalLoginController::LS_PENDING);
	QCOMPARE(m_controllerPtr->TakeLoginResult(login.loginId).status, imtauth::IExternalLoginController::LS_PENDING);
	QCOMPARE(m_controllerPtr->TakeLoginResult("unknown-login").status, imtauth::IExternalLoginController::LS_UNKNOWN);

	// The state is not a login ID.
	QCOMPARE(m_controllerPtr->TakeLoginResult(login.query.queryItemValue(QStringLiteral("state")).toLatin1()).status, imtauth::IExternalLoginController::LS_UNKNOWN);
}


void CExternalLoginTest::testFirstSignInLinksUserWithVerifiedEmail()
{
	const StartedLogin login = StartLogin();
	const imtauth::IExternalLoginController::LoginResult result = FinishLogin(login, CreateClaims(login, "alice-sub", QStringLiteral("alice@example.com"), true));

	QCOMPARE(result.status, imtauth::IExternalLoginController::LS_SIGNED_IN);
	QCOMPARE(result.userId, QByteArrayLiteral("alice"));
	QCOMPARE(result.productId, QByteArrayLiteral("product"));
	QVERIFY(IsLinked("alice", "alice-sub"));

	// A finished result is handed out once.
	QCOMPARE(m_controllerPtr->TakeLoginResult(login.loginId).status, imtauth::IExternalLoginController::LS_UNKNOWN);
}


void CExternalLoginTest::testSignInWithLinkedAccount()
{
	const StartedLogin login = StartLogin();
	const imtauth::IExternalLoginController::LoginResult result = FinishLogin(login, CreateClaims(login, "alice-sub", QStringLiteral("alice.new@example.org"), false));

	QCOMPARE(result.status, imtauth::IExternalLoginController::LS_SIGNED_IN);
	QCOMPARE(result.userId, QByteArrayLiteral("alice"));

	imtauth::IExternalIdentitySharedPtr identityPtr = m_identityManagerPtr->FindIdentity(s_providerId, "alice-sub");
	QVERIFY(identityPtr.IsValid());
	QCOMPARE(identityPtr->GetEmail(), QStringLiteral("alice.new@example.org"));
}


void CExternalLoginTest::testStateIsSingleUse()
{
	const StartedLogin login = StartLogin();
	const QJsonObject claims = CreateClaims(login, "alice-sub", QStringLiteral("alice@example.com"), true);
	QCOMPARE(FinishLogin(login, claims).status, imtauth::IExternalLoginController::LS_SIGNED_IN);

	QString message;
	const QByteArray replayedCode = GrantCode(login, claims);
	QVERIFY(!m_controllerPtr->HandleCallback(login.query.queryItemValue(QStringLiteral("state")).toLatin1(), replayedCode, QString(), message));
	QVERIFY(!message.isEmpty());
}


void CExternalLoginTest::testNonceMismatchIsRejected()
{
	const StartedLogin login = StartLogin();
	QJsonObject claims = CreateClaims(login, "alice-sub", QStringLiteral("alice@example.com"), true);
	claims.insert(QStringLiteral("nonce"), QStringLiteral("nonce-of-another-login"));

	QCOMPARE(FinishLogin(login, claims).status, imtauth::IExternalLoginController::LS_FAILED);
}


void CExternalLoginTest::testForeignAudienceIsRejected()
{
	const StartedLogin login = StartLogin();
	QJsonObject claims = CreateClaims(login, "alice-sub", QStringLiteral("alice@example.com"), true);
	claims.insert(QStringLiteral("aud"), QStringLiteral("another-client"));

	QCOMPARE(FinishLogin(login, claims).status, imtauth::IExternalLoginController::LS_FAILED);
}


void CExternalLoginTest::testForeignIssuerIsRejected()
{
	const StartedLogin login = StartLogin();
	QJsonObject claims = CreateClaims(login, "alice-sub", QStringLiteral("alice@example.com"), true);
	claims.insert(QStringLiteral("iss"), QStringLiteral("https://issuer.example.net"));

	QCOMPARE(FinishLogin(login, claims).status, imtauth::IExternalLoginController::LS_FAILED);
}


void CExternalLoginTest::testExpiredIdTokenIsRejected()
{
	const StartedLogin login = StartLogin();
	QJsonObject claims = CreateClaims(login, "alice-sub", QStringLiteral("alice@example.com"), true);
	claims.insert(QStringLiteral("exp"), QDateTime::currentSecsSinceEpoch() - 3600);

	QCOMPARE(FinishLogin(login, claims).status, imtauth::IExternalLoginController::LS_FAILED);
}


void CExternalLoginTest::testUserInfoOfOtherAccountIsRejected()
{
	const StartedLogin login = StartLogin();
	const QJsonObject claims = CreateClaims(login, "alice-sub", QStringLiteral("alice@example.com"), true);

	QJsonObject userInfo;
	userInfo.insert(QStringLiteral("sub"), QStringLiteral("someone-else"));

	QCOMPARE(FinishLogin(login, claims, userInfo).status, imtauth::IExternalLoginController::LS_FAILED);
}


void CExternalLoginTest::testUnverifiedEmailIsNotLinked()
{
	const StartedLogin login = StartLogin();
	const imtauth::IExternalLoginController::LoginResult result = FinishLogin(login, CreateClaims(login, "unverified-sub", QStringLiteral("bob@example.com"), false));

	QCOMPARE(result.status, imtauth::IExternalLoginController::LS_FAILED);
	QVERIFY(!m_identityManagerPtr->FindIdentity(s_providerId, "unverified-sub").IsValid());
}


void CExternalLoginTest::testUnknownAccountWithoutRegistration()
{
	const int userCount = m_userCollectionPtr->GetElementIds().count();

	const StartedLogin login = StartLogin();
	const imtauth::IExternalLoginController::LoginResult result = FinishLogin(login, CreateClaims(login, "stranger-sub", QStringLiteral("stranger@example.com"), true));

	QCOMPARE(result.status, imtauth::IExternalLoginController::LS_FAILED);
	QVERIFY(result.message.contains(QStringLiteral("No user is linked")));
	QCOMPARE(m_userCollectionPtr->GetElementIds().count(), userCount);
}


void CExternalLoginTest::testProviderErrorFailsLogin()
{
	const StartedLogin login = StartLogin();

	QString message;
	QVERIFY(!m_controllerPtr->HandleCallback(login.query.queryItemValue(QStringLiteral("state")).toLatin1(), QByteArray(), QStringLiteral("access_denied"), message));
	QVERIFY(message.contains(QStringLiteral("cancelled")));

	const imtauth::IExternalLoginController::LoginResult result = m_controllerPtr->TakeLoginResult(login.loginId);
	QCOMPARE(result.status, imtauth::IExternalLoginController::LS_FAILED);
	QCOMPARE(result.message, message);
}


void CExternalLoginTest::testDisabledUserCannotSignIn()
{
	const StartedLogin login = StartLogin();
	const imtauth::IExternalLoginController::LoginResult result = FinishLogin(login, CreateClaims(login, "carol-sub", QStringLiteral("carol@example.com"), true));

	QCOMPARE(result.status, imtauth::IExternalLoginController::LS_FAILED);
	QVERIFY(result.message.contains(QStringLiteral("deactivated")));
	QVERIFY(result.userId.isEmpty());
}


void CExternalLoginTest::testLinkAccountToSignedInUser()
{
	const StartedLogin login = StartLogin("bob");
	const imtauth::IExternalLoginController::LoginResult result = FinishLogin(login, CreateClaims(login, "bob-sub", QStringLiteral("bob.private@example.net"), false));

	QCOMPARE(result.status, imtauth::IExternalLoginController::LS_LINKED);
	QCOMPARE(result.userId, QByteArrayLiteral("bob"));
	QVERIFY(IsLinked("bob", "bob-sub"));

	const imtauth::IExternalLoginController::LinkedAccounts accounts = m_controllerPtr->GetLinkedAccounts("bob");
	QCOMPARE(accounts.count(), 1);
	QCOMPARE(accounts.first().providerId, s_providerId);
	QCOMPARE(accounts.first().email, QStringLiteral("bob.private@example.net"));
	QVERIFY(accounts.first().linkedAt.isValid());
}


void CExternalLoginTest::testAccountLinkedToOtherUserCannotBeLinked()
{
	const StartedLogin login = StartLogin("alice");
	const imtauth::IExternalLoginController::LoginResult result = FinishLogin(login, CreateClaims(login, "bob-sub", QStringLiteral("bob.private@example.net"), false));

	QCOMPARE(result.status, imtauth::IExternalLoginController::LS_FAILED);
	QVERIFY(IsLinked("bob", "bob-sub"));
}


void CExternalLoginTest::testSecondAccountOfSameProviderCannotBeLinked()
{
	const StartedLogin login = StartLogin("bob");
	const imtauth::IExternalLoginController::LoginResult result = FinishLogin(login, CreateClaims(login, "bob-second-sub", QStringLiteral("bob.second@example.net"), true));

	QCOMPARE(result.status, imtauth::IExternalLoginController::LS_FAILED);
	QVERIFY(!m_identityManagerPtr->FindIdentity(s_providerId, "bob-second-sub").IsValid());
	QCOMPARE(m_controllerPtr->GetLinkedAccounts("bob").count(), 1);
}


void CExternalLoginTest::testLastSignInMethodCannotBeUnlinked()
{
	// Bob has no password, the linked account is his only way to sign in.
	QString errorMessage;
	QVERIFY(!m_controllerPtr->UnlinkAccount("bob", s_providerId, errorMessage));
	QVERIFY(!errorMessage.isEmpty());
	QVERIFY(IsLinked("bob", "bob-sub"));
}


void CExternalLoginTest::testUnlinkAccount()
{
	QString errorMessage;
	QVERIFY(m_controllerPtr->UnlinkAccount("alice", s_providerId, errorMessage));
	QVERIFY(!m_identityManagerPtr->FindIdentity(s_providerId, "alice-sub").IsValid());
	QVERIFY(m_controllerPtr->GetLinkedAccounts("alice").isEmpty());

	QVERIFY(!m_controllerPtr->UnlinkAccount("alice", s_providerId, errorMessage));
}


void CExternalLoginTest::testDeletedUserReleasesAccount()
{
	AddUser("dave", QStringLiteral("dave@example.com"), true, true);

	StartedLogin login = StartLogin();
	QCOMPARE(FinishLogin(login, CreateClaims(login, "dave-sub", QStringLiteral("dave@example.com"), true)).userId, QByteArrayLiteral("dave"));
	QVERIFY(IsLinked("dave", "dave-sub"));

	QVERIFY(m_userCollectionPtr->RemoveElements(imtbase::ICollectionInfo::Ids() << QByteArrayLiteral("dave")));

	login = StartLogin("alice");
	const imtauth::IExternalLoginController::LoginResult result = FinishLogin(login, CreateClaims(login, "dave-sub", QStringLiteral("dave@example.com"), true));

	QCOMPARE(result.status, imtauth::IExternalLoginController::LS_LINKED);
	QVERIFY(IsLinked("alice", "dave-sub"));
}


void CExternalLoginTest::testRegistrationCreatesUserWithoutPassword()
{
	const StartedLogin login = StartLogin(QByteArray(), m_registeringControllerPtr);
	QJsonObject claims = CreateClaims(login, "newcomer-sub", QStringLiteral("newcomer@example.com"), true);
	claims.insert(QStringLiteral("name"), QStringLiteral("New Comer"));

	const imtauth::IExternalLoginController::LoginResult result = FinishLogin(login, claims, QJsonObject(), m_registeringControllerPtr);

	QCOMPARE(result.status, imtauth::IExternalLoginController::LS_SIGNED_IN);
	QVERIFY(!result.userId.isEmpty());
	QVERIFY(IsLinked(result.userId, "newcomer-sub"));

	imtbase::IObjectCollection::DataPtr dataPtr;
	QVERIFY(m_userCollectionPtr->GetObjectData(result.userId, dataPtr));
	const imtauth::IUserInfo* userPtr = dynamic_cast<const imtauth::IUserInfo*>(dataPtr.GetPtr());
	QVERIFY(userPtr != nullptr);
	QCOMPARE(userPtr->GetId(), QByteArrayLiteral("newcomer@example.com"));
	QCOMPARE(userPtr->GetName(), QStringLiteral("New Comer"));
	QCOMPARE(userPtr->GetMail(), QStringLiteral("newcomer@example.com"));
	QVERIFY(userPtr->IsEnabled());

	// No password: the user can sign in with the external account only.
	QVERIFY(userPtr->GetSystemInfos().isEmpty());
}


void CExternalLoginTest::testRegistrationNeedsVerifiedEmail()
{
	const int userCount = m_userCollectionPtr->GetElementIds().count();

	const StartedLogin login = StartLogin(QByteArray(), m_registeringControllerPtr);
	const QJsonObject claims = CreateClaims(login, "unverified-newcomer-sub", QStringLiteral("unverified.newcomer@example.com"), false);

	QCOMPARE(FinishLogin(login, claims, QJsonObject(), m_registeringControllerPtr).status, imtauth::IExternalLoginController::LS_FAILED);
	QCOMPARE(m_userCollectionPtr->GetElementIds().count(), userCount);
}


void CExternalLoginTest::testRegistrationDoesNotTakeUsedLogin()
{
	// The login equals the e-mail of the account, but the user has no e-mail to match.
	AddUser("taken@example.com", QString(), true, true);
	const int userCount = m_userCollectionPtr->GetElementIds().count();

	const StartedLogin login = StartLogin(QByteArray(), m_registeringControllerPtr);
	const QJsonObject claims = CreateClaims(login, "taken-sub", QStringLiteral("taken@example.com"), true);
	const imtauth::IExternalLoginController::LoginResult result = FinishLogin(login, claims, QJsonObject(), m_registeringControllerPtr);

	QCOMPARE(result.status, imtauth::IExternalLoginController::LS_FAILED);
	QVERIFY(result.message.contains(QStringLiteral("already exists")));
	QCOMPARE(m_userCollectionPtr->GetElementIds().count(), userCount);
	QVERIFY(!m_identityManagerPtr->FindIdentity(s_providerId, "taken-sub").IsValid());
}


void CExternalLoginTest::testSettingsOverrideProviderAttributes()
{
	imtauth::IExternalOidcProvider* providerPtr = m_compositePtr->GetComponentInterface<imtauth::IExternalOidcProvider>("SettingsProvider");
	QVERIFY2(providerPtr != nullptr, "SettingsProvider is not available");

	// A non-empty setting wins over the attribute, trimmed.
	QCOMPARE(providerPtr->GetProviderName(), QStringLiteral("Company Login"));
	QCOMPARE(providerPtr->GetAuthorizationEndpoint(), QStringLiteral("https://idp.example.org/authorize"));
	QCOMPARE(providerPtr->GetClientId(), QByteArrayLiteral("settings-client"));
	QCOMPARE(providerPtr->GetIssuers(), QStringList() << QStringLiteral("https://idp.example.org"));

	// An empty setting leaves the attribute in effect.
	QCOMPARE(providerPtr->GetTokenEndpoint(), QStringLiteral("https://attribute.example.org/token"));
	QCOMPARE(providerPtr->GetClientSecret(), QByteArrayLiteral("attribute-secret"));
	QCOMPARE(providerPtr->GetUserInfoEndpoint(), QString());
	QCOMPARE(providerPtr->GetProviderType(), QByteArrayLiteral("Generic"));
}


void CExternalLoginTest::testIdTokenOfForeignKeyIsRejected()
{
	// The key ID of the provider, but not its key
	m_identityProvider.SetSigningMode(CMockIdentityProvider::SM_FOREIGN_KEY);

	const StartedLogin login = StartLogin();
	const imtauth::IExternalLoginController::LoginResult result = FinishLogin(login, CreateClaims(login, "bob-sub", QStringLiteral("bob.private@example.net"), false));

	m_identityProvider.SetSigningMode(CMockIdentityProvider::SM_VALID);

	QCOMPARE(result.status, imtauth::IExternalLoginController::LS_FAILED);
	QVERIFY(result.userId.isEmpty());
}


void CExternalLoginTest::testUnsignedIdTokenIsRejected()
{
	m_identityProvider.SetSigningMode(CMockIdentityProvider::SM_UNSIGNED);

	const StartedLogin login = StartLogin();
	const imtauth::IExternalLoginController::LoginResult result = FinishLogin(login, CreateClaims(login, "bob-sub", QStringLiteral("bob.private@example.net"), false));

	m_identityProvider.SetSigningMode(CMockIdentityProvider::SM_VALID);

	QCOMPARE(result.status, imtauth::IExternalLoginController::LS_FAILED);
	QVERIFY(result.userId.isEmpty());
}


void CExternalLoginTest::testKeyRotationIsFollowed()
{
	StartedLogin login = StartLogin();
	QCOMPARE(FinishLogin(login, CreateClaims(login, "bob-sub", QStringLiteral("bob.private@example.net"), false)).status, imtauth::IExternalLoginController::LS_SIGNED_IN);

	// The keys are cached: a second sign-in does not read them again
	const int keySetRequestCount = m_identityProvider.GetKeySetRequestCount();
	login = StartLogin();
	QCOMPARE(FinishLogin(login, CreateClaims(login, "bob-sub", QStringLiteral("bob.private@example.net"), false)).status, imtauth::IExternalLoginController::LS_SIGNED_IN);
	QCOMPARE(m_identityProvider.GetKeySetRequestCount(), keySetRequestCount);

	// A token with an unknown key ID makes the controller read the keys once more
	m_identityProvider.RotateKey();
	login = StartLogin();
	QCOMPARE(FinishLogin(login, CreateClaims(login, "bob-sub", QStringLiteral("bob.private@example.net"), false)).status, imtauth::IExternalLoginController::LS_SIGNED_IN);
	QCOMPARE(m_identityProvider.GetKeySetRequestCount(), keySetRequestCount + 1);
}


void CExternalLoginTest::testDiscoveryProvidesEndpoints()
{
	// The organization's provider names only its issuer, the rest comes from the discovery document
	const StartedLogin login = StartLogin(QByteArray(), m_firstInstancePtr, s_organizationProviderId);
	QVERIFY(!login.loginId.isEmpty());
	QCOMPARE(QUrl(login.authorizationUrl).toString(QUrl::RemoveQuery), QStringLiteral("http://127.0.0.1:18931/oauth2/authorize"));

	const imtauth::IExternalLoginController::LoginResult result = FinishLogin(
				login, CreateClaims(login, "erin-sub", QStringLiteral("erin@corp.example"), true), QJsonObject(), m_firstInstancePtr);

	QCOMPARE(result.status, imtauth::IExternalLoginController::LS_SIGNED_IN);
	QCOMPARE(result.userId, QByteArrayLiteral("erin"));
	QCOMPARE(result.providerId, s_organizationProviderId);
	QVERIFY(IsLinked("erin", "erin-sub", s_organizationProviderId));
}


void CExternalLoginTest::testProviderWithoutIssuerIsNotOffered()
{
	// Without issuer neither the 'iss' claim nor the keys can be checked
	for (const imtauth::IExternalLoginController::ProviderInfo& provider : m_controllerPtr->GetProviders()){
		QVERIFY(provider.id != QByteArrayLiteral("noissuer"));
	}

	QByteArray loginId;
	QString authorizationUrl;
	QString errorMessage;
	QVERIFY(!m_controllerPtr->BeginLogin("noissuer", "product", QByteArray(), loginId, authorizationUrl, errorMessage));
	QVERIFY(authorizationUrl.isEmpty());

	// The broken entry of the run-time list is left out, the valid one is offered
	const imtauth::IExternalLoginController::Providers providers = m_firstInstancePtr->GetProviders();
	QCOMPARE(providers.count(), 1);
	QCOMPARE(providers.first().id, s_organizationProviderId);
	QCOMPARE(providers.first().name, QStringLiteral("Corp SSO"));
}


void CExternalLoginTest::testMultiFactorSignInIsReported()
{
	StartedLogin login = StartLogin();
	QJsonObject claims = CreateClaims(login, "bob-sub", QStringLiteral("bob.private@example.net"), false);
	claims.insert(QStringLiteral("amr"), QJsonArray() << QStringLiteral("pwd"));
	imtauth::IExternalLoginController::LoginResult result = FinishLogin(login, claims);
	QCOMPARE(result.status, imtauth::IExternalLoginController::LS_SIGNED_IN);
	QVERIFY(!result.isMultiFactorAuthenticated);

	// Two kinds of factors (RFC 8176)
	login = StartLogin();
	claims = CreateClaims(login, "bob-sub", QStringLiteral("bob.private@example.net"), false);
	claims.insert(QStringLiteral("amr"), QJsonArray() << QStringLiteral("pwd") << QStringLiteral("otp"));
	result = FinishLogin(login, claims);
	QCOMPARE(result.status, imtauth::IExternalLoginController::LS_SIGNED_IN);
	QVERIFY(result.isMultiFactorAuthenticated);

	// Two methods of one kind are one factor
	login = StartLogin();
	claims = CreateClaims(login, "bob-sub", QStringLiteral("bob.private@example.net"), false);
	claims.insert(QStringLiteral("amr"), QJsonArray() << QStringLiteral("pwd") << QStringLiteral("pin"));
	result = FinishLogin(login, claims);
	QVERIFY(!result.isMultiFactorAuthenticated);

	// The provider's own value for a sign-in with several factors
	login = StartLogin();
	claims = CreateClaims(login, "bob-sub", QStringLiteral("bob.private@example.net"), false);
	claims.insert(QStringLiteral("amr"), QJsonArray() << QStringLiteral("mfa"));
	result = FinishLogin(login, claims);
	QVERIFY(result.isMultiFactorAuthenticated);

	// The account and the token stay on the server for the sign-out
	QCOMPARE(result.providerId, s_providerId);
	QCOMPARE(result.subject, QStringLiteral("bob-sub"));
	QVERIFY(!result.idToken.isEmpty());
}


void CExternalLoginTest::testProviderForEmailDomain()
{
	QCOMPARE(m_firstInstancePtr->FindProviderForEmail(QStringLiteral(" Erin@CORP.example ")).id, s_organizationProviderId);
	QCOMPARE(m_firstInstancePtr->GetRequiredProviderForEmail(QStringLiteral("someone@corp.example")).id, s_organizationProviderId);

	// Another domain, a subdomain or no e-mail is not the organization's
	QVERIFY(m_firstInstancePtr->FindProviderForEmail(QStringLiteral("bob@example.com")).id.isEmpty());
	QVERIFY(m_firstInstancePtr->FindProviderForEmail(QStringLiteral("someone@sub.corp.example")).id.isEmpty());
	QVERIFY(m_firstInstancePtr->FindProviderForEmail(QStringLiteral("corp.example")).id.isEmpty());
	QVERIFY(m_firstInstancePtr->GetRequiredProviderForEmail(QString()).id.isEmpty());

	// A provider without e-mail domains is never required
	QVERIFY(m_controllerPtr->GetRequiredProviderForEmail(QStringLiteral("bob@example.com")).id.isEmpty());

	// The provider required for the user's e-mail cannot be unlinked, even though the user has a password
	AddUser("gina", QStringLiteral("gina@corp.example"), true, true);
	const StartedLogin login = StartLogin(QByteArray(), m_firstInstancePtr, s_organizationProviderId);
	QCOMPARE(FinishLogin(login, CreateClaims(login, "gina-sub", QStringLiteral("gina@corp.example"), true), QJsonObject(), m_firstInstancePtr).userId, QByteArrayLiteral("gina"));

	QString errorMessage;
	QVERIFY(!m_firstInstancePtr->UnlinkAccount("gina", s_organizationProviderId, errorMessage));
	QVERIFY2(errorMessage.contains(QStringLiteral("Corp SSO")), qPrintable(errorMessage));
	QVERIFY(IsLinked("gina", "gina-sub", s_organizationProviderId));
}


void CExternalLoginTest::testGroupsFollowProvider()
{
	AddUser("frank", QStringLiteral("frank@example.com"), true, true);
	SetUserGroups("frank", QByteArrayList() << "local" << "staff");

	// Mapped groups follow the claim, other groups of the user stay
	StartedLogin login = StartLogin();
	QJsonObject claims = CreateClaims(login, "frank-sub", QStringLiteral("frank@example.com"), true);
	claims.insert(QStringLiteral("groups"), QJsonArray() << QStringLiteral("idp-admins") << QStringLiteral("unmapped"));
	QCOMPARE(FinishLogin(login, claims).status, imtauth::IExternalLoginController::LS_SIGNED_IN);

	QByteArrayList groups = GetUserGroups("frank");
	std::sort(groups.begin(), groups.end());
	QCOMPARE(groups, QByteArrayList() << "admins" << "local");

	// Some providers send the groups as one text
	login = StartLogin();
	claims = CreateClaims(login, "frank-sub", QStringLiteral("frank@example.com"), true);
	claims.insert(QStringLiteral("groups"), QStringLiteral("idp-staff"));
	QCOMPARE(FinishLogin(login, claims).status, imtauth::IExternalLoginController::LS_SIGNED_IN);

	groups = GetUserGroups("frank");
	std::sort(groups.begin(), groups.end());
	QCOMPARE(groups, QByteArrayList() << "local" << "staff");

	// No claim is not "no groups"
	login = StartLogin();
	QCOMPARE(FinishLogin(login, CreateClaims(login, "frank-sub", QStringLiteral("frank@example.com"), true)).status, imtauth::IExternalLoginController::LS_SIGNED_IN);

	groups = GetUserGroups("frank");
	std::sort(groups.begin(), groups.end());
	QCOMPARE(groups, QByteArrayList() << "local" << "staff");

	// With a group collection, a mapped group that does not exist is not given
	login = StartLogin(QByteArray(), m_firstInstancePtr, s_organizationProviderId);
	claims = CreateClaims(login, "erin-sub", QStringLiteral("erin@corp.example"), true);
	claims.insert(QStringLiteral("groups"), QJsonArray() << QStringLiteral("corp-admins") << QStringLiteral("corp-ghost"));
	QCOMPARE(FinishLogin(login, claims, QJsonObject(), m_firstInstancePtr).status, imtauth::IExternalLoginController::LS_SIGNED_IN);
	QCOMPARE(GetUserGroups("erin"), QByteArrayList() << "admins");
}


void CExternalLoginTest::testSecondFactorRetryIsLimited()
{
	const StartedLogin login = StartLogin();
	imtauth::IExternalLoginController::LoginResult result = FinishLogin(login, CreateClaims(login, "bob-sub", QStringLiteral("bob.private@example.net"), false));
	QCOMPARE(result.status, imtauth::IExternalLoginController::LS_SIGNED_IN);

	// After a wrong code the client may try again with the same login
	result.secondFactorAttempts = 1;
	QVERIFY(m_controllerPtr->ReturnLoginResult(login.loginId, result));

	imtauth::IExternalLoginController::LoginResult returnedResult = m_controllerPtr->TakeLoginResult(login.loginId);
	QCOMPARE(returnedResult.status, imtauth::IExternalLoginController::LS_SIGNED_IN);
	QCOMPARE(returnedResult.userId, QByteArrayLiteral("bob"));
	QCOMPARE(returnedResult.secondFactorAttempts, 1);
	QCOMPARE(m_controllerPtr->TakeLoginResult(login.loginId).status, imtauth::IExternalLoginController::LS_UNKNOWN);

	// The number of tries is limited
	result.secondFactorAttempts = 5;
	QVERIFY(!m_controllerPtr->ReturnLoginResult(login.loginId, result));
	QCOMPARE(m_controllerPtr->TakeLoginResult(login.loginId).status, imtauth::IExternalLoginController::LS_UNKNOWN);

	// Only a sign-in can be given back
	imtauth::IExternalLoginController::LoginResult failedResult;
	failedResult.status = imtauth::IExternalLoginController::LS_FAILED;
	QVERIFY(!m_controllerPtr->ReturnLoginResult(login.loginId, failedResult));
}


void CExternalLoginTest::testEndSessionAtProvider()
{
	const StartedLogin login = StartLogin();
	QJsonObject claims = CreateClaims(login, "bob-sub", QStringLiteral("bob.private@example.net"), false);
	claims.insert(QStringLiteral("sid"), QStringLiteral("bob-session"));
	const imtauth::IExternalLoginController::LoginResult result = FinishLogin(login, claims);
	QCOMPARE(result.status, imtauth::IExternalLoginController::LS_SIGNED_IN);
	QCOMPARE(result.providerSessionId, QStringLiteral("bob-session"));

	QVERIFY(m_controllerPtr->RegisterSession("session-1", result, QDateTime::currentDateTimeUtc().addSecs(3600)));

	const QUrl url(m_controllerPtr->EndSession("session-1"));
	QCOMPARE(url.toString(QUrl::RemoveQuery), QStringLiteral("http://127.0.0.1:18931/logout"));

	const QUrlQuery query(url);
	QCOMPARE(query.queryItemValue(QStringLiteral("id_token_hint"), QUrl::FullyDecoded), result.idToken);
	QCOMPARE(query.queryItemValue(QStringLiteral("client_id"), QUrl::FullyDecoded), s_clientId);
	QCOMPARE(query.queryItemValue(QStringLiteral("post_logout_redirect_uri"), QUrl::FullyDecoded), QStringLiteral("https://app.example.com/signed-out"));

	// The session is forgotten
	QVERIFY(m_controllerPtr->EndSession("session-1").isEmpty());
	QVERIFY(m_controllerPtr->EndSession("unknown-session").isEmpty());

	// A session without external account is not registered
	imtauth::IExternalLoginController::LoginResult passwordResult;
	passwordResult.status = imtauth::IExternalLoginController::LS_SIGNED_IN;
	passwordResult.userId = "bob";
	QVERIFY(!m_controllerPtr->RegisterSession("session-2", passwordResult, QDateTime()));
	QVERIFY(m_controllerPtr->EndSession("session-2").isEmpty());
}


void CExternalLoginTest::testBackchannelLogout()
{
	auto signIn = [this](const QString& providerSessionId){
		const StartedLogin login = StartLogin();
		QJsonObject claims = CreateClaims(login, "bob-sub", QStringLiteral("bob.private@example.net"), false);
		claims.insert(QStringLiteral("sid"), providerSessionId);

		return FinishLogin(login, claims);
	};

	QVERIFY(m_controllerPtr->RegisterSession("bc-1", signIn(QStringLiteral("sid-1")), QDateTime()));
	QVERIFY(m_controllerPtr->RegisterSession("bc-2", signIn(QStringLiteral("sid-2")), QDateTime()));
	QVERIFY(m_controllerPtr->RegisterSession("bc-3", signIn(QStringLiteral("sid-3")), QDateTime()));

	QByteArrayList sessionIds;
	QString errorMessage;

	auto isRejected = [this, &sessionIds, &errorMessage](const QByteArray& token){
		errorMessage.clear();
		const bool isAccepted = m_controllerPtr->HandleBackchannelLogout(token, sessionIds, errorMessage);

		return !isAccepted && sessionIds.isEmpty() && !errorMessage.isEmpty();
	};

	// Invalid tokens end nothing
	QJsonObject claims = CreateLogoutClaims(QStringLiteral("bob-sub"), QStringLiteral("sid-1"));
	claims.insert(QStringLiteral("nonce"), QStringLiteral("nonce"));
	QVERIFY(isRejected(m_identityProvider.Sign(claims, "logout+jwt")));

	claims = CreateLogoutClaims(QStringLiteral("bob-sub"), QStringLiteral("sid-1"));
	claims.remove(QStringLiteral("events"));
	QVERIFY(isRejected(m_identityProvider.Sign(claims, "logout+jwt")));

	claims = CreateLogoutClaims(QStringLiteral("bob-sub"), QStringLiteral("sid-1"));
	claims.insert(QStringLiteral("aud"), QStringLiteral("another-client"));
	QVERIFY(isRejected(m_identityProvider.Sign(claims, "logout+jwt")));

	claims = CreateLogoutClaims(QStringLiteral("bob-sub"), QStringLiteral("sid-1"));
	claims.insert(QStringLiteral("iat"), QDateTime::currentSecsSinceEpoch() - 3600);
	QVERIFY(isRejected(m_identityProvider.Sign(claims, "logout+jwt")));

	claims = CreateLogoutClaims(QStringLiteral("bob-sub"), QStringLiteral("sid-1"));
	claims.remove(QStringLiteral("jti"));
	QVERIFY(isRejected(m_identityProvider.Sign(claims, "logout+jwt")));

	claims = CreateLogoutClaims(QString(), QString());
	QVERIFY(isRejected(m_identityProvider.Sign(claims, "logout+jwt")));

	claims = CreateLogoutClaims(QStringLiteral("bob-sub"), QStringLiteral("sid-1"));
	claims.insert(QStringLiteral("iss"), QStringLiteral("https://issuer.example.net"));
	QVERIFY(isRejected(m_identityProvider.Sign(claims, "logout+jwt")));

	QVERIFY(isRejected(m_identityProvider.Sign(CreateLogoutClaims(QStringLiteral("bob-sub"), QStringLiteral("sid-1")), "at+jwt")));

	// A changed payload breaks the signature
	const QList<QByteArray> parts = m_identityProvider.Sign(CreateLogoutClaims(QStringLiteral("bob-sub"), QStringLiteral("sid-1")), "logout+jwt").split('.');
	claims = CreateLogoutClaims(QString(), QStringLiteral("sid-2"));
	const QByteArray forgedToken = parts[0] + '.' + ToBase64Url(QJsonDocument(claims).toJson(QJsonDocument::Compact)) + '.' + parts[2];
	QVERIFY(isRejected(forgedToken));

	// The session at the provider ends the one session opened with it
	const QByteArray token = m_identityProvider.Sign(CreateLogoutClaims(QStringLiteral("bob-sub"), QStringLiteral("sid-1")), "logout+jwt");
	QVERIFY2(m_controllerPtr->HandleBackchannelLogout(token, sessionIds, errorMessage), qPrintable(errorMessage));
	QCOMPARE(sessionIds, QByteArrayList() << "bc-1");

	// A token is used once
	QVERIFY(isRejected(token));

	// The session of another account is not ended
	QVERIFY(m_controllerPtr->HandleBackchannelLogout(
				m_identityProvider.Sign(CreateLogoutClaims(QStringLiteral("mallory-sub"), QStringLiteral("sid-2")), "logout+jwt"), sessionIds, errorMessage));
	QVERIFY(sessionIds.isEmpty());

	// The account ends all its sessions
	QVERIFY(m_controllerPtr->HandleBackchannelLogout(
				m_identityProvider.Sign(CreateLogoutClaims(QStringLiteral("bob-sub"), QString()), "JWT"), sessionIds, errorMessage));
	std::sort(sessionIds.begin(), sessionIds.end());
	QCOMPARE(sessionIds, QByteArrayList() << "bc-2" << "bc-3");

	QVERIFY(m_controllerPtr->EndSession("bc-2").isEmpty());
}


void CExternalLoginTest::testLoginContinuesOnAnotherInstance()
{
	const StartedLogin login = StartLogin(QByteArray(), m_firstInstancePtr, s_organizationProviderId);
	QVERIFY(!login.loginId.isEmpty());

	// Every instance sees the pending login
	QCOMPARE(m_secondInstancePtr->TakeLoginResult(login.loginId).status, imtauth::IExternalLoginController::LS_PENDING);

	// The provider returns to the other instance
	const QByteArray state = login.query.queryItemValue(QStringLiteral("state")).toLatin1();
	const QByteArray code = GrantCode(login, CreateClaims(login, "erin-sub", QStringLiteral("erin@corp.example"), true));
	QString message;
	QVERIFY2(m_secondInstancePtr->HandleCallback(state, code, QString(), message), qPrintable(message));

	// The state is used up on every instance
	QVERIFY(!m_firstInstancePtr->HandleCallback(state, GrantCode(login, CreateClaims(login, "erin-sub", QStringLiteral("erin@corp.example"), true)), QString(), message));

	// The client asks the first instance, the result is handed out once
	const imtauth::IExternalLoginController::LoginResult result = m_firstInstancePtr->TakeLoginResult(login.loginId);
	QCOMPARE(result.status, imtauth::IExternalLoginController::LS_SIGNED_IN);
	QCOMPARE(result.userId, QByteArrayLiteral("erin"));
	QCOMPARE(m_secondInstancePtr->TakeLoginResult(login.loginId).status, imtauth::IExternalLoginController::LS_UNKNOWN);

	// A session opened on one instance is ended on the other
	QVERIFY(m_firstInstancePtr->RegisterSession("cluster-session", result, QDateTime()));
	QVERIFY(m_secondInstancePtr->EndSession("cluster-session").startsWith(QStringLiteral("http://127.0.0.1:18931/oauth2/logout?")));
	QVERIFY(m_firstInstancePtr->EndSession("cluster-session").isEmpty());
}


// private methods

CExternalLoginTest::StartedLogin CExternalLoginTest::StartLogin(const QByteArray& linkUserId, imtauth::IExternalLoginController* controllerPtr, const QByteArray& providerId)
{
	if (controllerPtr == nullptr){
		controllerPtr = m_controllerPtr;
	}

	StartedLogin retVal;

	QString errorMessage;
	if (!controllerPtr->BeginLogin(providerId.isEmpty() ? s_providerId : providerId, "product", linkUserId, retVal.loginId, retVal.authorizationUrl, errorMessage)){
		qWarning() << "BeginLogin failed:" << errorMessage;
	}

	retVal.query = QUrlQuery(QUrl(retVal.authorizationUrl));

	return retVal;
}


QJsonObject CExternalLoginTest::CreateClaims(const StartedLogin& login, const QString& subject, const QString& email, bool isEmailVerified) const
{
	QJsonObject claims;
	claims.insert(QStringLiteral("iss"), s_issuer);
	claims.insert(QStringLiteral("aud"), s_clientId);
	claims.insert(QStringLiteral("sub"), subject);
	claims.insert(QStringLiteral("email"), email);
	claims.insert(QStringLiteral("email_verified"), isEmailVerified);
	claims.insert(QStringLiteral("iat"), QDateTime::currentSecsSinceEpoch());
	claims.insert(QStringLiteral("exp"), QDateTime::currentSecsSinceEpoch() + 600);
	claims.insert(QStringLiteral("nonce"), login.query.queryItemValue(QStringLiteral("nonce")));

	return claims;
}


QByteArray CExternalLoginTest::GrantCode(const StartedLogin& login, const QJsonObject& claims, const QJsonObject& userInfo)
{
	CMockIdentityProvider::Grant grant;
	grant.codeChallenge = login.query.queryItemValue(QStringLiteral("code_challenge")).toLatin1();
	grant.idTokenClaims = claims;
	grant.userInfo = userInfo;
	if (grant.userInfo.isEmpty()){
		grant.userInfo.insert(QStringLiteral("sub"), claims.value(QStringLiteral("sub")));
	}

	// '/' and '+' are in real codes and must survive the form encoding.
	const QByteArray code = QByteArrayLiteral("4/code+") + QByteArray::number(++m_codeCounter);
	m_identityProvider.AddGrant(code, grant);

	return code;
}


imtauth::IExternalLoginController::LoginResult CExternalLoginTest::FinishLogin(const StartedLogin& login, const QJsonObject& claims, const QJsonObject& userInfo, imtauth::IExternalLoginController* controllerPtr)
{
	if (controllerPtr == nullptr){
		controllerPtr = m_controllerPtr;
	}

	const QByteArray code = GrantCode(login, claims, userInfo);

	QString message;
	controllerPtr->HandleCallback(login.query.queryItemValue(QStringLiteral("state")).toLatin1(), code, QString(), message);

	return controllerPtr->TakeLoginResult(login.loginId);
}


void CExternalLoginTest::AddUser(const QByteArray& userId, const QString& email, bool hasPassword, bool isEnabled)
{
	imtauth::CIdentifiableUserInfo user;
	user.SetObjectUuid(userId);
	user.SetId(userId);
	user.SetName(QString::fromUtf8(userId));
	user.SetMail(email);
	user.SetEnabled(isEnabled);
	if (hasPassword){
		user.AddToSystem(imtauth::IUserInfo::SystemInfo());
	}

	QCOMPARE(m_userCollectionPtr->InsertNewObject("User", QString::fromUtf8(userId), QString(), &user, userId), userId);
}


bool CExternalLoginTest::IsLinked(const QByteArray& userId, const QString& subject, const QByteArray& providerId) const
{
	imtauth::IExternalIdentitySharedPtr identityPtr = m_identityManagerPtr->FindIdentity(providerId.isEmpty() ? s_providerId : providerId, subject);

	return identityPtr.IsValid() && identityPtr->GetUserId() == userId;
}


QByteArrayList CExternalLoginTest::GetUserGroups(const QByteArray& userId) const
{
	imtbase::IObjectCollection::DataPtr dataPtr;
	if (!m_userCollectionPtr->GetObjectData(userId, dataPtr)){
		return QByteArrayList();
	}

	const imtauth::IUserInfo* userPtr = dynamic_cast<const imtauth::IUserInfo*>(dataPtr.GetPtr());

	return userPtr != nullptr ? userPtr->GetGroups() : QByteArrayList();
}


void CExternalLoginTest::SetUserGroups(const QByteArray& userId, const QByteArrayList& groupIds)
{
	imtbase::IObjectCollection::DataPtr dataPtr;
	QVERIFY(m_userCollectionPtr->GetObjectData(userId, dataPtr));

	istd::IChangeableUniquePtr userCopyPtr = dataPtr->CloneMe();
	imtauth::IUserInfo* userPtr = dynamic_cast<imtauth::IUserInfo*>(userCopyPtr.GetPtr());
	QVERIFY(userPtr != nullptr);

	for (const QByteArray& groupId : userPtr->GetGroups()){
		userPtr->RemoveFromGroup(groupId);
	}

	for (const QByteArray& groupId : groupIds){
		userPtr->AddToGroup(groupId);
	}

	QVERIFY(m_userCollectionPtr->SetObjectData(userId, *userPtr));
}


QJsonObject CExternalLoginTest::CreateLogoutClaims(const QString& subject, const QString& providerSessionId) const
{
	QJsonObject events;
	events.insert(s_backchannelLogoutEvent, QJsonObject());

	QJsonObject claims;
	claims.insert(QStringLiteral("iss"), s_issuer);
	claims.insert(QStringLiteral("aud"), s_clientId);
	claims.insert(QStringLiteral("iat"), QDateTime::currentSecsSinceEpoch());
	claims.insert(QStringLiteral("exp"), QDateTime::currentSecsSinceEpoch() + 120);
	claims.insert(QStringLiteral("jti"), QUuid::createUuid().toString(QUuid::WithoutBraces));
	claims.insert(QStringLiteral("events"), events);
	if (!subject.isEmpty()){
		claims.insert(QStringLiteral("sub"), subject);
	}

	if (!providerSessionId.isEmpty()){
		claims.insert(QStringLiteral("sid"), providerSessionId);
	}

	return claims;
}


void CExternalLoginTest::testAppleClientSecret()
{
	using imtauth::CAppleOidcProviderComp;
	using imtcrypt::CJsonWebSignature;

	const QByteArray privateKey = CreateEcPrivateKey();
	QVERIFY(!privateKey.isEmpty());

	constexpr qint64 issuedAt	= 1700000000;
	constexpr qint64 lifetime	= 150 * 86400;

	QString errorMessage;
	const QByteArray secret = CAppleOidcProviderComp::CreateClientSecret("TEAM000001", "KEY0000001", "com.example.web", privateKey, issuedAt, lifetime, &errorMessage);
	QVERIFY2(!secret.isEmpty(), qPrintable(errorMessage));

	CJsonWebSignature::Token token;
	QVERIFY(CJsonWebSignature::Parse(secret, token));
	QCOMPARE(token.header.value("alg").toString(), QStringLiteral("ES256"));
	QCOMPARE(token.header.value("kid").toString(), QStringLiteral("KEY0000001"));
	QCOMPARE(token.payload.value("iss").toString(), QStringLiteral("TEAM000001"));
	QCOMPARE(token.payload.value("sub").toString(), QStringLiteral("com.example.web"));
	QCOMPARE(token.payload.value("aud").toString(), QStringLiteral("https://appleid.apple.com"));
	QCOMPARE(qint64(token.payload.value("iat").toDouble()), issuedAt);
	QCOMPARE(qint64(token.payload.value("exp").toDouble()), issuedAt + lifetime);

	// Apple checks the secret with the public part of the key.
	const QJsonObject publicKey = CJsonWebSignature::GetPublicKey(privateKey, "KEY0000001", "ES256");
	QVERIFY2(CJsonWebSignature::VerifyWithKey(token, publicKey, &errorMessage), qPrintable(errorMessage));

	// Apple refuses secrets valid for more than 6 months.
	const QByteArray longSecret = CAppleOidcProviderComp::CreateClientSecret("TEAM000001", "KEY0000001", "com.example.web", privateKey, issuedAt, 400 * 86400);
	QVERIFY(CJsonWebSignature::Parse(longSecret, token));
	QCOMPARE(qint64(token.payload.value("exp").toDouble()), issuedAt + 15777000);

	QVERIFY(CAppleOidcProviderComp::CreateClientSecret(QByteArray(), "KEY0000001", "com.example.web", privateKey, issuedAt, lifetime).isEmpty());
	QVERIFY(CAppleOidcProviderComp::CreateClientSecret("TEAM000001", "KEY0000001", "com.example.web", "no key", issuedAt, lifetime).isEmpty());
	QVERIFY(CAppleOidcProviderComp::CreateClientSecret("TEAM000001", "KEY0000001", "com.example.web", CJsonWebSignature::GenerateRsaPrivateKey(2048), issuedAt, lifetime).isEmpty());
}


I_ADD_TEST(CExternalLoginTest);
