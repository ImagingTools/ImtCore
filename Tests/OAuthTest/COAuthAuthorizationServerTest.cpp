// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "COAuthAuthorizationServerTest.h"


// Qt includes
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QUrl>
#include <QtCore/QUrlQuery>
#include <QtCore/QUuid>

// STL includes
#include <functional>
#include <thread>

// ACF includes
#include <istd/TSingleFactory.h>
#include <itest/CStandardTestExecutor.h>

// ImtCore includes
#include <imtauth/COAuthAuthorizationServer.h>
#include <imtauth/COAuthRecord.h>
#include <imtauth/CPersonalAccessToken.h>
#include <imtbase/CObjectCollection.h>
#include <imtcrypt/CJsonWebSignature.h>

// OpenSSL includes
#include <openssl/evp.h>
#include <openssl/pem.h>
#include <openssl/rsa.h>


using namespace imtauth;


namespace
{


typedef COAuthAuthorizationServer Server;

const QString s_claudeRedirect = QStringLiteral("https://claude.ai/api/mcp/auth_callback");
const QByteArray s_verifier = QByteArrayLiteral("verifier-0123456789-0123456789-0123456789-abc");
const QByteArray s_adminToken = QByteArrayLiteral("admin-token");


/**
	Personal access tokens in memory, with the checks of the real manager that the server relies on.
*/
class CFakeTokenManager: virtual public IPersonalAccessTokenManager
{
public:
	virtual TokenCreationResult CreateToken(
				const QByteArray& userId,
				const QByteArray& productId,
				const QString& name,
				const QString& description,
				const QByteArrayList& scopes,
				const QDateTime& expiresAt,
				const QByteArray& clientProductId = QByteArray(),
				const QByteArray& tenantId = QByteArray()) override
	{
		TokenCreationResult result;
		result.success = !failCreate;
		if (failCreate){
			return result;
		}

		result.tokenId = QUuid::createUuid().toByteArray(QUuid::WithoutBraces);
		result.rawToken = "imt_pat_" + QUuid::createUuid().toByteArray(QUuid::Id128);

		std::shared_ptr<CPersonalAccessToken> tokenPtr = std::make_shared<CPersonalAccessToken>();
		tokenPtr->SetId(result.tokenId);
		tokenPtr->SetUserId(userId);
		tokenPtr->SetProductId(productId);
		tokenPtr->SetClientProductId(clientProductId);
		tokenPtr->SetTenantId(tenantId);
		tokenPtr->SetName(name);
		tokenPtr->SetDescription(description);
		tokenPtr->SetScopes(scopes);
		tokenPtr->SetExpiresAt(expiresAt);
		tokenPtr->SetRevoked(false);
		tokens.insert(result.tokenId, tokenPtr);
		rawTokens.insert(result.rawToken, result.tokenId);

		if (onCreate){
			const std::function<void()> handler = onCreate;
			onCreate = nullptr;
			handler();
		}

		return result;
	}

	virtual bool ValidateToken(
				const QByteArray& rawToken,
				QByteArray& userId,
				QByteArray& tokenId,
				QByteArrayList& scopes,
				QByteArray* productIdPtr = nullptr,
				QByteArray* /*clientProductIdPtr*/ = nullptr,
				bool* isCheckFailedPtr = nullptr,
				QByteArray* tenantIdPtr = nullptr) const override
	{
		if (isCheckFailedPtr != nullptr){
			*isCheckFailedPtr = false;
		}

		const QByteArray id = rawTokens.value(rawToken);
		const std::shared_ptr<CPersonalAccessToken> tokenPtr = tokens.value(id);
		if (!tokenPtr || tokenPtr->IsRevoked()){
			return false;
		}

		userId = tokenPtr->GetUserId();
		tokenId = id;
		scopes = tokenPtr->GetScopes();
		if (productIdPtr != nullptr){
			*productIdPtr = tokenPtr->GetProductId();
		}
		if (tenantIdPtr != nullptr){
			*tenantIdPtr = tokenPtr->GetTenantId();
		}

		return true;
	}

	virtual QByteArrayList GetServerTokenIds(const QByteArray& /*clientProductId*/, bool* isReadPtr = nullptr) const override
	{
		if (isReadPtr != nullptr){
			*isReadPtr = true;
		}

		return QByteArrayList();
	}

	virtual QByteArrayList GetTokenIds(const QByteArray& /*userId*/) const override
	{
		return tokens.keys();
	}

	virtual IPersonalAccessTokenSharedPtr GetToken(const QByteArray& tokenId) const override
	{
		const std::shared_ptr<CPersonalAccessToken> tokenPtr = tokens.value(tokenId);
		if (!tokenPtr){
			return IPersonalAccessTokenSharedPtr();
		}

		return IPersonalAccessTokenSharedPtr(new CPersonalAccessToken(*tokenPtr));
	}

	virtual bool RevokeToken(const QByteArray& tokenId) override
	{
		if (failRevoke || !tokens.contains(tokenId)){
			return false;
		}

		tokens[tokenId]->SetRevoked(true);

		return true;
	}

	virtual bool SetTokenScopes(const QByteArray& /*tokenId*/, const QByteArrayList& /*scopes*/) override
	{
		return false;
	}

	virtual bool UpdateLastUsedAt(const QByteArray& /*tokenId*/) override
	{
		return true;
	}

	virtual bool DeleteToken(const QByteArray& tokenId) override
	{
		return tokens.remove(tokenId) > 0;
	}

	virtual DeletionResult DeleteActiveToken(const QByteArray& tokenId) override
	{
		if (failDelete){
			return DR_FAILED;
		}

		if (!tokens.contains(tokenId)){
			return DR_NOT_FOUND;
		}

		if (tokens[tokenId]->IsRevoked()){
			return DR_REVOKED;
		}

		tokens.remove(tokenId);

		return DR_DELETED;
	}

	// reimplemented (iser::ISerializable)
	virtual bool Serialize(iser::IArchive& /*archive*/) override
	{
		return false;
	}

	std::shared_ptr<CPersonalAccessToken> FindByRaw(const QByteArray& rawToken) const
	{
		return tokens.value(rawTokens.value(rawToken));
	}

	QMap<QByteArray, std::shared_ptr<CPersonalAccessToken>> tokens;
	QMap<QByteArray, QByteArray> rawTokens;
	bool failCreate = false;
	bool failRevoke = false;
	bool failDelete = false;
	/// Called once after the next token is created
	std::function<void()> onCreate;
};


class CFakeAuthenticator: virtual public IOAuthUserAuthenticator
{
public:
	virtual AuthenticationResult Authenticate(
				const QString& login,
				const QString& password,
				const QString& secondFactorCode,
				const QByteArray& productId,
				bool isSystemUseNotificationAccepted) const override
	{
		lastProductId = productId;
		lastSecondFactorCode = secondFactorCode;
		++callCount;

		AuthenticationResult result;
		if (isFailing){
			result.status = AS_FAILED;

			return result;
		}

		// Like the sign-in of the application: refused before the credentials are checked
		if (notification.isAcknowledgmentRequired && !isSystemUseNotificationAccepted){
			result.status = AS_REFUSED;
			result.message = QStringLiteral("Accept the system use notification to sign in");

			return result;
		}

		if (login != QStringLiteral("alice") || password != QStringLiteral("secret")){
			result.status = AS_REFUSED;

			return result;
		}

		if (!requiredSecondFactorCode.isEmpty() && secondFactorCode != requiredSecondFactorCode){
			result.status = secondFactorCode.isEmpty() ? AS_SECOND_FACTOR_REQUIRED : AS_REFUSED;

			return result;
		}

		result.status = AS_OK;
		result.userId = "user-alice";
		result.name = QStringLiteral("Alice Example");
		result.email = QStringLiteral("alice@example.com");
		Organization outside;
		outside.permissions = permissions;
		result.organizations.append(outside);
		result.organizations += organizations;

		return result;
	}

	virtual bool GetSystemUseNotification(SystemUseNotification& systemUseNotification) const override
	{
		systemUseNotification = notification;

		return true;
	}

	virtual bool CanManageClients(const QByteArray& accessToken) const override
	{
		return accessToken == s_adminToken;
	}

	virtual QList<ExternalProvider> GetExternalProviders() const override
	{
		return externalProviders;
	}

	virtual bool BeginExternalSignIn(
				const QByteArray& providerId,
				const QByteArray& productId,
				bool isSystemUseNotificationAccepted,
				QByteArray& loginId,
				QString& authorizationUrl,
				QString& message) const override
	{
		lastProductId = productId;
		lastBegunProviderId = providerId;
		lastNoticeAccepted = isSystemUseNotificationAccepted;
		++beginCount;
		loginId = QByteArray("login-") + QByteArray::number(beginCount);
		authorizationUrl = externalAuthorizationUrl;
		message = beginMessage;

		return beginMessage.isEmpty();
	}

	virtual AuthenticationResult CompleteExternalSignIn(const QByteArray& loginId, const QString& secondFactorCode, const QByteArray& productId, const QByteArray& browserKey) const override
	{
		lastProductId = productId;
		lastCompletedLoginId = loginId;
		lastSecondFactorCode = secondFactorCode;
		lastBrowserKey = browserKey;

		AuthenticationResult result;
		result.status = externalStatus;
		if (externalStatus == AS_OK){
			result.userId = "user-alice";
			result.login = QStringLiteral("alice@example.com");
			Organization outside;
			outside.permissions = permissions;
			result.organizations.append(outside);
		}

		return result;
	}

	SystemUseNotification notification;
	/// Outside of any organization
	QByteArrayList permissions = {"/Administration/Assistant/UseMcp", "/Orders/View"};
	/// The organizations open to the user
	QList<Organization> organizations;
	bool isFailing = false;
	/// The account has a second factor with this code
	QString requiredSecondFactorCode;
	mutable QByteArray lastProductId;
	mutable QString lastSecondFactorCode;
	mutable int callCount = 0;
	QList<ExternalProvider> externalProviders;
	QString externalAuthorizationUrl = QStringLiteral("https://idp.example.com/authorize?state=s1");
	QString beginMessage;
	AuthenticationStatus externalStatus = AS_PENDING;
	mutable QByteArray lastBegunProviderId;
	mutable QByteArray lastCompletedLoginId;
	mutable QByteArray lastBrowserKey;
	mutable bool lastNoticeAccepted = false;
	mutable int beginCount = 0;
};


class CTestCollection: public imtbase::CObjectCollection
{
public:
	CTestCollection()
	{
		RegisterFactory<istd::TSingleFactory<istd::IChangeable, CIdentifiableOAuthRecord>>(Server::s_clientTypeId);
		RegisterFactory<istd::TSingleFactory<istd::IChangeable, CIdentifiableOAuthRecord>>(Server::s_grantTypeId);
	}

	virtual Id InsertNewObject(
				const QByteArray& typeId,
				const QString& name,
				const QString& description,
				const istd::IChangeable* defaultValuePtr = nullptr,
				const Id& proposedElementId = Id(),
				const idoc::IDocumentMetaInfo* dataMetaInfoPtr = nullptr,
				const idoc::IDocumentMetaInfo* elementMetaInfoPtr = nullptr,
				const imtbase::IOperationContext* operationContextPtr = nullptr) override
	{
		if (failWrites){
			return Id();
		}

		return imtbase::CObjectCollection::InsertNewObject(typeId, name, description, defaultValuePtr, proposedElementId, dataMetaInfoPtr, elementMetaInfoPtr, operationContextPtr);
	}

	virtual bool SetObjectData(
				const Id& objectId,
				const istd::IChangeable& object,
				CompatibilityMode mode = CM_WITHOUT_REFS,
				const imtbase::IOperationContext* operationContextPtr = nullptr) override
	{
		if (failWrites){
			return false;
		}

		return imtbase::CObjectCollection::SetObjectData(objectId, object, mode, operationContextPtr);
	}

	virtual bool GetObjectData(const Id& objectId, DataPtr& dataPtr, const iprm::IParamsSet* dataConfigurationPtr = nullptr) const override
	{
		++getObjectDataCalls;

		return imtbase::CObjectCollection::GetObjectData(objectId, dataPtr, dataConfigurationPtr);
	}

	QJsonObject Read(const QByteArray& id) const
	{
		DataPtr dataPtr;
		if (!GetObjectData(id, dataPtr)){
			return QJsonObject();
		}

		const COAuthRecord* recordPtr = dynamic_cast<const COAuthRecord*>(dataPtr.GetPtr());

		return (recordPtr != nullptr) ? recordPtr->GetData() : QJsonObject();
	}

	bool Write(const QByteArray& id, const QJsonObject& data)
	{
		CIdentifiableOAuthRecord record;
		record.SetObjectUuid(id);
		record.SetData(data);

		return SetObjectData(id, record);
	}

	bool failWrites = false;
	mutable int getObjectDataCalls = 0;
};


QDateTime FromIso(const QJsonValue& value)
{
	return QDateTime::fromString(value.toString(), Qt::ISODate);
}


QJsonObject ParseJson(const Server::HttpResponse& response)
{
	return QJsonDocument::fromJson(response.body).object();
}


QUrlQuery GetRedirectQuery(const Server::HttpResponse& response)
{
	return QUrlQuery(QUrl(QString::fromUtf8(response.headers.value("location"))));
}


QByteArray CreateForm(const QList<QPair<QString, QString>>& items)
{
	QUrlQuery query;
	for (const QPair<QString, QString>& item: items){
		query.addQueryItem(item.first, QString::fromUtf8(QUrl::toPercentEncoding(item.second)));
	}

	return query.toString(QUrl::FullyEncoded).toUtf8();
}


QByteArray FindRequestId(const Server::HttpResponse& page)
{
	const QByteArray marker = "name=\"request_id\" value=\"";
	const int index = page.body.indexOf(marker);
	if (index < 0){
		return QByteArray();
	}

	const int start = index + marker.size();

	return page.body.mid(start, page.body.indexOf('"', start) - start);
}


struct Fixture
{
	Fixture()
	{
		Server::Settings settings;
		settings.issuerUrl = QStringLiteral("https://auth.example.com/");
		settings.endpointPath = QStringLiteral("Puma/oauth");
		settings.defaultResourceUrl = QStringLiteral("https://auth.example.com/Puma/mcp");
		settings.defaultProductId = "Puma";
		settings.resourceProducts.insert(QStringLiteral("https://prolife.example.com/ProLife/mcp"), "ProLife");
		settings.productNames.insert("Puma", QStringLiteral("Puma"));

		server.SetSettings(settings);
		server.SetTokenManager(&tokenManager);
		server.SetClientCollection(&clients);
		server.SetGrantCollection(&grants);
		server.SetUserAuthenticator(&authenticator);
		server.SetClock([this](){ return now; });
	}

	Server::HttpResponse Register(const QJsonObject& metadata, const QByteArray& bearer = QByteArray())
	{
		Server::HttpRequest request;
		request.method = "POST";
		request.body = QJsonDocument(metadata).toJson();
		if (!bearer.isEmpty()){
			request.headers.insert("authorization", "Bearer " + bearer);
		}

		return server.HandleRegister(request);
	}

	QByteArray RegisterClient(const QString& redirectUri = s_claudeRedirect, const QString& name = QStringLiteral("Claude"))
	{
		QJsonObject metadata;
		metadata["client_name"] = name;
		metadata["redirect_uris"] = QJsonArray{redirectUri};
		metadata["token_endpoint_auth_method"] = QStringLiteral("none");

		return ParseJson(Register(metadata)).value("client_id").toString().toUtf8();
	}

	Server::HttpResponse Authorize(const QByteArray& clientId, const QString& redirectUri = s_claudeRedirect, const QByteArray& resource = QByteArray())
	{
		Server::HttpRequest request;
		request.method = "GET";
		request.query.insert("client_id", clientId);
		request.query.insert("redirect_uri", redirectUri.toUtf8());
		request.query.insert("response_type", "code");
		request.query.insert("state", "state-1");
		request.query.insert("code_challenge", Server::CreateCodeChallenge(s_verifier));
		request.query.insert("code_challenge_method", "S256");
		if (!resource.isEmpty()){
			request.query.insert("resource", resource);
		}

		return server.HandleAuthorize(request);
	}

	Server::HttpResponse AuthorizeOpenId(const QByteArray& clientId, const QByteArray& scope, const QByteArray& nonce = QByteArray(), const QByteArray& prompt = QByteArray())
	{
		Server::HttpRequest request;
		request.method = "GET";
		request.query.insert("client_id", clientId);
		request.query.insert("redirect_uri", s_claudeRedirect.toUtf8());
		request.query.insert("response_type", "code");
		request.query.insert("state", "state-1");
		request.query.insert("code_challenge", Server::CreateCodeChallenge(s_verifier));
		request.query.insert("code_challenge_method", "S256");
		request.query.insert("scope", scope);
		if (!nonce.isEmpty()){
			request.query.insert("nonce", nonce);
		}
		if (!prompt.isEmpty()){
			request.query.insert("prompt", prompt);
		}

		return server.HandleAuthorize(request);
	}

	void EnableOpenIdConnect()
	{
		Server::Settings settings = server.GetSettings();
		settings.idTokenSigningKey = imtcrypt::CJsonWebSignature::GenerateRsaPrivateKey(2048);
		server.SetSettings(settings);
	}

	Server::HttpResponse PostForm(const QList<QPair<QString, QString>>& items, const QByteArray& cookie = QByteArray())
	{
		Server::HttpRequest request;
		request.method = "POST";
		request.headers.insert("origin", "https://auth.example.com");
		if (!cookie.isEmpty()){
			request.headers.insert("cookie", cookie);
		}
		request.body = CreateForm(items);

		return server.HandleAuthorize(request);
	}

	Server::HttpResponse UserInfo(const QString& accessToken)
	{
		Server::HttpRequest request;
		request.method = "GET";
		request.headers.insert("authorization", "Bearer " + accessToken.toLatin1());

		return server.HandleUserInfo(request);
	}

	Server::HttpResponse SubmitForm(
				const QByteArray& requestId,
				const QString& action = QStringLiteral("OAuthSignIn"),
				const QString& password = QStringLiteral("secret"),
				const QByteArray& origin = "https://auth.example.com",
				const QString& secondFactorCode = QString(),
				bool isNoticeAccepted = false)
	{
		Server::HttpRequest request;
		request.method = "POST";
		if (!origin.isEmpty()){
			request.headers.insert("origin", origin);
		}

		QList<QPair<QString, QString>> items = {{"request_id", QString::fromLatin1(requestId)}, {"login", "alice"}, {"password", password}, {"action", action}, {"code", secondFactorCode}};
		if (isNoticeAccepted){
			items.append(qMakePair(QStringLiteral("accept_notice"), QStringLiteral("1")));
		}

		request.body = CreateForm(items);

		return server.HandleAuthorize(request);
	}

	Server::HttpResponse ChooseOrganization(const QByteArray& requestId, const QByteArray& organization, const QString& action = QStringLiteral("allow"))
	{
		Server::HttpRequest request;
		request.method = "POST";
		request.headers.insert("origin", "https://auth.example.com");
		request.body = CreateForm({{"request_id", QString::fromLatin1(requestId)}, {"organization", QString::fromUtf8(organization)}, {"action", action}});

		return server.HandleAuthorize(request);
	}

	QByteArray GetCode(const QByteArray& clientId, const QByteArray& resource = QByteArray())
	{
		const Server::HttpResponse redirect = SubmitForm(FindRequestId(Authorize(clientId, s_claudeRedirect, resource)));

		return GetRedirectQuery(redirect).queryItemValue("code").toLatin1();
	}

	Server::HttpResponse Token(const QList<QPair<QString, QString>>& items, const QByteArray& basic = QByteArray())
	{
		Server::HttpRequest request;
		request.method = "POST";
		request.body = CreateForm(items);
		if (!basic.isEmpty()){
			request.headers.insert("authorization", "Basic " + basic.toBase64());
		}

		return server.HandleToken(request);
	}

	Server::HttpResponse ExchangeCode(const QByteArray& clientId, const QByteArray& code, const QByteArray& verifier = s_verifier)
	{
		return Token({{"grant_type", "authorization_code"}, {"client_id", QString::fromUtf8(clientId)}, {"code", QString::fromLatin1(code)}, {"redirect_uri", s_claudeRedirect}, {"code_verifier", QString::fromLatin1(verifier)}});
	}

	Server::HttpResponse Refresh(const QByteArray& clientId, const QString& refreshToken)
	{
		return Token({{"grant_type", "refresh_token"}, {"client_id", QString::fromUtf8(clientId)}, {"refresh_token", refreshToken}});
	}

	QJsonObject Connect(const QByteArray& clientId)
	{
		return ParseJson(ExchangeCode(clientId, GetCode(clientId)));
	}

	QJsonObject GetGrant(const QString& refreshToken) const
	{
		return grants.Read(refreshToken.mid(8).section(QLatin1Char('.'), 0, 0).toUtf8());
	}

	QDateTime now = QDateTime::fromString(QStringLiteral("2026-11-28T12:00:00Z"), Qt::ISODate);
	CFakeTokenManager tokenManager;
	CFakeAuthenticator authenticator;
	CTestCollection clients;
	CTestCollection grants;
	Server server;
};


} // anonymous namespace


void COAuthAuthorizationServerTest::testMetadata()
{
	Fixture fixture;
	const QJsonObject metadata = ParseJson(fixture.server.HandleMetadata());
	QCOMPARE(metadata.value("issuer").toString(), QStringLiteral("https://auth.example.com"));
	QCOMPARE(metadata.value("authorization_endpoint").toString(), QStringLiteral("https://auth.example.com/Puma/oauth/authorize"));
	QCOMPARE(metadata.value("token_endpoint").toString(), QStringLiteral("https://auth.example.com/Puma/oauth/token"));
	QCOMPARE(metadata.value("registration_endpoint").toString(), QStringLiteral("https://auth.example.com/Puma/oauth/register"));
	QCOMPARE(metadata.value("revocation_endpoint").toString(), QStringLiteral("https://auth.example.com/Puma/oauth/revoke"));
	QCOMPARE(metadata.value("code_challenge_methods_supported").toArray(), QJsonArray({"S256"}));
	QVERIFY(metadata.value("authorization_response_iss_parameter_supported").toBool());
}


void COAuthAuthorizationServerTest::testRegister_ClaudeAndLoopbackAccepted()
{
	Fixture fixture;
	QJsonObject metadata;
	metadata["client_name"] = QStringLiteral("Claude");
	metadata["redirect_uris"] = QJsonArray{s_claudeRedirect, QStringLiteral("http://localhost:33418/callback")};
	metadata["grant_types"] = QJsonArray{"authorization_code", "refresh_token"};
	metadata["response_types"] = QJsonArray{"code"};
	metadata["token_endpoint_auth_method"] = QStringLiteral("none");

	const Server::HttpResponse response = fixture.Register(metadata);
	QCOMPARE(response.status, Server::HS_CREATED);
	const QJsonObject body = ParseJson(response);
	const QByteArray clientId = body.value("client_id").toString().toUtf8();
	QVERIFY(!clientId.isEmpty());
	QVERIFY(!body.contains("client_secret"));
	QCOMPARE(body.value("token_endpoint_auth_method").toString(), QStringLiteral("none"));
	QCOMPARE(fixture.clients.Read(clientId).value("registration").toString(), QStringLiteral("dynamic"));

	// Default of a dynamic client: public
	metadata.remove("token_endpoint_auth_method");
	QCOMPARE(ParseJson(fixture.Register(metadata)).value("token_endpoint_auth_method").toString(), QStringLiteral("none"));

	// A confidential dynamic client gets a secret; only its hash is stored
	metadata["token_endpoint_auth_method"] = QStringLiteral("client_secret_post");
	const QJsonObject confidential = ParseJson(fixture.Register(metadata));
	const QString secret = confidential.value("client_secret").toString();
	QVERIFY(secret.startsWith("imt_ocs_"));
	const QJsonObject stored = fixture.clients.Read(confidential.value("client_id").toString().toUtf8());
	QVERIFY(!QJsonDocument(stored).toJson().contains(secret.toUtf8()));
	QCOMPARE(stored.value("secretHash").toString().toLatin1(), Server::HashSecret(secret.toLatin1()));
}


void COAuthAuthorizationServerTest::testRegister_ForeignRedirectRefused()
{
	Fixture fixture;
	for (const QString& uri: {
				QStringLiteral("https://evil.example.com/callback"),
				QStringLiteral("http://claude.ai/api/mcp/auth_callback"),
				QStringLiteral("https://claude.ai.evil.example/cb"),
				QStringLiteral("https://evilclaude.ai/cb"),
				QStringLiteral("https://claude.ai/cb#fragment"),
				QStringLiteral("https://user@claude.ai/cb"),
				QStringLiteral("myapp://callback"),
				QStringLiteral("/relative")}){
		QJsonObject metadata;
		metadata["redirect_uris"] = QJsonArray{uri};
		const Server::HttpResponse response = fixture.Register(metadata);
		QVERIFY2(response.status == Server::HS_BAD_REQUEST, qPrintable(uri));
		QCOMPARE(ParseJson(response).value("error").toString(), QStringLiteral("invalid_redirect_uri"));
	}

	QJsonObject noUris;
	QCOMPARE(fixture.Register(noUris).status, Server::HS_BAD_REQUEST);

	QJsonObject implicit;
	implicit["redirect_uris"] = QJsonArray{s_claudeRedirect};
	implicit["grant_types"] = QJsonArray{"implicit"};
	QCOMPARE(ParseJson(fixture.Register(implicit)).value("error").toString(), QStringLiteral("invalid_client_metadata"));
	QCOMPARE(fixture.clients.GetElementIds().size(), 0);
}


void COAuthAuthorizationServerTest::testRegister_DisabledOrLimited()
{
	Fixture fixture;
	Server::Settings settings = fixture.server.GetSettings();
	settings.isDynamicRegistrationEnabled = false;
	fixture.server.SetSettings(settings);

	QJsonObject metadata;
	metadata["redirect_uris"] = QJsonArray{s_claudeRedirect};
	QCOMPARE(fixture.Register(metadata).status, Server::HS_FORBIDDEN);

	settings.isDynamicRegistrationEnabled = true;
	settings.maxRegistrationsPerHour = 2;
	fixture.server.SetSettings(settings);
	QCOMPARE(fixture.Register(metadata).status, Server::HS_CREATED);
	QCOMPARE(fixture.Register(metadata).status, Server::HS_CREATED);
	QCOMPARE(fixture.Register(metadata).status, Server::HS_TOO_MANY_REQUESTS);

	fixture.now = fixture.now.addSecs(3601);
	QCOMPARE(fixture.Register(metadata).status, Server::HS_CREATED);
}


void COAuthAuthorizationServerTest::testRegister_ManualWithAdministratorToken()
{
	Fixture fixture;
	QJsonObject metadata;
	metadata["client_name"] = QStringLiteral("Internal tool");
	metadata["redirect_uris"] = QJsonArray{QStringLiteral("https://tools.example.com/callback")};

	QCOMPARE(fixture.Register(metadata, "other-token").status, Server::HS_FORBIDDEN);

	const Server::HttpResponse response = fixture.Register(metadata, s_adminToken);
	QCOMPARE(response.status, Server::HS_CREATED);
	const QJsonObject body = ParseJson(response);
	QCOMPARE(body.value("token_endpoint_auth_method").toString(), QStringLiteral("client_secret_basic"));
	QVERIFY(body.value("client_secret").toString().startsWith("imt_ocs_"));
	QCOMPARE(fixture.clients.Read(body.value("client_id").toString().toUtf8()).value("registration").toString(), QStringLiteral("manual"));

	// Also for the administrator: no plain HTTP outside the loopback address
	metadata["redirect_uris"] = QJsonArray{QStringLiteral("http://tools.example.com/callback")};
	QCOMPARE(fixture.Register(metadata, s_adminToken).status, Server::HS_BAD_REQUEST);

	// Registration with the token of the administrator works when dynamic registration is off
	Server::Settings settings = fixture.server.GetSettings();
	settings.isDynamicRegistrationEnabled = false;
	fixture.server.SetSettings(settings);
	metadata["redirect_uris"] = QJsonArray{QStringLiteral("myapp://callback")};
	QCOMPARE(fixture.Register(metadata, s_adminToken).status, Server::HS_CREATED);
}


void COAuthAuthorizationServerTest::testAuthorize_ShowsEscapedPage()
{
	Fixture fixture;
	const QByteArray clientId = fixture.RegisterClient(s_claudeRedirect, QStringLiteral("<script>alert(1)</script>"));

	const Server::HttpResponse page = fixture.Authorize(clientId);
	QCOMPARE(page.status, Server::HS_OK);
	QVERIFY(page.contentType.startsWith("text/html"));
	QVERIFY(!page.body.contains("<script>"));
	QVERIFY(page.body.contains("&lt;script&gt;"));
	QVERIFY(page.body.contains("<b>claude.ai</b>"));
	QVERIFY(!FindRequestId(page).isEmpty());
	QCOMPARE(page.headers.value("x-frame-options"), QByteArray("DENY"));
	QVERIFY(page.headers.value("content-security-policy").contains("frame-ancestors 'none'"));
	QCOMPARE(page.headers.value("cache-control"), QByteArray("no-store"));
	// With "no-referrer" Chromium sends the form with "Origin: null", which the servlet refuses
	QCOMPARE(page.headers.value("referrer-policy"), QByteArray("same-origin"));
	QCOMPARE(fixture.authenticator.callCount, 0);
}


void COAuthAuthorizationServerTest::testAuthorize_UnknownClientOrRedirectShowsError()
{
	Fixture fixture;
	const QByteArray clientId = fixture.RegisterClient();

	Server::HttpResponse response = fixture.Authorize("unknown-client");
	QCOMPARE(response.status, Server::HS_BAD_REQUEST);
	QVERIFY(!response.headers.contains("location"));

	// Never redirect to an address that is not registered
	response = fixture.Authorize(clientId, QStringLiteral("https://claude.ai/other"));
	QCOMPARE(response.status, Server::HS_BAD_REQUEST);
	QVERIFY(!response.headers.contains("location"));

	// A native application may listen on another port of the loopback address, not on another path or host
	const QByteArray nativeClientId = fixture.RegisterClient(QStringLiteral("http://localhost:33418/callback"));
	QCOMPARE(fixture.Authorize(nativeClientId, QStringLiteral("http://localhost:51000/callback")).status, Server::HS_OK);
	QCOMPARE(fixture.Authorize(nativeClientId, QStringLiteral("http://localhost:51000/other")).status, Server::HS_BAD_REQUEST);
	QCOMPARE(fixture.Authorize(nativeClientId, QStringLiteral("http://127.0.0.1:33418/callback")).status, Server::HS_BAD_REQUEST);

	// The port is free only for the loopback address
	QCOMPARE(fixture.Authorize(clientId, QStringLiteral("https://claude.ai:8443/api/mcp/auth_callback")).status, Server::HS_BAD_REQUEST);
}


void COAuthAuthorizationServerTest::testAuthorize_PkceRequired()
{
	Fixture fixture;
	const QByteArray clientId = fixture.RegisterClient();

	Server::HttpRequest request;
	request.method = "GET";
	request.query.insert("client_id", clientId);
	request.query.insert("redirect_uri", s_claudeRedirect.toUtf8());
	request.query.insert("response_type", "code");
	request.query.insert("state", "xyz");

	Server::HttpResponse response = fixture.server.HandleAuthorize(request);
	QCOMPARE(response.status, Server::HS_FOUND);
	QUrlQuery query = GetRedirectQuery(response);
	QCOMPARE(query.queryItemValue("error"), QStringLiteral("invalid_request"));
	QCOMPARE(query.queryItemValue("state"), QStringLiteral("xyz"));
	QCOMPARE(query.queryItemValue("iss", QUrl::FullyDecoded), QStringLiteral("https://auth.example.com"));

	request.query.insert("code_challenge", s_verifier.left(43));
	request.query.insert("code_challenge_method", "plain");
	QCOMPARE(GetRedirectQuery(fixture.server.HandleAuthorize(request)).queryItemValue("error"), QStringLiteral("invalid_request"));

	request.query.insert("code_challenge_method", "S256");
	request.query.insert("response_type", "token");
	QCOMPARE(GetRedirectQuery(fixture.server.HandleAuthorize(request)).queryItemValue("error"), QStringLiteral("unsupported_response_type"));
}


void COAuthAuthorizationServerTest::testAuthorize_UnknownResourceRefused()
{
	Fixture fixture;
	const QByteArray clientId = fixture.RegisterClient();

	const Server::HttpResponse response = fixture.Authorize(clientId, s_claudeRedirect, "https://other.example.com/mcp");
	QCOMPARE(GetRedirectQuery(response).queryItemValue("error"), QStringLiteral("invalid_target"));
}


void COAuthAuthorizationServerTest::testAuthorize_CallbackOriginAllowedByCsp()
{
	Fixture fixture;
	const QByteArray clientId = fixture.RegisterClient();
	const Server::HttpResponse page = fixture.Authorize(clientId);
	const QByteArray contentSecurityPolicy = page.headers.value("content-security-policy");
	QVERIFY(contentSecurityPolicy.contains("form-action 'self' https://claude.ai"));
	const QByteArray requestId = FindRequestId(page);

	const Server::HttpResponse response = fixture.SubmitForm(requestId);
	QCOMPARE(response.status, Server::HS_FOUND);
	QVERIFY(contentSecurityPolicy.contains("frame-ancestors 'none'"));
}


void COAuthAuthorizationServerTest::testFlow_IssuesPersonalAccessTokenOfProduct()
{
	Fixture fixture;
	const QByteArray clientId = fixture.RegisterClient();

	const Server::HttpResponse page = fixture.Authorize(clientId, s_claudeRedirect, "https://AUTH.example.com/Puma/mcp/");
	QCOMPARE(page.status, Server::HS_OK);

	const Server::HttpResponse redirect = fixture.SubmitForm(FindRequestId(page));
	QCOMPARE(redirect.status, Server::HS_FOUND);
	const QUrl location(QString::fromUtf8(redirect.headers.value("location")));
	QCOMPARE(location.host(), QStringLiteral("claude.ai"));
	QCOMPARE(location.path(), QStringLiteral("/api/mcp/auth_callback"));
	const QUrlQuery query(location);
	QCOMPARE(query.queryItemValue("state"), QStringLiteral("state-1"));
	QCOMPARE(query.queryItemValue("iss", QUrl::FullyDecoded), QStringLiteral("https://auth.example.com"));
	const QByteArray code = query.queryItemValue("code").toLatin1();
	QCOMPARE(code.size(), 43);
	QCOMPARE(fixture.authenticator.lastProductId, QByteArray("Puma"));

	const Server::HttpResponse tokenResponse = fixture.ExchangeCode(clientId, code);
	QCOMPARE(tokenResponse.status, Server::HS_OK);
	QCOMPARE(tokenResponse.headers.value("cache-control"), QByteArray("no-store"));
	const QJsonObject tokens = ParseJson(tokenResponse);
	QCOMPARE(tokens.value("token_type").toString(), QStringLiteral("Bearer"));
	QCOMPARE(tokens.value("expires_in").toInt(), 3600);
	QVERIFY(tokens.value("refresh_token").toString().startsWith("imt_ort_"));

	// The access token is a personal access token of the user for the product, limited to the permissions of the sign-in
	const std::shared_ptr<CPersonalAccessToken> tokenPtr = fixture.tokenManager.FindByRaw(tokens.value("access_token").toString().toLatin1());
	QVERIFY(tokenPtr);
	QCOMPARE(tokenPtr->GetUserId(), QByteArray("user-alice"));
	QCOMPARE(tokenPtr->GetProductId(), QByteArray("Puma"));
	QCOMPARE(tokenPtr->GetScopes(), fixture.authenticator.permissions);
	QCOMPARE(tokenPtr->GetExpiresAt(), fixture.now.addSecs(3600));
	QCOMPARE(tokenPtr->GetName(), QStringLiteral("OAuth: Claude"));

	const QJsonObject grant = fixture.GetGrant(tokens.value("refresh_token").toString());
	QCOMPARE(grant.value("userId").toString(), QStringLiteral("user-alice"));
	QCOMPARE(grant.value("clientId").toString().toUtf8(), clientId);
	QCOMPARE(grant.value("accessTokenId").toString().toUtf8(), tokenPtr->GetId());
	QCOMPARE(tokenPtr->GetDescription(), QStringLiteral("OAuth grant ") + grant.value("grantId").toString());

	// No secret in the stored grant
	const QByteArray stored = QJsonDocument(grant).toJson();
	QVERIFY(!stored.contains(tokens.value("refresh_token").toString().toUtf8()));
	QVERIFY(!stored.contains(tokens.value("access_token").toString().toUtf8()));
}


void COAuthAuthorizationServerTest::testFlow_ConfiguredResourceGivesItsProduct()
{
	Fixture fixture;
	const QByteArray clientId = fixture.RegisterClient();

	const QByteArray code = fixture.GetCode(clientId, "https://prolife.example.com/ProLife/mcp");
	QCOMPARE(fixture.authenticator.lastProductId, QByteArray("ProLife"));

	// The token request may repeat the resource, but not change it
	Server::HttpResponse response = fixture.Token({{"grant_type", "authorization_code"}, {"client_id", QString::fromUtf8(clientId)}, {"code", QString::fromLatin1(code)}, {"redirect_uri", s_claudeRedirect}, {"code_verifier", QString::fromLatin1(s_verifier)}, {"resource", "https://auth.example.com/Puma/mcp"}});
	QCOMPARE(ParseJson(response).value("error").toString(), QStringLiteral("invalid_target"));

	const QByteArray secondCode = fixture.GetCode(clientId, "https://prolife.example.com/ProLife/mcp");
	response = fixture.Token({{"grant_type", "authorization_code"}, {"client_id", QString::fromUtf8(clientId)}, {"code", QString::fromLatin1(secondCode)}, {"redirect_uri", s_claudeRedirect}, {"code_verifier", QString::fromLatin1(s_verifier)}, {"resource", "https://prolife.example.com/ProLife/mcp"}});
	QCOMPARE(response.status, Server::HS_OK);
	QCOMPARE(fixture.tokenManager.FindByRaw(ParseJson(response).value("access_token").toString().toLatin1())->GetProductId(), QByteArray("ProLife"));
}


void COAuthAuthorizationServerTest::testSignIn_WrongPasswordAndAttemptLimit()
{
	Fixture fixture;
	const QByteArray clientId = fixture.RegisterClient();
	const QByteArray requestId = FindRequestId(fixture.Authorize(clientId));

	Server::HttpResponse response = fixture.SubmitForm(requestId, QStringLiteral("OAuthSignIn"), QStringLiteral("wrong"));
	QCOMPARE(response.status, Server::HS_OK);
	QVERIFY(response.body.contains("The user name or the password is wrong."));
	QCOMPARE(FindRequestId(response), requestId);
	QVERIFY(!response.body.contains("wrong\""));

	fixture.authenticator.isFailing = true;
	response = fixture.SubmitForm(requestId);
	QVERIFY(response.body.contains("could not be checked"));
	fixture.authenticator.isFailing = false;

	for (int attempt = 2; attempt < Server::MAX_SIGN_IN_ATTEMPTS; ++attempt){
		QCOMPARE(fixture.SubmitForm(requestId, QStringLiteral("OAuthSignIn"), QStringLiteral("wrong")).status, Server::HS_OK);
	}

	QCOMPARE(fixture.SubmitForm(requestId, QStringLiteral("OAuthSignIn"), QStringLiteral("wrong")).status, Server::HS_FORBIDDEN);

	// The request is gone, also for the right password
	response = fixture.SubmitForm(requestId);
	QCOMPARE(response.status, Server::HS_BAD_REQUEST);
	QVERIFY(!response.headers.contains("location"));
}


void COAuthAuthorizationServerTest::testSignIn_SecondFactorStepIsNoFailedAttempt()
{
	Fixture fixture;
	fixture.authenticator.requiredSecondFactorCode = QStringLiteral("123456");
	const QByteArray clientId = fixture.RegisterClient();
	const QByteArray requestId = FindRequestId(fixture.Authorize(clientId));

	// The page asks for the code; a right password without it never uses up the attempts
	for (int attempt = 0; attempt < Server::MAX_SIGN_IN_ATTEMPTS + 1; ++attempt){
		const Server::HttpResponse response = fixture.SubmitForm(requestId);
		QCOMPARE(response.status, Server::HS_OK);
		QVERIFY(response.body.contains("Enter the code from your authenticator app."));
		QVERIFY(response.body.contains("name=\"code\""));
		QCOMPARE(FindRequestId(response), requestId);
	}

	// A wrong code is a failed attempt
	QCOMPARE(fixture.SubmitForm(requestId, QStringLiteral("OAuthSignIn"), QStringLiteral("secret"), "https://auth.example.com", QStringLiteral("000000")).status, Server::HS_OK);

	const Server::HttpResponse redirect = fixture.SubmitForm(requestId, QStringLiteral("OAuthSignIn"), QStringLiteral("secret"), "https://auth.example.com", QStringLiteral(" 123456 "));
	QCOMPARE(fixture.authenticator.lastSecondFactorCode, QStringLiteral("123456"));
	QVERIFY(!GetRedirectQuery(redirect).queryItemValue("code").isEmpty());

	// With a notification to accept, the code step asks for the acceptance again; the sign-in needs both
	fixture.authenticator.notification.text = QStringLiteral("Authorized use only");
	fixture.authenticator.notification.isAcknowledgmentRequired = true;
	const QByteArray noticeRequestId = FindRequestId(fixture.Authorize(clientId));

	const Server::HttpResponse codePage = fixture.SubmitForm(noticeRequestId, QStringLiteral("OAuthSignIn"), QStringLiteral("secret"), "https://auth.example.com", QString(), true);
	QCOMPARE(codePage.status, Server::HS_OK);
	QVERIFY(codePage.body.contains("Enter the code from your authenticator app."));
	QVERIFY(codePage.body.contains("name=\"accept_notice\" value=\"1\" required"));

	const Server::HttpResponse noticeRedirect = fixture.SubmitForm(noticeRequestId, QStringLiteral("OAuthSignIn"), QStringLiteral("secret"), "https://auth.example.com", QStringLiteral("123456"), true);
	QVERIFY(!GetRedirectQuery(noticeRedirect).queryItemValue("code").isEmpty());
}


void COAuthAuthorizationServerTest::testSignIn_SystemUseNotification()
{
	Fixture fixture;
	const QByteArray clientId = fixture.RegisterClient();

	// Without a text there is no notification
	Server::HttpResponse page = fixture.Authorize(clientId);
	QCOMPARE(page.body.count("<style>"), 1);
	QVERIFY(page.body.indexOf("</style>") < page.body.indexOf("</head>"));
	QVERIFY(!page.body.contains("class=\"notice\""));
	QVERIFY(!page.body.contains("accept_notice"));

	// Shown escaped; nothing to accept
	fixture.authenticator.notification.text = QStringLiteral("Authorized use only <b>%1</b>");
	page = fixture.Authorize(clientId);
	QVERIFY(page.body.contains("Authorized use only &lt;b&gt;%1&lt;/b&gt;"));
	QCOMPARE(page.body.count("class=\"notice\""), 1);
	QVERIFY(page.body.indexOf("class=\"notice\"") > page.body.indexOf("<form"));
	QCOMPARE(page.body.count("<style>"), 1);
	QVERIFY(!page.body.contains("accept_notice"));
	QCOMPARE(fixture.SubmitForm(FindRequestId(page)).status, Server::HS_FOUND);

	// The acknowledgment is required: the page asks for it and the sign-in passes it on
	fixture.authenticator.notification.isAcknowledgmentRequired = true;
	page = fixture.Authorize(clientId);
	QVERIFY(page.body.contains("name=\"accept_notice\" value=\"1\" required"));

	const QByteArray requestId = FindRequestId(page);
	Server::HttpResponse response = fixture.SubmitForm(requestId);
	QCOMPARE(response.status, Server::HS_OK);
	QVERIFY(response.body.contains("Accept the system use notification to sign in"));
	QVERIFY(response.body.contains("accept_notice"));
	QCOMPARE(FindRequestId(response), requestId);

	response = fixture.SubmitForm(requestId, QStringLiteral("OAuthSignIn"), QStringLiteral("secret"), "https://auth.example.com", QString(), true);
	QCOMPARE(response.status, Server::HS_FOUND);
	QVERIFY(!GetRedirectQuery(response).queryItemValue("code").isEmpty());
}


void COAuthAuthorizationServerTest::testSignIn_DenyAndNoPermissions()
{
	Fixture fixture;
	const QByteArray clientId = fixture.RegisterClient();

	Server::HttpResponse response = fixture.SubmitForm(FindRequestId(fixture.Authorize(clientId)), QStringLiteral("deny"));
	QCOMPARE(response.status, Server::HS_FOUND);
	QCOMPARE(GetRedirectQuery(response).queryItemValue("error"), QStringLiteral("access_denied"));
	QVERIFY(GetRedirectQuery(response).queryItemValue("code").isEmpty());
	QCOMPARE(fixture.authenticator.callCount, 0);

	fixture.authenticator.permissions.clear();
	response = fixture.SubmitForm(FindRequestId(fixture.Authorize(clientId)));
	QCOMPARE(GetRedirectQuery(response).queryItemValue("error"), QStringLiteral("access_denied"));
	QVERIFY(GetRedirectQuery(response).queryItemValue("code").isEmpty());
}


void COAuthAuthorizationServerTest::testSignIn_ForeignOriginRefused()
{
	Fixture fixture;
	const QByteArray clientId = fixture.RegisterClient();
	const QByteArray requestId = FindRequestId(fixture.Authorize(clientId));

	QCOMPARE(fixture.SubmitForm(requestId, QStringLiteral("OAuthSignIn"), QStringLiteral("secret"), "https://evil.example.com").status, Server::HS_FORBIDDEN);
	QCOMPARE(fixture.authenticator.callCount, 0);

	// Without an Origin header (older browsers) the form is accepted
	QCOMPARE(fixture.SubmitForm(requestId, QStringLiteral("OAuthSignIn"), QStringLiteral("secret"), QByteArray()).status, Server::HS_FOUND);
}


void COAuthAuthorizationServerTest::testSignIn_CanonicalOrigins()
{
	const QList<QPair<QString, QByteArray>> origins = {
		{QStringLiteral("https://auth.example.com:443"), QByteArrayLiteral("https://auth.example.com")},
		{QStringLiteral("http://auth.example.com:80"), QByteArrayLiteral("http://auth.example.com")},
		{QStringLiteral("https://[::1]"), QByteArrayLiteral("https://[::1]")},
		{QStringLiteral("https://[::1]:8443"), QByteArrayLiteral("https://[::1]:8443")}
	};

	for (const auto& origin: origins){
		Fixture fixture;
		Server::Settings settings = fixture.server.GetSettings();
		settings.issuerUrl = origin.first;
		fixture.server.SetSettings(settings);
		const QByteArray clientId = fixture.RegisterClient();
		const QByteArray requestId = FindRequestId(fixture.Authorize(clientId));
		QVERIFY(!requestId.isEmpty());
		QCOMPARE(fixture.SubmitForm(requestId, QStringLiteral("OAuthSignIn"), QStringLiteral("secret"), origin.second).status, Server::HS_FOUND);
	}
}


void COAuthAuthorizationServerTest::testSignIn_ExpiredRequest()
{
	Fixture fixture;
	const QByteArray clientId = fixture.RegisterClient();
	const QByteArray requestId = FindRequestId(fixture.Authorize(clientId));

	fixture.now = fixture.now.addSecs(601);
	const Server::HttpResponse response = fixture.SubmitForm(requestId);
	QCOMPARE(response.status, Server::HS_BAD_REQUEST);
	QVERIFY(response.body.contains("Start the connection again"));
	QCOMPARE(fixture.authenticator.callCount, 0);

	// A finished request cannot give a second code
	const QByteArray secondId = FindRequestId(fixture.Authorize(clientId));
	QCOMPARE(fixture.SubmitForm(secondId).status, Server::HS_FOUND);
	QCOMPARE(fixture.SubmitForm(secondId).status, Server::HS_BAD_REQUEST);
}


void COAuthAuthorizationServerTest::testCode_VerifierRedirectClientAndExpiry()
{
	Fixture fixture;
	const QByteArray clientId = fixture.RegisterClient();
	const QByteArray otherClientId = fixture.RegisterClient();

	QCOMPARE(ParseJson(fixture.ExchangeCode(clientId, fixture.GetCode(clientId), "wrong-verifier-0123456789-0123456789-0123456789")).value("error").toString(), QStringLiteral("invalid_grant"));
	QCOMPARE(ParseJson(fixture.ExchangeCode(otherClientId, fixture.GetCode(clientId))).value("error").toString(), QStringLiteral("invalid_grant"));

	const QByteArray code = fixture.GetCode(clientId);
	const Server::HttpResponse wrongRedirect = fixture.Token({{"grant_type", "authorization_code"}, {"client_id", QString::fromUtf8(clientId)}, {"code", QString::fromLatin1(code)}, {"redirect_uri", "https://claude.ai/other"}, {"code_verifier", QString::fromLatin1(s_verifier)}});
	QCOMPARE(ParseJson(wrongRedirect).value("error").toString(), QStringLiteral("invalid_grant"));

	const QByteArray expiredCode = fixture.GetCode(clientId);
	fixture.now = fixture.now.addSecs(121);
	QCOMPARE(ParseJson(fixture.ExchangeCode(clientId, expiredCode)).value("error").toString(), QStringLiteral("invalid_grant"));

	QVERIFY(fixture.tokenManager.tokens.isEmpty());
	QCOMPARE(fixture.grants.GetElementIds().size(), 0);
}


void COAuthAuthorizationServerTest::testCode_UsedTwiceEndsGrant()
{
	Fixture fixture;
	const QByteArray clientId = fixture.RegisterClient();
	const QByteArray code = fixture.GetCode(clientId);

	const QJsonObject tokens = ParseJson(fixture.ExchangeCode(clientId, code));
	const std::shared_ptr<CPersonalAccessToken> tokenPtr = fixture.tokenManager.FindByRaw(tokens.value("access_token").toString().toLatin1());
	QVERIFY(tokenPtr && !tokenPtr->IsRevoked());

	QCOMPARE(ParseJson(fixture.ExchangeCode(clientId, code)).value("error").toString(), QStringLiteral("invalid_grant"));
	QVERIFY(tokenPtr->IsRevoked());
	QVERIFY(fixture.GetGrant(tokens.value("refresh_token").toString()).value("revoked").toBool());
	QCOMPARE(ParseJson(fixture.Refresh(clientId, tokens.value("refresh_token").toString())).value("error").toString(), QStringLiteral("invalid_grant"));
}


void COAuthAuthorizationServerTest::testCode_UsedConcurrentlyEndsGrant()
{
	Fixture fixture;
	const QByteArray clientId = fixture.RegisterClient();
	const QByteArray code = fixture.GetCode(clientId);

	// The second exchange arrives while the first one issues its tokens
	Server::HttpResponse secondResponse;
	std::thread secondExchange;
	fixture.tokenManager.onCreate = [&fixture, &secondExchange, &secondResponse, clientId, code](){
		secondExchange = std::thread([&fixture, &secondResponse, clientId, code](){
			secondResponse = fixture.ExchangeCode(clientId, code);
		});
		std::this_thread::sleep_for(std::chrono::milliseconds(200));
	};

	const QJsonObject tokens = ParseJson(fixture.ExchangeCode(clientId, code));
	secondExchange.join();

	QVERIFY(!tokens.value("access_token").toString().isEmpty());
	QCOMPARE(ParseJson(secondResponse).value("error").toString(), QStringLiteral("invalid_grant"));
	QVERIFY(fixture.GetGrant(tokens.value("refresh_token").toString()).value("revoked").toBool());
	QVERIFY(fixture.tokenManager.FindByRaw(tokens.value("access_token").toString().toLatin1())->IsRevoked());
}


void COAuthAuthorizationServerTest::testCode_FailedEndingRepeatedOnNextUse()
{
	Fixture fixture;
	const QByteArray clientId = fixture.RegisterClient();
	const QByteArray code = fixture.GetCode(clientId);
	const QJsonObject tokens = ParseJson(fixture.ExchangeCode(clientId, code));

	fixture.tokenManager.failRevoke = true;
	fixture.tokenManager.failDelete = true;
	QCOMPARE(fixture.ExchangeCode(clientId, code).status, Server::HS_INTERNAL_ERROR);
	QVERIFY(!fixture.GetGrant(tokens.value("refresh_token").toString()).value("revoked").toBool());

	fixture.tokenManager.failRevoke = false;
	fixture.tokenManager.failDelete = false;
	QCOMPARE(ParseJson(fixture.ExchangeCode(clientId, code)).value("error").toString(), QStringLiteral("invalid_grant"));
	QVERIFY(fixture.GetGrant(tokens.value("refresh_token").toString()).value("revoked").toBool());
	QVERIFY(fixture.tokenManager.FindByRaw(tokens.value("access_token").toString().toLatin1())->IsRevoked());
}


void COAuthAuthorizationServerTest::testCode_DefaultResourceNamed()
{
	Fixture fixture;
	const QByteArray clientId = fixture.RegisterClient();
	const QByteArray code = fixture.GetCode(clientId);

	const Server::HttpResponse response = fixture.Token({{"grant_type", "authorization_code"}, {"client_id", QString::fromUtf8(clientId)}, {"code", QString::fromLatin1(code)}, {"redirect_uri", s_claudeRedirect}, {"code_verifier", QString::fromLatin1(s_verifier)}, {"resource", "https://auth.example.com/Puma/mcp"}});
	QCOMPARE(response.status, Server::HS_OK);

	const QString refreshToken = ParseJson(response).value("refresh_token").toString();
	QCOMPARE(fixture.GetGrant(refreshToken).value("resource").toString(), QStringLiteral("https://auth.example.com/Puma/mcp"));
	QCOMPARE(fixture.Token({{"grant_type", "refresh_token"}, {"client_id", QString::fromUtf8(clientId)}, {"refresh_token", refreshToken}, {"resource", "https://auth.example.com/Puma/mcp"}}).status, Server::HS_OK);
}


void COAuthAuthorizationServerTest::testRefresh_RotatesAndDeletesOldAccessToken()
{
	Fixture fixture;
	const QByteArray clientId = fixture.RegisterClient();
	const QJsonObject first = fixture.Connect(clientId);
	const QByteArray firstTokenId = fixture.tokenManager.FindByRaw(first.value("access_token").toString().toLatin1())->GetId();

	fixture.now = fixture.now.addSecs(4000);
	const Server::HttpResponse response = fixture.Refresh(clientId, first.value("refresh_token").toString());
	QCOMPARE(response.status, Server::HS_OK);
	const QJsonObject second = ParseJson(response);
	QVERIFY(second.value("refresh_token").toString() != first.value("refresh_token").toString());
	QVERIFY(second.value("access_token").toString() != first.value("access_token").toString());

	const std::shared_ptr<CPersonalAccessToken> secondTokenPtr = fixture.tokenManager.FindByRaw(second.value("access_token").toString().toLatin1());
	QVERIFY(secondTokenPtr);
	QCOMPARE(secondTokenPtr->GetScopes(), fixture.authenticator.permissions);
	QCOMPARE(secondTokenPtr->GetExpiresAt(), fixture.now.addSecs(3600));
	QVERIFY(!fixture.tokenManager.tokens.contains(firstTokenId));
	QCOMPARE(fixture.tokenManager.tokens.size(), 1);
	QCOMPARE(fixture.grants.GetElementIds().size(), 1);

	QCOMPARE(fixture.Refresh(clientId, second.value("refresh_token").toString()).status, Server::HS_OK);
}


void COAuthAuthorizationServerTest::testRefresh_ReusedTokenEndsGrant()
{
	Fixture fixture;
	const QByteArray clientId = fixture.RegisterClient();
	const QJsonObject first = fixture.Connect(clientId);
	const QJsonObject second = ParseJson(fixture.Refresh(clientId, first.value("refresh_token").toString()));

	QCOMPARE(ParseJson(fixture.Refresh(clientId, first.value("refresh_token").toString())).value("error").toString(), QStringLiteral("invalid_grant"));
	QVERIFY(fixture.GetGrant(second.value("refresh_token").toString()).value("revoked").toBool());
	QVERIFY(fixture.tokenManager.FindByRaw(second.value("access_token").toString().toLatin1())->IsRevoked());
	QCOMPARE(ParseJson(fixture.Refresh(clientId, second.value("refresh_token").toString())).value("error").toString(), QStringLiteral("invalid_grant"));

	// A made-up token of the grant does not end it
	const QJsonObject other = fixture.Connect(clientId);
	const QString forged = other.value("refresh_token").toString().section(QLatin1Char('.'), 0, 0) + QStringLiteral(".forged");
	QCOMPARE(fixture.Refresh(clientId, forged).status, Server::HS_BAD_REQUEST);
	QCOMPARE(fixture.Refresh(clientId, other.value("refresh_token").toString()).status, Server::HS_OK);
}


void COAuthAuthorizationServerTest::testRefresh_TokenOfEarlierRotationEndsGrant()
{
	Fixture fixture;
	const QByteArray clientId = fixture.RegisterClient();
	const QJsonObject first = fixture.Connect(clientId);
	const QJsonObject second = ParseJson(fixture.Refresh(clientId, first.value("refresh_token").toString()));
	const QJsonObject third = ParseJson(fixture.Refresh(clientId, second.value("refresh_token").toString()));
	QVERIFY(!third.value("refresh_token").toString().isEmpty());

	// A made-up token of the grant does not end it
	const QString forged = first.value("refresh_token").toString().section(QLatin1Char('.'), 0, 0) + QStringLiteral(".forged");
	QCOMPARE(ParseJson(fixture.Refresh(clientId, forged)).value("error").toString(), QStringLiteral("invalid_grant"));
	QVERIFY(!fixture.GetGrant(third.value("refresh_token").toString()).value("revoked").toBool());

	QCOMPARE(ParseJson(fixture.Refresh(clientId, first.value("refresh_token").toString())).value("error").toString(), QStringLiteral("invalid_grant"));
	QVERIFY(fixture.GetGrant(third.value("refresh_token").toString()).value("revoked").toBool());
	QVERIFY(fixture.tokenManager.FindByRaw(third.value("access_token").toString().toLatin1())->IsRevoked());
	QCOMPARE(ParseJson(fixture.Refresh(clientId, third.value("refresh_token").toString())).value("error").toString(), QStringLiteral("invalid_grant"));
}


void COAuthAuthorizationServerTest::testRefresh_RevokedDuringRotationEndsGrant()
{
	Fixture fixture;
	const QByteArray clientId = fixture.RegisterClient();
	const QJsonObject tokens = fixture.Connect(clientId);
	const QByteArray tokenId = fixture.tokenManager.FindByRaw(tokens.value("access_token").toString().toLatin1())->GetId();

	// The user revokes the token in his profile after the server read it
	fixture.tokenManager.onCreate = [&fixture, tokenId](){
		fixture.tokenManager.tokens[tokenId]->SetRevoked(true);
	};

	QCOMPARE(ParseJson(fixture.Refresh(clientId, tokens.value("refresh_token").toString())).value("error").toString(), QStringLiteral("invalid_grant"));
	QVERIFY(fixture.GetGrant(tokens.value("refresh_token").toString()).value("revoked").toBool());
	QCOMPARE(fixture.tokenManager.tokens.size(), 1);
	QVERIFY(fixture.tokenManager.tokens.value(tokenId)->IsRevoked());
}


void COAuthAuthorizationServerTest::testRefresh_FailedDeletionIssuesNothing()
{
	Fixture fixture;
	const QByteArray clientId = fixture.RegisterClient();
	const QJsonObject tokens = fixture.Connect(clientId);

	fixture.tokenManager.failDelete = true;
	QCOMPARE(fixture.Refresh(clientId, tokens.value("refresh_token").toString()).status, Server::HS_INTERNAL_ERROR);
	QCOMPARE(fixture.tokenManager.tokens.size(), 1);
	QVERIFY(fixture.tokenManager.FindByRaw(tokens.value("access_token").toString().toLatin1()));
	QVERIFY(!fixture.GetGrant(tokens.value("refresh_token").toString()).value("revoked").toBool());

	fixture.tokenManager.failDelete = false;
	const Server::HttpResponse response = fixture.Refresh(clientId, tokens.value("refresh_token").toString());
	QCOMPARE(response.status, Server::HS_OK);
	QCOMPARE(fixture.tokenManager.tokens.size(), 1);
	QVERIFY(fixture.tokenManager.FindByRaw(ParseJson(response).value("access_token").toString().toLatin1()));
}


void COAuthAuthorizationServerTest::testRefresh_RevokedAccessTokenEndsGrant()
{
	Fixture fixture;
	const QByteArray clientId = fixture.RegisterClient();
	const QJsonObject tokens = fixture.Connect(clientId);

	// The user revokes the token in his profile
	fixture.tokenManager.RevokeToken(fixture.tokenManager.FindByRaw(tokens.value("access_token").toString().toLatin1())->GetId());

	QCOMPARE(ParseJson(fixture.Refresh(clientId, tokens.value("refresh_token").toString())).value("error").toString(), QStringLiteral("invalid_grant"));
	QVERIFY(fixture.GetGrant(tokens.value("refresh_token").toString()).value("revoked").toBool());
	QCOMPARE(fixture.tokenManager.tokens.size(), 1);
}


void COAuthAuthorizationServerTest::testRefresh_RemovedAccessTokenRefusedWithoutEnding()
{
	Fixture fixture;
	const QByteArray clientId = fixture.RegisterClient();
	const QJsonObject tokens = fixture.Connect(clientId);

	fixture.tokenManager.tokens.clear();
	QCOMPARE(ParseJson(fixture.Refresh(clientId, tokens.value("refresh_token").toString())).value("error").toString(), QStringLiteral("invalid_grant"));
	QVERIFY(!fixture.GetGrant(tokens.value("refresh_token").toString()).value("revoked").toBool());
	QVERIFY(fixture.tokenManager.tokens.isEmpty());
}


void COAuthAuthorizationServerTest::testRefresh_IdleAndMaximumLifetime()
{
	Fixture fixture;
	Server::Settings settings = fixture.server.GetSettings();
	settings.refreshTokenIdleLifetime = 10 * 24 * 3600;
	settings.refreshTokenMaxLifetime = 25 * 24 * 3600;
	fixture.server.SetSettings(settings);

	const QByteArray clientId = fixture.RegisterClient();
	QString refreshToken = fixture.Connect(clientId).value("refresh_token").toString();

	// Every refresh renews the idle lifetime, up to the maximum lifetime of the grant
	for (int day = 9; day <= 18; day += 9){
		fixture.now = fixture.now.addSecs(9 * 24 * 3600);
		const Server::HttpResponse response = fixture.Refresh(clientId, refreshToken);
		QCOMPARE(response.status, Server::HS_OK);
		refreshToken = ParseJson(response).value("refresh_token").toString();
	}

	QCOMPARE(FromIso(fixture.GetGrant(refreshToken).value("expiresAt")), QDateTime::fromString(QStringLiteral("2026-12-23T12:00:00Z"), Qt::ISODate));

	fixture.now = fixture.now.addSecs(7 * 24 * 3600 + 1);
	QCOMPARE(ParseJson(fixture.Refresh(clientId, refreshToken)).value("error").toString(), QStringLiteral("invalid_grant"));

	// Idle: no refresh for longer than the idle lifetime
	fixture.now = QDateTime::fromString(QStringLiteral("2027-02-01T12:00:00Z"), Qt::ISODate);
	const QString idleToken = fixture.Connect(clientId).value("refresh_token").toString();
	fixture.now = fixture.now.addSecs(10 * 24 * 3600 + 1);
	QCOMPARE(ParseJson(fixture.Refresh(clientId, idleToken)).value("error").toString(), QStringLiteral("invalid_grant"));
}


void COAuthAuthorizationServerTest::testRefresh_RotationLimitEndsGrant()
{
	Fixture fixture;
	const QByteArray clientId = fixture.RegisterClient();
	const QJsonObject tokens = fixture.Connect(clientId);
	QJsonObject grant = fixture.GetGrant(tokens.value("refresh_token").toString());
	QJsonArray usedRefreshHashes;
	for (int index = 0; index < Server::MAX_REFRESH_TOKEN_ROTATIONS; ++index){
		usedRefreshHashes.append(QString::number(index));
	}
	grant["usedRefreshHashes"] = usedRefreshHashes;
	QVERIFY(fixture.grants.Write(grant.value("grantId").toString().toUtf8(), grant));

	const Server::HttpResponse response = fixture.Refresh(clientId, tokens.value("refresh_token").toString());
	QCOMPARE(ParseJson(response).value("error").toString(), QStringLiteral("invalid_grant"));
	QVERIFY(fixture.GetGrant(tokens.value("refresh_token").toString()).value("revoked").toBool());
	QVERIFY(fixture.tokenManager.FindByRaw(tokens.value("access_token").toString().toLatin1())->IsRevoked());
}


void COAuthAuthorizationServerTest::testRefresh_OtherClientRefused()
{
	Fixture fixture;
	const QByteArray clientId = fixture.RegisterClient();
	const QByteArray otherClientId = fixture.RegisterClient();
	const QJsonObject tokens = fixture.Connect(clientId);

	QCOMPARE(ParseJson(fixture.Refresh(otherClientId, tokens.value("refresh_token").toString())).value("error").toString(), QStringLiteral("invalid_grant"));
	QVERIFY(!fixture.GetGrant(tokens.value("refresh_token").toString()).value("revoked").toBool());
	QCOMPARE(fixture.Refresh(clientId, tokens.value("refresh_token").toString()).status, Server::HS_OK);
}


void COAuthAuthorizationServerTest::testMalformedRecordIdsAreNotLookedUp()
{
	Fixture fixture;
	const QByteArray invalidId = QByteArrayLiteral("x' OR '1'='1");
	const int clientReads = fixture.clients.getObjectDataCalls;
	const Server::HttpResponse invalidClientResponse = fixture.Token({{"grant_type", "authorization_code"}, {"client_id", QString::fromUtf8(invalidId)}});
	QCOMPARE(invalidClientResponse.status, Server::HS_UNAUTHORIZED);
	QCOMPARE(fixture.clients.getObjectDataCalls, clientReads);

	const QByteArray clientId = fixture.RegisterClient();
	const int grantReads = fixture.grants.getObjectDataCalls;
	const QString malformedRefreshToken = QStringLiteral("imt_ort_%1.secret").arg(QString::fromUtf8(invalidId));
	QCOMPARE(fixture.Refresh(clientId, malformedRefreshToken).status, Server::HS_BAD_REQUEST);
	QCOMPARE(fixture.grants.getObjectDataCalls, grantReads);
}


void COAuthAuthorizationServerTest::testClientAuthentication()
{
	Fixture fixture;

	QJsonObject metadata;
	metadata["redirect_uris"] = QJsonArray{s_claudeRedirect};
	metadata["token_endpoint_auth_method"] = QStringLiteral("client_secret_post");
	const QJsonObject postClient = ParseJson(fixture.Register(metadata));
	metadata["token_endpoint_auth_method"] = QStringLiteral("client_secret_basic");
	const QJsonObject basicClient = ParseJson(fixture.Register(metadata));
	const QByteArray publicClientId = fixture.RegisterClient();

	const QString postId = postClient.value("client_id").toString();
	const QString postSecret = postClient.value("client_secret").toString();
	const QString basicId = basicClient.value("client_id").toString();
	const QString basicSecret = basicClient.value("client_secret").toString();

	auto exchange = [&fixture](const QString& clientId, const QList<QPair<QString, QString>>& extra, const QByteArray& basic = QByteArray())
	{
		QList<QPair<QString, QString>> items = {{"grant_type", "authorization_code"}, {"code", QString::fromLatin1(fixture.GetCode(clientId.toUtf8()))}, {"redirect_uri", s_claudeRedirect}, {"code_verifier", QString::fromLatin1(s_verifier)}};
		items.append(extra);

		return fixture.Token(items, basic);
	};

	QCOMPARE(exchange(postId, {{"client_id", postId}}).status, Server::HS_UNAUTHORIZED);
	QCOMPARE(exchange(postId, {{"client_id", postId}, {"client_secret", "imt_ocs_wrong"}}).status, Server::HS_UNAUTHORIZED);
	QCOMPARE(exchange(postId, {}, (postId + ":" + postSecret).toUtf8()).status, Server::HS_UNAUTHORIZED);
	QCOMPARE(exchange(postId, {{"client_id", postId}, {"client_secret", postSecret}}).status, Server::HS_OK);

	const Server::HttpResponse wrongBasic = exchange(basicId, {}, (basicId + ":wrong").toUtf8());
	QCOMPARE(wrongBasic.status, Server::HS_UNAUTHORIZED);
	QVERIFY(wrongBasic.headers.contains("www-authenticate"));
	QCOMPARE(exchange(basicId, {{"client_id", basicId}, {"client_secret", basicSecret}}).status, Server::HS_UNAUTHORIZED);
	QCOMPARE(exchange(basicId, {}, (basicId + ":" + basicSecret).toUtf8()).status, Server::HS_OK);

	// A public client that sends a secret is not the registered one
	QCOMPARE(exchange(QString::fromUtf8(publicClientId), {{"client_id", QString::fromUtf8(publicClientId)}, {"client_secret", "anything"}}).status, Server::HS_UNAUTHORIZED);
	QCOMPARE(exchange(QString::fromUtf8(publicClientId), {}).status, Server::HS_UNAUTHORIZED);
}


void COAuthAuthorizationServerTest::testRevoke()
{
	Fixture fixture;
	const QByteArray clientId = fixture.RegisterClient();
	const QByteArray otherClientId = fixture.RegisterClient();

	auto revoke = [&fixture](const QByteArray& clientId, const QString& token)
	{
		Server::HttpRequest request;
		request.method = "POST";
		request.body = CreateForm({{"client_id", QString::fromUtf8(clientId)}, {"token", token}});

		return fixture.server.HandleRevoke(request);
	};

	// Refresh token
	const QJsonObject first = fixture.Connect(clientId);
	QCOMPARE(revoke(otherClientId, first.value("refresh_token").toString()).status, Server::HS_OK);
	QVERIFY(!fixture.GetGrant(first.value("refresh_token").toString()).value("revoked").toBool());
	QCOMPARE(revoke(clientId, first.value("refresh_token").toString()).status, Server::HS_OK);
	QVERIFY(fixture.GetGrant(first.value("refresh_token").toString()).value("revoked").toBool());
	QVERIFY(fixture.tokenManager.FindByRaw(first.value("access_token").toString().toLatin1())->IsRevoked());

	// Access token
	const QJsonObject second = fixture.Connect(clientId);
	QCOMPARE(revoke(otherClientId, second.value("access_token").toString()).status, Server::HS_OK);
	QVERIFY(!fixture.tokenManager.FindByRaw(second.value("access_token").toString().toLatin1())->IsRevoked());
	QCOMPARE(revoke(clientId, second.value("access_token").toString()).status, Server::HS_OK);
	QVERIFY(fixture.tokenManager.FindByRaw(second.value("access_token").toString().toLatin1())->IsRevoked());
	QCOMPARE(fixture.Refresh(clientId, second.value("refresh_token").toString()).status, Server::HS_BAD_REQUEST);

	// A token that cannot be revoked leaves the grant to revoke again
	const QJsonObject third = fixture.Connect(clientId);
	fixture.tokenManager.failRevoke = true;
	fixture.tokenManager.failDelete = true;
	QCOMPARE(revoke(clientId, third.value("refresh_token").toString()).status, Server::HS_INTERNAL_ERROR);
	QVERIFY(!fixture.GetGrant(third.value("refresh_token").toString()).value("revoked").toBool());
	QVERIFY(!fixture.tokenManager.FindByRaw(third.value("access_token").toString().toLatin1())->IsRevoked());
	fixture.tokenManager.failRevoke = false;
	fixture.tokenManager.failDelete = false;
	QCOMPARE(revoke(clientId, third.value("refresh_token").toString()).status, Server::HS_OK);
	QVERIFY(fixture.GetGrant(third.value("refresh_token").toString()).value("revoked").toBool());
	QVERIFY(fixture.tokenManager.FindByRaw(third.value("access_token").toString().toLatin1())->IsRevoked());

	// Unknown tokens are answered like revoked ones
	QCOMPARE(revoke(clientId, QStringLiteral("imt_ort_unknown.x")).status, Server::HS_OK);
	QCOMPARE(revoke(clientId, QStringLiteral("garbage")).status, Server::HS_OK);
	QCOMPARE(revoke("unknown-client", QStringLiteral("garbage")).status, Server::HS_UNAUTHORIZED);
}


void COAuthAuthorizationServerTest::testFailedWrite_DeletesIssuedToken()
{
	Fixture fixture;
	const QByteArray clientId = fixture.RegisterClient();
	const QByteArray code = fixture.GetCode(clientId);

	fixture.grants.failWrites = true;
	QCOMPARE(fixture.ExchangeCode(clientId, code).status, Server::HS_INTERNAL_ERROR);
	QVERIFY(fixture.tokenManager.tokens.isEmpty());

	// The token manager refuses: no grant
	fixture.grants.failWrites = false;
	fixture.tokenManager.failCreate = true;
	QCOMPARE(fixture.ExchangeCode(clientId, fixture.GetCode(clientId)).status, Server::HS_INTERNAL_ERROR);
	QCOMPARE(fixture.grants.GetElementIds().size(), 0);

	// A rotation that cannot be stored issues nothing; its previous token has ended, so the grant fails closed
	fixture.tokenManager.failCreate = false;
	const QJsonObject tokens = fixture.Connect(clientId);
	fixture.grants.failWrites = true;
	QCOMPARE(fixture.Refresh(clientId, tokens.value("refresh_token").toString()).status, Server::HS_INTERNAL_ERROR);
	QVERIFY(fixture.tokenManager.tokens.isEmpty());
	fixture.grants.failWrites = false;
	QCOMPARE(ParseJson(fixture.Refresh(clientId, tokens.value("refresh_token").toString())).value("error").toString(), QStringLiteral("invalid_grant"));
	QVERIFY(fixture.tokenManager.tokens.isEmpty());

	// No registration without storage
	fixture.clients.failWrites = true;
	QJsonObject metadata;
	metadata["redirect_uris"] = QJsonArray{s_claudeRedirect};
	QCOMPARE(fixture.Register(metadata).status, Server::HS_INTERNAL_ERROR);
}


void COAuthAuthorizationServerTest::testParseForm()
{
	const QMap<QByteArray, QByteArray> form = Server::ParseForm("a=1+2&b=%2B&redirect_uri=https%3A%2F%2Fclaude.ai%2Fcb&dup=1&dup=2");
	QCOMPARE(form.value("a"), QByteArray("1 2"));
	QCOMPARE(form.value("b"), QByteArray("+"));
	QCOMPARE(form.value("redirect_uri"), QByteArray("https://claude.ai/cb"));
	QCOMPARE(form.value("dup"), QByteArray());

	QCOMPARE(Server::NormalizeResourceUrl("HTTPS://Example.COM/ProLife/mcp/"), QStringLiteral("https://example.com/ProLife/mcp"));
	QCOMPARE(Server::NormalizeResourceUrl("https://example.com/mcp?product=Alpha"), QStringLiteral("https://example.com/mcp?product=Alpha"));
	QCOMPARE(Server::NormalizeResourceUrl("https://example.com/mcp#x"), QString());
	QCOMPARE(Server::CreateCodeChallenge("dBjftJeZ4CVP-mB92K27uhbUJU1p1r_wW1gFWFOEjXk"), QByteArray("E9Melhoa2OwvFrEMTJguCHaoeK1t8URWbuGJSstw-cM"));
}


void COAuthAuthorizationServerTest::testResource_QueriesBindProduct()
{
	Fixture fixture;
	Server::Settings settings = fixture.server.GetSettings();
	settings.resourceProducts.insert(QStringLiteral("https://auth.example.com/shared/mcp?product=Alpha"), "Alpha");
	settings.resourceProducts.insert(QStringLiteral("https://auth.example.com/shared/mcp?product=Beta"), "Beta");
	fixture.server.SetSettings(settings);

	const QString alpha = QStringLiteral("https://auth.example.com/shared/mcp?product=Alpha");
	const QString beta = QStringLiteral("https://auth.example.com/shared/mcp?product=Beta");
	QCOMPARE(fixture.server.FindResourceProduct(alpha), QByteArray("Alpha"));
	QCOMPARE(fixture.server.FindResourceProduct(beta), QByteArray("Beta"));
	QCOMPARE(fixture.server.FindResourceProduct(QStringLiteral("https://auth.example.com/shared/mcp?product=Other")), QByteArray());

	const QByteArray clientId = fixture.RegisterClient();
	const QByteArray code = fixture.GetCode(clientId, alpha.toUtf8());
	QList<QPair<QString, QString>> exchangeParams = {
		{"grant_type", "authorization_code"},
		{"client_id", QString::fromUtf8(clientId)},
		{"code", QString::fromLatin1(code)},
		{"redirect_uri", s_claudeRedirect},
		{"code_verifier", QString::fromLatin1(s_verifier)},
		{"resource", beta}
	};
	QCOMPARE(ParseJson(fixture.Token(exchangeParams)).value("error").toString(), QStringLiteral("invalid_target"));

	const QByteArray refreshCode = fixture.GetCode(clientId, alpha.toUtf8());
	exchangeParams[2].second = QString::fromLatin1(refreshCode);
	exchangeParams[5].second = alpha;
	const QJsonObject tokens = ParseJson(fixture.Token(exchangeParams));
	QVERIFY(!tokens.value("refresh_token").toString().isEmpty());

	QList<QPair<QString, QString>> refreshParams = {
		{"grant_type", "refresh_token"},
		{"client_id", QString::fromUtf8(clientId)},
		{"refresh_token", tokens.value("refresh_token").toString()},
		{"resource", beta}
	};
	QCOMPARE(ParseJson(fixture.Token(refreshParams)).value("error").toString(), QStringLiteral("invalid_target"));
	refreshParams[3].second = alpha;
	QCOMPARE(fixture.Token(refreshParams).status, Server::HS_OK);
}



void COAuthAuthorizationServerTest::testOrganization_UserChoosesWhereTokensWork()
{
	Fixture fixture;
	IOAuthUserAuthenticator::Organization alpha;
	alpha.tenantId = "tenant-alpha";
	alpha.name = QStringLiteral("Alpha & Co");
	alpha.permissions = {"/Orders/View"};
	IOAuthUserAuthenticator::Organization empty;
	empty.tenantId = "tenant-empty";
	empty.name = QStringLiteral("Empty");
	fixture.authenticator.organizations = {alpha, empty};

	const QByteArray clientId = fixture.RegisterClient();
	const QByteArray requestId = FindRequestId(fixture.Authorize(clientId));

	// Signed in: the user chooses where the access works; an organization without permissions is not offered
	const Server::HttpResponse page = fixture.SubmitForm(requestId);
	QCOMPARE(page.status, Server::HS_OK);
	QVERIFY(page.body.contains("Choose the organization"));
	QVERIFY(page.body.contains("value=\"-\""));
	QVERIFY(page.body.contains("value=\"tenant-alpha\""));
	QVERIFY(page.body.contains("Alpha &amp; Co"));
	QVERIFY(!page.body.contains("tenant-empty"));
	QVERIFY(!page.body.contains("checked"));
	QCOMPARE(FindRequestId(page), requestId);
	QCOMPARE(fixture.authenticator.callCount, 1);

	// No choice, or one that was not offered, gives no code
	for (const QByteArray& choice : {QByteArray(), QByteArray("tenant-empty"), QByteArray("tenant-other")}){
		const Server::HttpResponse again = fixture.ChooseOrganization(requestId, choice);
		QCOMPARE(again.status, Server::HS_OK);
		QVERIFY(again.headers.value("location").isEmpty());
		QVERIFY(again.body.contains("Choose the organization the access works in."));
	}

	// The choice ends the sign-in without asking for the credentials again
	const Server::HttpResponse redirect = fixture.ChooseOrganization(requestId, "tenant-alpha");
	QCOMPARE(redirect.status, Server::HS_FOUND);
	const QByteArray code = GetRedirectQuery(redirect).queryItemValue("code").toLatin1();
	QCOMPARE(code.size(), 43);
	QCOMPARE(fixture.authenticator.callCount, 1);
	QCOMPARE(fixture.ChooseOrganization(requestId, "tenant-alpha").status, Server::HS_BAD_REQUEST);

	const QJsonObject tokens = ParseJson(fixture.ExchangeCode(clientId, code));
	const std::shared_ptr<CPersonalAccessToken> tokenPtr = fixture.tokenManager.FindByRaw(tokens.value("access_token").toString().toLatin1());
	QVERIFY(tokenPtr);
	QCOMPARE(tokenPtr->GetTenantId(), QByteArray("tenant-alpha"));
	QCOMPARE(tokenPtr->GetScopes(), alpha.permissions);
	QCOMPARE(tokenPtr->GetName(), QStringLiteral("OAuth: Claude (Alpha & Co)"));
	const QJsonObject grant = fixture.GetGrant(tokens.value("refresh_token").toString());
	QCOMPARE(grant.value("tenantId").toString(), QStringLiteral("tenant-alpha"));

	// A refresh keeps the organization
	fixture.now = fixture.now.addSecs(4000);
	const QJsonObject refreshed = ParseJson(fixture.Refresh(clientId, tokens.value("refresh_token").toString()));
	const std::shared_ptr<CPersonalAccessToken> refreshedPtr = fixture.tokenManager.FindByRaw(refreshed.value("access_token").toString().toLatin1());
	QVERIFY(refreshedPtr);
	QCOMPARE(refreshedPtr->GetTenantId(), QByteArray("tenant-alpha"));
	QCOMPARE(refreshedPtr->GetScopes(), alpha.permissions);
}


void COAuthAuthorizationServerTest::testOrganization_OutsideOfAnyAndSingleChoice()
{
	// The choice outside of any organization gives a token without one
	{
		Fixture fixture;
		IOAuthUserAuthenticator::Organization alpha;
		alpha.tenantId = "tenant-alpha";
		alpha.name = QStringLiteral("Alpha");
		alpha.permissions = {"/Orders/View"};
		fixture.authenticator.organizations = {alpha};

		const QByteArray clientId = fixture.RegisterClient();
		const QByteArray requestId = FindRequestId(fixture.Authorize(clientId));
		QCOMPARE(fixture.SubmitForm(requestId).status, Server::HS_OK);
		const QByteArray code = GetRedirectQuery(fixture.ChooseOrganization(requestId, "-")).queryItemValue("code").toLatin1();
		const QJsonObject tokens = ParseJson(fixture.ExchangeCode(clientId, code));
		const std::shared_ptr<CPersonalAccessToken> tokenPtr = fixture.tokenManager.FindByRaw(tokens.value("access_token").toString().toLatin1());
		QVERIFY(tokenPtr);
		QVERIFY(tokenPtr->GetTenantId().isEmpty());
		QCOMPARE(tokenPtr->GetScopes(), fixture.authenticator.permissions);
		QCOMPARE(tokenPtr->GetName(), QStringLiteral("OAuth: Claude"));
	}

	// A single place with permissions needs no choice
	{
		Fixture fixture;
		fixture.authenticator.permissions.clear();
		IOAuthUserAuthenticator::Organization alpha;
		alpha.tenantId = "tenant-alpha";
		alpha.name = QStringLiteral("Alpha");
		alpha.permissions = {"/Orders/View"};
		fixture.authenticator.organizations = {alpha};

		const QByteArray clientId = fixture.RegisterClient();
		const QJsonObject tokens = fixture.Connect(clientId);
		const std::shared_ptr<CPersonalAccessToken> tokenPtr = fixture.tokenManager.FindByRaw(tokens.value("access_token").toString().toLatin1());
		QVERIFY(tokenPtr);
		QCOMPARE(tokenPtr->GetTenantId(), QByteArray("tenant-alpha"));
	}

	// Deny on the choice ends the request
	{
		Fixture fixture;
		IOAuthUserAuthenticator::Organization alpha;
		alpha.tenantId = "tenant-alpha";
		alpha.permissions = {"/Orders/View"};
		fixture.authenticator.organizations = {alpha};

		const QByteArray clientId = fixture.RegisterClient();
		const QByteArray requestId = FindRequestId(fixture.Authorize(clientId));
		QCOMPARE(fixture.SubmitForm(requestId).status, Server::HS_OK);
		const Server::HttpResponse denied = fixture.ChooseOrganization(requestId, "tenant-alpha", QStringLiteral("deny"));
		QCOMPARE(GetRedirectQuery(denied).queryItemValue("error"), QStringLiteral("access_denied"));
		QCOMPARE(fixture.ChooseOrganization(requestId, "tenant-alpha").status, Server::HS_BAD_REQUEST);
	}
}


void COAuthAuthorizationServerTest::testOrganization_RefreshRefusesTokenOfAnotherOrganization()
{
	Fixture fixture;
	IOAuthUserAuthenticator::Organization alpha;
	alpha.tenantId = "tenant-alpha";
	alpha.permissions = {"/Orders/View"};
	fixture.authenticator.permissions.clear();
	fixture.authenticator.organizations = {alpha};

	const QByteArray clientId = fixture.RegisterClient();
	const QJsonObject tokens = fixture.Connect(clientId);
	const std::shared_ptr<CPersonalAccessToken> tokenPtr = fixture.tokenManager.FindByRaw(tokens.value("access_token").toString().toLatin1());
	QVERIFY(tokenPtr);

	// The grant names another organization than its token: nothing is issued
	QJsonObject grant = fixture.GetGrant(tokens.value("refresh_token").toString());
	grant["tenantId"] = QStringLiteral("tenant-beta");
	QVERIFY(fixture.grants.Write(grant.value("grantId").toString().toUtf8(), grant));

	const int tokenCount = fixture.tokenManager.tokens.size();
	const Server::HttpResponse response = fixture.Refresh(clientId, tokens.value("refresh_token").toString());
	QCOMPARE(ParseJson(response).value("error").toString(), QStringLiteral("invalid_grant"));
	QCOMPARE(fixture.tokenManager.tokens.size(), tokenCount);
}

void COAuthAuthorizationServerTest::testOpenIdConnect_IdTokenAndUserInfo()
{
	Fixture fixture;
	fixture.EnableOpenIdConnect();
	QVERIFY(fixture.server.IsOpenIdConnectEnabled());

	const QJsonObject metadata = ParseJson(fixture.server.HandleMetadata());
	QCOMPARE(metadata.value("jwks_uri").toString(), QStringLiteral("https://auth.example.com/Puma/oauth/jwks"));
	QCOMPARE(metadata.value("userinfo_endpoint").toString(), QStringLiteral("https://auth.example.com/Puma/oauth/userinfo"));
	QCOMPARE(metadata.value("id_token_signing_alg_values_supported").toArray(), QJsonArray{QStringLiteral("RS256")});
	QVERIFY(metadata.value("scopes_supported").toArray().contains(QStringLiteral("openid")));

	const QByteArray clientId = fixture.RegisterClient();
	fixture.now = fixture.now.addSecs(30);
	const Server::HttpResponse redirect = fixture.SubmitForm(FindRequestId(fixture.AuthorizeOpenId(clientId, "openid profile email", "nonce-1")));
	const QByteArray code = GetRedirectQuery(redirect).queryItemValue("code").toLatin1();
	QVERIFY(!code.isEmpty());

	const QJsonObject tokens = ParseJson(fixture.ExchangeCode(clientId, code));
	const QByteArray idToken = tokens.value("id_token").toString().toLatin1();
	QVERIFY(!idToken.isEmpty());
	QCOMPARE(tokens.value("scope").toString(), QStringLiteral("openid profile email"));

	// The client checks the token with the keys of the server
	const Server::HttpResponse jwksResponse = fixture.server.HandleJwks();
	QCOMPARE(jwksResponse.status, Server::HS_OK);
	const QJsonArray keys = ParseJson(jwksResponse).value("keys").toArray();
	QCOMPARE(keys.size(), 1);
	QVERIFY(!keys.first().toObject().contains("d"));

	imtcrypt::CJsonWebSignature::Token token;
	QVERIFY(imtcrypt::CJsonWebSignature::Parse(idToken, token));
	QString errorMessage;
	QVERIFY2(imtcrypt::CJsonWebSignature::Verify(token, keys, &errorMessage), qPrintable(errorMessage));
	QCOMPARE(token.header.value("kid"), keys.first().toObject().value("kid"));
	QCOMPARE(token.payload.value("iss").toString(), QStringLiteral("https://auth.example.com"));
	QCOMPARE(token.payload.value("aud").toString().toUtf8(), clientId);
	QCOMPARE(token.payload.value("sub").toString(), QStringLiteral("user-alice"));
	QCOMPARE(token.payload.value("nonce").toString(), QStringLiteral("nonce-1"));
	QCOMPARE(qint64(token.payload.value("iat").toDouble()), fixture.now.toSecsSinceEpoch());
	QCOMPARE(qint64(token.payload.value("exp").toDouble()), fixture.now.toSecsSinceEpoch() + 600);
	QCOMPARE(qint64(token.payload.value("auth_time").toDouble()), fixture.now.toSecsSinceEpoch());
	QCOMPARE(token.payload.value("name").toString(), QStringLiteral("Alice Example"));
	QCOMPARE(token.payload.value("preferred_username").toString(), QStringLiteral("alice"));
	QCOMPARE(token.payload.value("email").toString(), QStringLiteral("alice@example.com"));

	Server::HttpResponse userInfo = fixture.UserInfo(tokens.value("access_token").toString());
	QCOMPARE(userInfo.status, Server::HS_OK);
	QJsonObject claims = ParseJson(userInfo);
	QCOMPARE(claims.value("sub").toString(), QStringLiteral("user-alice"));
	QCOMPARE(claims.value("email").toString(), QStringLiteral("alice@example.com"));
	QCOMPARE(claims.value("name").toString(), QStringLiteral("Alice Example"));

	// After a rotation only the new access token gives the claims
	const QJsonObject refreshed = ParseJson(fixture.Refresh(clientId, tokens.value("refresh_token").toString()));
	QVERIFY(!refreshed.value("access_token").toString().isEmpty());
	userInfo = fixture.UserInfo(tokens.value("access_token").toString());
	QCOMPARE(userInfo.status, Server::HS_UNAUTHORIZED);
	QVERIFY(userInfo.headers.value("www-authenticate").contains("invalid_token"));
	QCOMPARE(fixture.UserInfo(refreshed.value("access_token").toString()).status, Server::HS_OK);

	// A personal access token the user created himself has no claims
	const IPersonalAccessTokenManager::TokenCreationResult ownToken = fixture.tokenManager.CreateToken("user-alice", "Puma", "Script", "Created by the user", {}, fixture.now.addDays(1));
	QCOMPARE(fixture.UserInfo(QString::fromLatin1(ownToken.rawToken)).status, Server::HS_UNAUTHORIZED);
	QCOMPARE(fixture.UserInfo(QStringLiteral("imt_pat_unknown")).status, Server::HS_UNAUTHORIZED);

	// Nor one whose description, chosen by the user, names the grant: only the access token of the grant counts
	const QJsonObject grant = fixture.GetGrant(refreshed.value("refresh_token").toString());
	QVERIFY(!grant.value("grantId").toString().isEmpty());
	const IPersonalAccessTokenManager::TokenCreationResult namedToken = fixture.tokenManager.CreateToken("user-alice", "Puma", "Script", QStringLiteral("OAuth grant ") + grant.value("grantId").toString(), {}, fixture.now.addDays(1));
	QCOMPARE(fixture.UserInfo(QString::fromLatin1(namedToken.rawToken)).status, Server::HS_UNAUTHORIZED);

	Server::HttpRequest noToken;
	noToken.method = "GET";
	QCOMPARE(fixture.server.HandleUserInfo(noToken).status, Server::HS_UNAUTHORIZED);
}


void COAuthAuthorizationServerTest::testOpenIdConnect_ScopesAndRequestChecks()
{
	Fixture fixture;
	fixture.EnableOpenIdConnect();
	const QByteArray clientId = fixture.RegisterClient();

	// Without profile and email the token names only the user
	QByteArray code = GetRedirectQuery(fixture.SubmitForm(FindRequestId(fixture.AuthorizeOpenId(clientId, "openid")))).queryItemValue("code").toLatin1();
	QJsonObject tokens = ParseJson(fixture.ExchangeCode(clientId, code));
	imtcrypt::CJsonWebSignature::Token token;
	QVERIFY(imtcrypt::CJsonWebSignature::Parse(tokens.value("id_token").toString().toLatin1(), token));
	QCOMPARE(token.payload.value("sub").toString(), QStringLiteral("user-alice"));
	QVERIFY(!token.payload.contains("email"));
	QVERIFY(!token.payload.contains("name"));
	QVERIFY(!token.payload.contains("nonce"));
	QVERIFY(!ParseJson(fixture.UserInfo(tokens.value("access_token").toString())).contains("email"));

	// Without openid: an OAuth grant as before, no ID token and no claims
	code = GetRedirectQuery(fixture.SubmitForm(FindRequestId(fixture.AuthorizeOpenId(clientId, "email")))).queryItemValue("code").toLatin1();
	tokens = ParseJson(fixture.ExchangeCode(clientId, code));
	QVERIFY(!tokens.value("access_token").toString().isEmpty());
	QVERIFY(!tokens.contains("id_token"));
	const Server::HttpResponse userInfo = fixture.UserInfo(tokens.value("access_token").toString());
	QCOMPARE(userInfo.status, Server::HS_FORBIDDEN);
	QCOMPARE(ParseJson(userInfo).value("error").toString(), QStringLiteral("insufficient_scope"));

	// The page always asks the user
	QCOMPARE(GetRedirectQuery(fixture.AuthorizeOpenId(clientId, "openid", QByteArray(), "none")).queryItemValue("error"), QStringLiteral("login_required"));
	QCOMPARE(GetRedirectQuery(fixture.AuthorizeOpenId(clientId, "openid", QByteArray(513, 'n'))).queryItemValue("error"), QStringLiteral("invalid_request"));
	QCOMPARE(fixture.AuthorizeOpenId(clientId, "openid", QByteArray(512, 'n'), "login consent").status, Server::HS_OK);
}


void COAuthAuthorizationServerTest::testOpenIdConnect_OffWithoutSigningKey()
{
	Fixture fixture;
	QVERIFY(!fixture.server.IsOpenIdConnectEnabled());

	const QJsonObject metadata = ParseJson(fixture.server.HandleMetadata());
	QVERIFY(!metadata.contains("jwks_uri"));
	QVERIFY(!metadata.contains("userinfo_endpoint"));
	QCOMPARE(fixture.server.HandleJwks().status, Server::HS_NOT_FOUND);

	const QByteArray clientId = fixture.RegisterClient();
	const QByteArray code = GetRedirectQuery(fixture.SubmitForm(FindRequestId(fixture.AuthorizeOpenId(clientId, "openid email")))).queryItemValue("code").toLatin1();
	const QJsonObject tokens = ParseJson(fixture.ExchangeCode(clientId, code));
	QVERIFY(!tokens.value("access_token").toString().isEmpty());
	QVERIFY(!tokens.contains("id_token"));
	QCOMPARE(fixture.UserInfo(tokens.value("access_token").toString()).status, Server::HS_NOT_FOUND);

	// A key that cannot sign leaves OpenID Connect off
	Server::Settings settings = fixture.server.GetSettings();
	settings.idTokenSigningKey = "not a key";
	fixture.server.SetSettings(settings);
	QVERIFY(!fixture.server.IsOpenIdConnectEnabled());
}


void COAuthAuthorizationServerTest::testExternalSignIn_ProviderButtonsAndFlow()
{
	Fixture fixture;
	const QByteArray clientId = fixture.RegisterClient();

	// Without providers the page is unchanged
	Server::HttpResponse page = fixture.Authorize(clientId);
	QVERIFY(!page.body.contains("name=\"provider\""));

	IOAuthUserAuthenticator::ExternalProvider corp;
	corp.id = "corp";
	corp.name = QStringLiteral("Corp <SSO>");
	fixture.authenticator.externalProviders.append(corp);

	page = fixture.Authorize(clientId);
	QVERIFY(page.body.contains("name=\"provider\" value=\"corp\""));
	QVERIFY2(page.body.contains("Sign in with Corp &lt;SSO&gt;"), "The name is escaped");
	const QByteArray requestId = FindRequestId(page);

	// A provider the page does not offer is not started
	Server::HttpResponse response = fixture.PostForm({{"request_id", QString::fromLatin1(requestId)}, {"provider", "other"}});
	QCOMPARE(response.status, Server::HS_OK);
	QCOMPARE(fixture.authenticator.beginCount, 0);

	response = fixture.PostForm({{"request_id", QString::fromLatin1(requestId)}, {"provider", "corp"}, {"accept_notice", "1"}});
	QCOMPARE(response.status, Server::HS_OK);
	QCOMPARE(fixture.authenticator.lastBegunProviderId, QByteArray("corp"));
	QCOMPARE(fixture.authenticator.lastProductId, QByteArray("Puma"));
	QVERIFY(fixture.authenticator.lastNoticeAccepted);
	// The provider opens in a new window from a link; the login ID stays on the server
	QVERIFY(response.body.contains("href=\"https://idp.example.com/authorize?state=s1\" target=\"_blank\" rel=\"noopener noreferrer\""));
	QVERIFY(!response.body.contains("login-1"));
	QVERIFY(response.headers.value("content-security-policy").contains("frame-ancestors 'none'"));

	// The user finished the sign-in at the provider
	fixture.authenticator.externalStatus = IOAuthUserAuthenticator::AS_OK;
	const Server::HttpResponse redirect = fixture.PostForm({{"request_id", QString::fromLatin1(requestId)}, {"action", "OAuthExternalSignIn"}, {"code", ""}});
	QCOMPARE(redirect.status, Server::HS_FOUND);
	QCOMPARE(fixture.authenticator.lastCompletedLoginId, QByteArray("login-1"));
	const QByteArray code = GetRedirectQuery(redirect).queryItemValue("code").toLatin1();
	QVERIFY(!code.isEmpty());

	const QJsonObject tokens = ParseJson(fixture.ExchangeCode(clientId, code));
	QCOMPARE(fixture.tokenManager.FindByRaw(tokens.value("access_token").toString().toLatin1())->GetUserId(), QByteArray("user-alice"));
}


void COAuthAuthorizationServerTest::testExternalSignIn_BrowserCookieIsPassed()
{
	Fixture fixture;
	const QByteArray clientId = fixture.RegisterClient();

	IOAuthUserAuthenticator::ExternalProvider corp;
	corp.id = "corp";
	corp.name = QStringLiteral("Corp");
	fixture.authenticator.externalProviders.append(corp);

	const QByteArray requestId = FindRequestId(fixture.Authorize(clientId));
	QCOMPARE(fixture.PostForm({{"request_id", QString::fromLatin1(requestId)}, {"provider", "corp"}, {"accept_notice", "1"}}).status, Server::HS_OK);

	// The browser key cookie of the request decides who finishes the sign-in (checked by the authenticator)
	Server::HttpResponse response = fixture.PostForm(
				{{"request_id", QString::fromLatin1(requestId)}, {"action", "OAuthExternalSignIn"}},
				"theme=dark; __Host-ImtExternalLogin=browser-key-1; other=2");
	QCOMPARE(response.status, Server::HS_OK);
	QCOMPARE(fixture.authenticator.lastBrowserKey, QByteArray("browser-key-1"));

	// Without the cookie an empty key is passed, which matches no sign-in
	fixture.authenticator.lastBrowserKey = "unset";
	response = fixture.PostForm({{"request_id", QString::fromLatin1(requestId)}, {"action", "OAuthExternalSignIn"}});
	QCOMPARE(response.status, Server::HS_OK);
	QVERIFY(fixture.authenticator.lastBrowserKey.isEmpty());
}


// The request limit counts a sign-in by the name of the action, so a password under another action is not checked
void COAuthAuthorizationServerTest::testSignIn_NeedsItsOwnAction()
{
	Fixture fixture;
	const QByteArray clientId = fixture.RegisterClient();
	const QByteArray requestId = FindRequestId(fixture.Authorize(clientId));

	const Server::HttpResponse page = fixture.SubmitForm(requestId, QStringLiteral("allow"));
	QCOMPARE(page.status, Server::HS_OK);
	QVERIFY(page.body.contains("name=\"password\""));

	// More often than wrong passwords are allowed: nothing was checked, the sign-in is still open
	for (int attempt = 1; attempt <= 6; ++attempt){
		QCOMPARE(fixture.SubmitForm(requestId, QStringLiteral("allow"), QStringLiteral("wrong")).status, Server::HS_OK);
	}

	QCOMPARE(fixture.SubmitForm(requestId).status, Server::HS_FOUND);
}


void COAuthAuthorizationServerTest::testPages_EnterConfirms()
{
	// Enter in a field submits the first submit button of the form: it must not be Deny
	auto firstAction = [](const QByteArray& body){
		const qsizetype buttonIndex = body.indexOf("<button type=\"submit\"");
		if (buttonIndex < 0){
			return QByteArray();
		}

		const qsizetype valueIndex = body.indexOf("value=\"", buttonIndex) + 7;

		return body.mid(valueIndex, body.indexOf('"', valueIndex) - valueIndex);
	};

	Fixture fixture;
	const QByteArray clientId = fixture.RegisterClient();

	IOAuthUserAuthenticator::ExternalProvider corp;
	corp.id = "corp";
	corp.name = QStringLiteral("Corp");
	fixture.authenticator.externalProviders.append(corp);

	const Server::HttpResponse signInPage = fixture.Authorize(clientId);
	QCOMPARE(firstAction(signInPage.body), QByteArray("OAuthSignIn"));
	QVERIFY(signInPage.body.contains("value=\"deny\""));

	const QByteArray requestId = FindRequestId(signInPage);
	const Server::HttpResponse externalPage = fixture.PostForm({{"request_id", QString::fromLatin1(requestId)}, {"provider", "corp"}, {"accept_notice", "1"}});
	QCOMPARE(firstAction(externalPage.body), QByteArray("OAuthExternalSignIn"));
	QVERIFY(externalPage.body.contains("value=\"deny\""));

	// The code entered on the page of the provider sign-in, submitted with Enter, continues
	fixture.authenticator.externalStatus = IOAuthUserAuthenticator::AS_SECOND_FACTOR_REQUIRED;
	const Server::HttpResponse codePage = fixture.PostForm({{"request_id", QString::fromLatin1(requestId)}, {"action", firstAction(externalPage.body)}, {"code", "123456"}});
	QCOMPARE(codePage.status, Server::HS_OK);
	QCOMPARE(fixture.authenticator.lastSecondFactorCode, QStringLiteral("123456"));
	QCOMPARE(firstAction(codePage.body), QByteArray("OAuthExternalSignIn"));
}


void COAuthAuthorizationServerTest::testOpenIdConnect_ShortRsaKeyIsRefused()
{
	// A 1024-bit RSA key, made for the test only
	QByteArray shortKey;
	{
		EVP_PKEY* keyPtr = EVP_RSA_gen(1024);
		QVERIFY(keyPtr != nullptr);
		BIO* bioPtr = BIO_new(BIO_s_mem());
		QVERIFY(PEM_write_bio_PrivateKey(bioPtr, keyPtr, nullptr, nullptr, 0, nullptr, nullptr) > 0);
		char* dataPtr = nullptr;
		const long size = BIO_get_mem_data(bioPtr, &dataPtr);
		shortKey = QByteArray(dataPtr, int(size));
		BIO_free(bioPtr);
		EVP_PKEY_free(keyPtr);
	}

	Fixture fixture;
	Server::Settings settings = fixture.server.GetSettings();
	settings.idTokenSigningKey = shortKey;
	fixture.server.SetSettings(settings);

	// It cannot sign, so OpenID Connect is not offered: the clients would get no ID token at every exchange
	QVERIFY(!fixture.server.IsOpenIdConnectEnabled());
	QVERIFY(!ParseJson(fixture.server.HandleMetadata()).contains("jwks_uri"));

	const QByteArray clientId = fixture.RegisterClient();
	const QByteArray code = GetRedirectQuery(fixture.SubmitForm(FindRequestId(fixture.AuthorizeOpenId(clientId, "openid email")))).queryItemValue("code").toLatin1();
	const Server::HttpResponse tokenResponse = fixture.ExchangeCode(clientId, code);
	QCOMPARE(tokenResponse.status, Server::HS_OK);
	QVERIFY(!ParseJson(tokenResponse).value("access_token").toString().isEmpty());

	// A key of 2048 bits signs
	settings.idTokenSigningKey = imtcrypt::CJsonWebSignature::GenerateRsaPrivateKey(2048);
	fixture.server.SetSettings(settings);
	QVERIFY(fixture.server.IsOpenIdConnectEnabled());
}


void COAuthAuthorizationServerTest::testExternalSignIn_PendingSecondFactorAndRefusal()
{
	Fixture fixture;
	IOAuthUserAuthenticator::ExternalProvider corp;
	corp.id = "corp";
	corp.name = QStringLiteral("Corp");
	fixture.authenticator.externalProviders.append(corp);
	const QByteArray clientId = fixture.RegisterClient();
	const QByteArray requestId = FindRequestId(fixture.Authorize(clientId));

	// Continue before any start: back to the sign-in
	Server::HttpResponse response = fixture.PostForm({{"request_id", QString::fromLatin1(requestId)}, {"action", "OAuthExternalSignIn"}});
	QCOMPARE(response.status, Server::HS_OK);
	QVERIFY(response.body.contains("name=\"password\""));
	QVERIFY(fixture.authenticator.lastCompletedLoginId.isEmpty());

	fixture.PostForm({{"request_id", QString::fromLatin1(requestId)}, {"provider", "corp"}});

	// Not finished at the provider yet: the same page again
	response = fixture.PostForm({{"request_id", QString::fromLatin1(requestId)}, {"action", "OAuthExternalSignIn"}});
	QCOMPARE(response.status, Server::HS_OK);
	QVERIFY(response.body.contains("is not finished yet"));
	QVERIFY(response.body.contains("value=\"OAuthExternalSignIn\""));

	// The second factor goes with the same login
	fixture.authenticator.externalStatus = IOAuthUserAuthenticator::AS_SECOND_FACTOR_REQUIRED;
	response = fixture.PostForm({{"request_id", QString::fromLatin1(requestId)}, {"action", "OAuthExternalSignIn"}});
	QVERIFY(response.body.contains("value=\"OAuthExternalSignIn\""));
	fixture.authenticator.externalStatus = IOAuthUserAuthenticator::AS_OK;
	response = fixture.PostForm({{"request_id", QString::fromLatin1(requestId)}, {"action", "OAuthExternalSignIn"}, {"code", "123456"}});
	QCOMPARE(response.status, Server::HS_FOUND);
	QCOMPARE(fixture.authenticator.lastCompletedLoginId, QByteArray("login-1"));
	QCOMPARE(fixture.authenticator.lastSecondFactorCode, QStringLiteral("123456"));

	// Refused logins count like wrong passwords and end the request after five
	const QByteArray secondRequestId = FindRequestId(fixture.Authorize(clientId));
	fixture.authenticator.externalStatus = IOAuthUserAuthenticator::AS_REFUSED;
	for (int attempt = 1; attempt <= 5; ++attempt){
		fixture.PostForm({{"request_id", QString::fromLatin1(secondRequestId)}, {"provider", "corp"}});
		response = fixture.PostForm({{"request_id", QString::fromLatin1(secondRequestId)}, {"action", "OAuthExternalSignIn"}});
		if (attempt < 5){
			QCOMPARE(response.status, Server::HS_OK);
			QVERIFY(response.body.contains("name=\"password\""));
		}
	}
	QCOMPARE(response.status, Server::HS_FORBIDDEN);

	// A start the provider refuses shows its message
	const QByteArray thirdRequestId = FindRequestId(fixture.Authorize(clientId));
	fixture.authenticator.beginMessage = QStringLiteral("Accept the system use notification to sign in");
	response = fixture.PostForm({{"request_id", QString::fromLatin1(thirdRequestId)}, {"provider", "corp"}});
	QVERIFY(response.body.contains("Accept the system use notification to sign in"));

	// Only web addresses are linked
	fixture.authenticator.beginMessage.clear();
	fixture.authenticator.externalAuthorizationUrl = QStringLiteral("javascript:alert(1)");
	response = fixture.PostForm({{"request_id", QString::fromLatin1(thirdRequestId)}, {"provider", "corp"}});
	QVERIFY(!response.body.contains("javascript:"));
	QVERIFY(response.body.contains("could not be started"));
}


I_ADD_TEST(COAuthAuthorizationServerTest);
