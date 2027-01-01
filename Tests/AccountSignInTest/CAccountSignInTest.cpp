// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "CAccountSignInTest.h"


// STL includes
#include <atomic>

// Qt includes
#include <QtCore/QEventLoop>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QMutex>
#include <QtCore/QRegularExpression>
#include <QtCore/QTranslator>
#include <QtCore/QUrlQuery>
#include <QtNetwork/QNetworkAccessManager>
#include <QtNetwork/QNetworkReply>
#include <QtNetwork/QTcpServer>

// ACF includes
#include <ibase/CApplicationInfoComp.h>
#include <icomp/TSimComponentWrap.h>
#include <iprm/COptionsManager.h>
#include <iprm/CTextParamComp.h>
#include <iqt/ITranslationManager.h>
#include <itest/CStandardTestExecutor.h>

// ImtCore includes
#include <imtauth/CAccountLoginControllerComp.h>
#include <imtauth/COAuthRecord.h>
#include <imtauth/CPersonalAccessTokenManagerComp.h>
#include <imtauth/CUserInfo.h>
#include <imtauthgql/CAccountSignInServletComp.h>
#include <imtauthgql/COAuthServletComp.h>
#include <imtbase/CObjectCollectionComp.h>
#include <imtcom/CServerConnectionInterfaceParamComp.h>
#include <imtgql/CGqlContext.h>
#include <imthttp/CHttpProtocolEngineComp.h>
#include <imthttp/CTcpServerComp.h>
#include <imthttp/IRequestServlet.h>
#include <imthttp/IResponseDispatcher.h>
#include <imthttp/Test/TSimModelComponentPtr.h>
#include <imtrest/CRateLimitedServletComp.h>


namespace
{


const QString s_password = QStringLiteral("Right_Pass_1");
const QString s_code = QStringLiteral("123456");
const QByteArray s_product = QByteArrayLiteral("Prismatik");


int FindFreePort()
{
	QTcpServer server;
	if (!server.listen(QHostAddress::LocalHost, 0)){
		return 0;
	}

	return server.serverPort();
}


class CTestUserCollectionComp: public imtbase::CObjectCollectionComp
{
public:
	typedef imtbase::CObjectCollectionComp BaseClass;

	I_BEGIN_COMPONENT(CTestUserCollectionComp);
	I_END_COMPONENT;

protected:
	// reimplemented (imtbase::CObjectCollectionBase)
	virtual istd::IChangeableUniquePtr CreateObjectInstance(const QByteArray& /*typeId*/) const override
	{
		return istd::IChangeableUniquePtr(new imtauth::CIdentifiableUserInfo);
	}
};


/**
	Sessions "session-<n>" with the tokens "jwt:<session>:<user>". The requests come from the threads of the server.
*/
class CTestSessionControllerComp:
			public icomp::CComponentBase,
			virtual public imtauth::IJwtSessionController
{
public:
	typedef icomp::CComponentBase BaseClass;

	I_BEGIN_COMPONENT(CTestSessionControllerComp);
		I_REGISTER_INTERFACE(imtauth::IJwtSessionController);
	I_END_COMPONENT;

	QByteArrayList GetSessions() const
	{
		QMutexLocker locker(&m_mutex);

		return m_sessions;
	}

	// reimplemented (imtauth::IJwtSessionController)
	virtual bool ValidateSession(const QByteArray& sessionId, bool* isCheckedPtr = nullptr) const override
	{
		if (isCheckedPtr != nullptr){
			*isCheckedPtr = true;
		}

		return GetSessions().contains(sessionId);
	}

	virtual JwtState ValidateJwt(const QByteArray& jwt) const override
	{
		return ValidateSession(GetSessionFromJwt(jwt)) ? JS_OK : JS_EXPIRED;
	}

	virtual bool RefreshToken(const QByteArray& /*refreshToken*/, UserSession& /*outputData*/) const override
	{
		return false;
	}

	virtual bool CreateNewSession(const QByteArray& userId, const QByteArray& /*tenantId*/, UserSession& outputData) const override
	{
		QMutexLocker locker(&m_mutex);
		const QByteArray sessionId = QByteArrayLiteral("session-") + QByteArray::number(++m_sessionCount);
		m_sessions.append(sessionId);
		outputData.userId = userId;
		outputData.accessToken = QByteArrayLiteral("jwt:") + sessionId + ':' + userId;

		return true;
	}

	virtual imtauth::ISessionSharedPtr GetSession(const QByteArray& /*sessionId*/) const override
	{
		return imtauth::ISessionSharedPtr();
	}

	virtual bool RemoveSession(const QByteArray& sessionId) const override
	{
		QMutexLocker locker(&m_mutex);

		return m_sessions.removeAll(sessionId) > 0;
	}

	virtual QByteArray GetUserFromJwt(const QByteArray& jwt) const override
	{
		return jwt.split(':').value(2);
	}

	virtual QByteArray GetTenantFromJwt(const QByteArray& /*jwt*/) const override
	{
		return QByteArray();
	}

	virtual QByteArray GetSessionFromJwt(const QByteArray& jwt) const override
	{
		return jwt.split(':').value(1);
	}

private:
	mutable QMutex m_mutex;
	mutable QByteArrayList m_sessions;
	mutable int m_sessionCount = 0;
};


/**
	The user "bob" has a second factor.
*/
class CTestMfaManagerComp:
			public icomp::CComponentBase,
			virtual public imtauth::IMfaManager
{
public:
	typedef icomp::CComponentBase BaseClass;

	I_BEGIN_COMPONENT(CTestMfaManagerComp);
		I_REGISTER_INTERFACE(imtauth::IMfaManager);
	I_END_COMPONENT;

	// reimplemented (imtauth::IMfaManager)
	virtual Status GetStatus(const QByteArray& /*userObjectId*/, const imtauth::IUserInfo& /*userInfo*/) const override
	{
		return Status();
	}

	virtual bool IsEnrolled(const QByteArray& userObjectId, bool* isReadPtr = nullptr) const override
	{
		if (isReadPtr != nullptr){
			*isReadPtr = true;
		}

		return userObjectId == QByteArrayLiteral("bob");
	}

	virtual bool IsRequired(const imtauth::IUserInfo& /*userInfo*/) const override
	{
		return false;
	}

	virtual bool BeginEnrollment(const QByteArray& /*userObjectId*/, const QString& /*accountName*/, QByteArray& /*secretBase32*/, QString& /*otpAuthUri*/, QString& /*errorMessage*/) override
	{
		return false;
	}

	virtual EnrollmentResult CompleteEnrollment(const QByteArray& /*userObjectId*/, const QByteArray& /*code*/, QByteArrayList& /*recoveryCodes*/, QString& /*errorMessage*/) override
	{
		return ER_FAILED;
	}

	virtual VerificationResult VerifyCode(const QByteArray& /*userObjectId*/, const QByteArray& /*code*/) override
	{
		return VR_NOT_ENROLLED;
	}

	virtual bool RegenerateRecoveryCodes(const QByteArray& /*userObjectId*/, QByteArrayList& /*recoveryCodes*/, QString& /*errorMessage*/) override
	{
		return false;
	}

	virtual bool RemoveEnrollment(const QByteArray& /*userObjectId*/, QString& /*errorMessage*/) override
	{
		return false;
	}
};


/**
	German and Russian; a text is translated to "<language>:<text>".
*/
class CTestTranslationManagerComp:
			public icomp::CComponentBase,
			virtual public iqt::ITranslationManager
{
public:
	typedef icomp::CComponentBase BaseClass;

	I_BEGIN_COMPONENT(CTestTranslationManagerComp);
		I_REGISTER_INTERFACE(iqt::ITranslationManager);
	I_END_COMPONENT;

	CTestTranslationManagerComp()
	{
		m_languages.InsertOption(QStringLiteral("English"), "en_US");
		m_languages.InsertOption(QStringLiteral("Deutsch"), "de_DE");
		m_languages.InsertOption(QStringLiteral("Russian"), "ru_RU");
	}

	// reimplemented (iqt::ITranslationManager)
	virtual const iprm::IOptionsList& GetLanguagesInfo() const override
	{
		return m_languages;
	}

	virtual int GetCurrentLanguageIndex() const override
	{
		return 2;
	}

	virtual const QTranslator* GetLanguageTranslator(int languageIndex) const override
	{
		return (languageIndex == 1) ? &m_german : (languageIndex == 2) ? &m_russian : nullptr;
	}

	virtual const iqt::ITranslationManager* GetSlaveTranslationManager() const override
	{
		return nullptr;
	}

	virtual void SwitchLanguage(int /*languageIndex*/) override
	{
	}

	virtual void SetSystemLanguage() override
	{
	}

private:
	class CTranslator: public QTranslator
	{
	public:
		explicit CTranslator(const QString& prefix)
			:m_prefix(prefix)
		{
		}

		// reimplemented (QTranslator)
		virtual QString translate(const char* /*context*/, const char* sourceText, const char* /*disambiguation*/ = nullptr, int /*n*/ = -1) const override
		{
			return m_prefix + QString::fromUtf8(sourceText);
		}

	private:
		QString m_prefix;
	};

	iprm::COptionsManager m_languages;
	CTranslator m_german = CTranslator(QStringLiteral("de:"));
	CTranslator m_russian = CTranslator(QStringLiteral("ru:"));
};


/**
	One external provider "corp"; with m_isRequired the users of corp.example sign in with it only.
*/
class CTestExternalLoginControllerComp:
			public icomp::CComponentBase,
			virtual public imtauth::IExternalLoginController
{
public:
	typedef icomp::CComponentBase BaseClass;

	I_BEGIN_COMPONENT(CTestExternalLoginControllerComp);
		I_REGISTER_INTERFACE(imtauth::IExternalLoginController);
	I_END_COMPONENT;

	// reimplemented (imtauth::IExternalLoginCallbackHandler)
	virtual bool HandleCallback(
				const QByteArray& /*state*/,
				const QByteArray& /*code*/,
				const QString& /*providerError*/,
				QString& message,
				QByteArray& browserKey) const override
	{
		message = QStringLiteral("corp callback");
		browserKey.clear();

		return true;
	}

	// reimplemented (imtauth::IExternalLoginController)
	virtual Providers GetProviders() const override
	{
		ProviderInfo provider;
		provider.id = QByteArrayLiteral("corp");
		provider.name = QStringLiteral("Corp SSO");

		return {provider};
	}

	virtual bool BeginLogin(
				const QByteArray& providerId,
				const QByteArray& /*productId*/,
				const QByteArray& /*linkUserId*/,
				const QByteArray& /*languageId*/,
				QByteArray& loginId,
				QString& authorizationUrl,
				QString& /*errorMessage*/) const override
	{
		loginId = providerId + "-login";
		authorizationUrl = QStringLiteral("https://corp.example/authorize");

		return providerId == QByteArrayLiteral("corp");
	}

	virtual LoginResult TakeLoginResult(const QByteArray& loginId) const override
	{
		LoginResult result;
		if (loginId == QByteArrayLiteral("corp-login")){
			result.status = LS_SIGNED_IN;
			result.providerId = QByteArrayLiteral("corp");
		}

		return result;
	}

	virtual LinkedAccounts GetLinkedAccounts(const QByteArray& /*userId*/) const override
	{
		return {LinkedAccount()};
	}

	virtual bool UnlinkAccount(const QByteArray& /*userId*/, const QByteArray& /*providerId*/, QString& /*errorMessage*/) const override
	{
		return true;
	}

	virtual ProviderInfo FindProviderForEmail(const QString& email) const override
	{
		return email.endsWith(QStringLiteral("@corp.example")) ? GetProviders().first() : ProviderInfo();
	}

	virtual ProviderInfo GetRequiredProviderForEmail(const QString& email) const override
	{
		return m_isRequired ? FindProviderForEmail(email) : ProviderInfo();
	}

	virtual bool ReturnLoginResult(const QByteArray& loginId, const LoginResult& /*result*/) const override
	{
		return loginId == QByteArrayLiteral("corp-login");
	}

	virtual bool RegisterSession(const QByteArray& sessionId, const LoginResult& /*result*/, const QDateTime& /*expiresAt*/) const override
	{
		m_registeredSessionIds.append(sessionId);

		return true;
	}

	virtual QString EndSession(const QByteArray& sessionId) const override
	{
		return m_registeredSessionIds.contains(sessionId) ? QStringLiteral("https://corp.example/logout") : QString();
	}

	virtual bool HandleBackchannelLogout(const QByteArray& /*logoutToken*/, QByteArrayList& /*sessionIds*/, QString& /*errorMessage*/) const override
	{
		return true;
	}

	virtual bool HandleFrontchannelLogout(
				const QByteArray& /*browserKey*/,
				const QString& /*issuer*/,
				const QString& /*providerSessionId*/,
				QByteArrayList& /*sessionIds*/,
				QString& /*errorMessage*/) const override
	{
		return true;
	}

	virtual AccountSyncResult SynchronizeAccounts() const override
	{
		return AccountSyncResult();
	}

	std::atomic<bool> m_isRequired = false;
	mutable QByteArrayList m_registeredSessionIds;
};


class CTestGqlContextCreatorComp:
			public icomp::CComponentBase,
			virtual public imtgql::IGqlContextCreator
{
public:
	typedef icomp::CComponentBase BaseClass;

	I_BEGIN_COMPONENT(CTestGqlContextCreatorComp);
		I_REGISTER_INTERFACE(imtgql::IGqlContextCreator);
	I_END_COMPONENT;

	// reimplemented (imtgql::IGqlContextCreator)
	virtual imtgql::IGqlContextUniquePtr CreateGqlContext(const imtgql::IGqlContext::Headers& /*headers*/, ContextCreationError& /*error*/) const override
	{
		imtgql::IGqlContextUniquePtr retVal;
		retVal.SetPtr(new imtgql::CGqlContext);

		return retVal;
	}

	virtual imtgql::IGqlContextUniquePtr RenewGqlContext(
				const imtgql::IGqlContext::Headers& headers,
				bool /*isEstablished*/,
				AuthorizationState& state,
				ContextCreationError& error,
				QDateTime* /*sessionExpiresAtPtr*/ = nullptr) const override
	{
		state = AS_CONFIRMED;

		return CreateGqlContext(headers, error);
	}

	virtual qint64 GetAuthorizationGeneration() const override
	{
		return 0;
	}
};


/**
	The query Authorization: "Right_Pass_1" is the password of every user, "bob" needs the code. m_report is reported in
	the payload instead of a session.
*/
class CTestAuthorizationHandlerComp:
			public icomp::CComponentBase,
			virtual public imtgql::IGqlRequestHandler
{
public:
	typedef icomp::CComponentBase BaseClass;

	I_BEGIN_COMPONENT(CTestAuthorizationHandlerComp);
		I_REGISTER_INTERFACE(imtgql::IGqlRequestHandler);
		I_ASSIGN(m_sessionControllerCompPtr, "JwtSessionController", "Sessions", true, "JwtSessionController");
	I_END_COMPONENT;

	// reimplemented (imtgql::IGqlRequestHandler)
	virtual bool IsRequestSupported(const imtgql::CGqlRequest& gqlRequest) const override
	{
		return gqlRequest.GetCommandId() == QByteArrayLiteral("Authorization");
	}

	virtual QJsonObject CreateResponse(const imtgql::CGqlRequest& gqlRequest, QString& errorMessage) const override
	{
		const imtgql::CGqlParamObject* inputPtr = gqlRequest.GetParamObject("input");
		if (inputPtr == nullptr){
			errorMessage = QStringLiteral("No input");

			return QJsonObject();
		}

		const QByteArray login = inputPtr->GetParamArgumentValue("login").toByteArray();
		m_productId = inputPtr->GetParamArgumentValue("productId").toByteArray();
		m_languageId = gqlRequest.GetRequestContext()->GetLanguageId();
		if (inputPtr->GetParamArgumentValue("password").toString() != s_password){
			errorMessage = QStringLiteral("Wrong <password>");

			return QJsonObject();
		}

		QJsonObject payload = m_report;
		if (payload.isEmpty()){
			const QString code = inputPtr->GetParamArgumentValue("mfaCode").toString();
			if (login == QByteArrayLiteral("bob") && code != s_code){
				payload["mfaRequired"] = true;
			}
			else{
				imtauth::IJwtSessionController::UserSession session;
				m_sessionControllerCompPtr->CreateNewSession(login, QByteArray(), session);
				payload["userId"] = QString::fromUtf8(login);
				payload["token"] = QString::fromUtf8(session.accessToken);
			}
		}

		QJsonObject data;
		data["Authorization"] = payload;
		QJsonObject retVal;
		retVal["data"] = data;

		return retVal;
	}

	QJsonObject m_report;
	mutable QByteArray m_productId;
	mutable QByteArray m_languageId;

private:
	I_REF(imtauth::IJwtSessionController, m_sessionControllerCompPtr);
};


// Answers a request with the response of the page and frees it, as the worker manager of an application does
class CRespondingServletComp: public icomp::CComponentBase, virtual public imthttp::IRequestServlet
{
public:
	typedef icomp::CComponentBase BaseClass;

	I_BEGIN_COMPONENT(CRespondingServletComp);
		I_REGISTER_INTERFACE(imthttp::IRequestServlet);
	I_END_COMPONENT;

	const imthttp::IRequestServlet* m_servletPtr = nullptr;
	imthttp::IResponseDispatcher* m_dispatcherPtr = nullptr;

	// reimplemented (imthttp::IRequestServlet)
	virtual bool IsCommandSupported(const QByteArray& /*commandId*/) const override
	{
		return true;
	}

	virtual imthttp::ConstResponsePtr ProcessRequest(const imthttp::IRequest& request, const QByteArray& subCommandId) const override
	{
		imthttp::ConstResponsePtr responsePtr = m_servletPtr->ProcessRequest(request, subCommandId);
		if (responsePtr.IsValid()){
			m_dispatcherPtr->SendResponse(request.GetRequestId(), responsePtr);
		}

		delete &request;

		return imthttp::ConstResponsePtr();
	}
};


/**
	Names of the connected applications, as the administrator sees them.
*/
class CTestClientProductCatalogComp:
			public icomp::CComponentBase,
			virtual public imtauth::IClientProductCatalog
{
public:
	typedef icomp::CComponentBase BaseClass;

	I_BEGIN_COMPONENT(CTestClientProductCatalogComp);
		I_REGISTER_INTERFACE(imtauth::IClientProductCatalog);
	I_END_COMPONENT;

	QMap<QByteArray, QString> m_names;

	// reimplemented (imtauth::IClientProductCatalog)
	virtual bool IsClientProduct(const QByteArray& productId, bool* isReadPtr = nullptr) const override
	{
		if (isReadPtr != nullptr){
			*isReadPtr = true;
		}

		return m_names.contains(productId);
	}

	virtual QString GetClientProductName(const QByteArray& productId) const override
	{
		return m_names.value(productId);
	}

	virtual bool AddClientProduct(const QByteArray& /*productId*/, const QString& /*name*/, QString& /*errorMessage*/, bool* /*isAddedPtr*/ = nullptr) override
	{
		return false;
	}
};


/**
	The controller and the sign-in page behind a real HTTP server on the loopback address.
*/
class CSignInFixture
{
public:
	struct Page
	{
		int status = 0;
		QString text;
		QByteArray cookie;
		QMap<QByteArray, QByteArray> headers;
	};

	explicit CSignInFixture(int browserSessionLifetime = 3600)
	{
		port = FindFreePort();
		origin = QStringLiteral("http://127.0.0.1:%1").arg(port).toLatin1();

		users->InitComponent();
		sessions->InitComponent();
		mfa->InitComponent();
		externalLogin->InitComponent();
		contexts->InitComponent();
		translations->InitComponent();
		products->InitComponent();
		signInUrl->InitComponent();
		SetSignInUrl(QString::fromLatin1(origin) + QStringLiteral("/Puma/SignIn"));

		controller->SetRef("ExternalLoginController", externalLogin);
		controller->SetRef("SignInUrlParam", signInUrl);
		controller->SetRef("UserCollection", users);
		controller->SetRef("JwtSessionController", sessions);
		controller->SetRef("MfaManager", mfa);
		controller->SetStringAttr("ProviderName", QStringLiteral("Puma"));
		controller->SetIntAttr("BrowserSessionLifetime", browserSessionLifetime);
		controller->InitComponent();

		authorization->SetRef("JwtSessionController", sessions);
		authorization->InitComponent();

		servlet->SetIdAttr("CommandId", "Puma/SignIn");
		servlet->SetRef("SignInController", controller);
		servlet->SetRef("GqlContextCreator", contexts);
		servlet->SetRef("TranslationManager", translations);
		servlet->SetRef("ClientProductCatalog", products);
		servlet->InsertMultiRef("RequestHandlers", authorization);
		servlet->InitComponent();

		handler->m_servletPtr = &*servlet;
		handler->m_dispatcherPtr = &server;
		handler->InitComponent();
		engine->InitComponent();
		connection->SetIntAttr("DefaultHttpPort", port);
		connection->InitComponent();
		server.SetIntAttr("ThreadsLimit", 2);
		server.SetBoolAttr("StartServerOnCreate", true);
		server.SetRef("RequestHandler", handler);
		server.SetRef("ProtocolEngine", engine);
		server.SetRef("ServerInterface", connection);
		server.InitComponent();

		AddUser("alice", QStringLiteral("Alice Adams"), QStringLiteral("alice@corp.example"));
		AddUser("bob", QStringLiteral("Bob"), QStringLiteral("bob@other.example"));
	}

	void SetSignInUrl(const QString& url)
	{
		dynamic_cast<iprm::ITextParam&>(*signInUrl).SetText(url);
	}

	void AddUser(const QByteArray& login, const QString& name, const QString& mail, bool isEnabled = true)
	{
		imtauth::CIdentifiableUserInfo user;
		user.SetObjectUuid(login);
		user.SetId(login);
		user.SetName(name);
		user.SetMail(mail);
		user.SetEnabled(isEnabled);
		if (!users->SetObjectData(login, user)){
			QCOMPARE(users->InsertNewObject("User", QString(), QString(), &user, login), login);
		}
	}

	/**
		Start a sign-in as an application does.
		\return URL of the page.
	*/
	QUrl Begin(QByteArray& loginId, const QByteArray& languageId = QByteArray())
	{
		QString url;
		QString errorMessage;
		const bool isStarted = controller->BeginLogin("account", s_product, QByteArray(), languageId, loginId, url, errorMessage);

		return isStarted ? QUrl(url) : QUrl();
	}

	Page Get(const QUrl& url, const QByteArray& cookie = QByteArray())
	{
		QNetworkRequest request(url);

		return Read(network.get(Prepare(request, cookie)));
	}

	Page Post(const QUrl& url, const QMap<QString, QString>& fields, const QByteArray& cookie = QByteArray())
	{
		return PostFrom(origin, url, fields, cookie);
	}

	/**
		\param fields	fields of the form besides the state; without an action it is the form with the password.
	*/
	Page PostFrom(const QByteArray& formOrigin, const QUrl& url, const QMap<QString, QString>& fields, const QByteArray& cookie = QByteArray())
	{
		QUrlQuery body;
		body.addQueryItem(QStringLiteral("state"), QUrlQuery(url).queryItemValue(QStringLiteral("state")));
		for (auto iterator = fields.cbegin(); iterator != fields.cend(); ++iterator){
			body.addQueryItem(iterator.key(), QString::fromLatin1(QUrl::toPercentEncoding(iterator.value())));
		}

		if (!fields.contains(QStringLiteral("action"))){
			body.addQueryItem(QStringLiteral("action"), QStringLiteral("AccountSignIn"));
		}

		return PostBody(formOrigin, url, body.toString(QUrl::FullyEncoded).toLatin1(), cookie);
	}

	Page PostBody(const QByteArray& formOrigin, const QUrl& url, const QByteArray& body, const QByteArray& cookie = QByteArray())
	{
		QNetworkRequest request(url);
		request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/x-www-form-urlencoded"));
		if (!formOrigin.isEmpty()){
			request.setRawHeader("Origin", formOrigin);
		}

		return Read(network.post(Prepare(request, cookie), body));
	}

	/**
		Start a sign-in and finish it on the page with the password.
		\return cookie of the browser.
	*/
	QByteArray SignIn(const QString& login, imtauth::IExternalLoginController::LoginResult& result, const QByteArray& cookie = QByteArray(), const QString& code = QString())
	{
		QByteArray loginId;
		const QUrl url = Begin(loginId);
		const Page page = Post(url, {{"login", login}, {"password", s_password}, {"code", code}, {"action", "AccountSignIn"}}, cookie);
		result = controller->TakeLoginResult(loginId);

		return page.cookie.split(';').value(0);
	}

	bool IsSignedIn(const QByteArray& cookie)
	{
		QByteArray loginId;

		return Get(Begin(loginId), cookie).text.contains(QStringLiteral("You are signed in as"));
	}

	int port = 0;
	QByteArray origin;
	QByteArray acceptLanguage;
	QNetworkAccessManager network;
	icomp::TSimSharedComponentPtr<CTestUserCollectionComp> users;
	icomp::TSimSharedComponentPtr<CTestSessionControllerComp> sessions;
	icomp::TSimSharedComponentPtr<CTestMfaManagerComp> mfa;
	icomp::TSimSharedComponentPtr<CTestExternalLoginControllerComp> externalLogin;
	icomp::TSimSharedComponentPtr<CTestGqlContextCreatorComp> contexts;
	icomp::TSimSharedComponentPtr<CTestTranslationManagerComp> translations;
	icomp::TSimSharedComponentPtr<CTestClientProductCatalogComp> products;
	icomp::TSimSharedComponentPtr<CTestAuthorizationHandlerComp> authorization;
	icomp::TSimSharedComponentPtr<iprm::CTextParamComp> signInUrl;
	icomp::TSimSharedComponentPtr<imtauth::CAccountLoginControllerComp> controller;
	icomp::TSimSharedComponentPtr<imtauthgql::CAccountSignInServletComp> servlet;
	icomp::TSimSharedComponentPtr<CRespondingServletComp> handler;
	icomp::TSimSharedComponentPtr<imthttp::CHttpProtocolEngineComp> engine;
	TSimModelComponentPtr<imtcom::CServerConnectionInterfaceParamComp> connection;
	// Destroyed first: its threads go before the components they use
	icomp::TSimComponentWrap<imthttp::CTcpServerComp> server;

private:
	QNetworkRequest Prepare(QNetworkRequest request, const QByteArray& cookie) const
	{
		// The cookies are given by the test, not kept by the client
		request.setAttribute(QNetworkRequest::CookieLoadControlAttribute, QNetworkRequest::Manual);
		request.setAttribute(QNetworkRequest::CookieSaveControlAttribute, QNetworkRequest::Manual);
		if (!cookie.isEmpty()){
			request.setRawHeader("Cookie", cookie);
		}

		// Without it the client sends the language of the system
		request.setRawHeader("Accept-Language", acceptLanguage);
		request.setTransferTimeout(10000);

		return request;
	}

	static Page Read(QNetworkReply* replyPtr)
	{
		QEventLoop loop;
		QObject::connect(replyPtr, &QNetworkReply::finished, &loop, &QEventLoop::quit);
		loop.exec();

		Page page;
		page.status = replyPtr->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
		page.text = QString::fromUtf8(replyPtr->readAll());
		page.cookie = replyPtr->rawHeader("Set-Cookie");
		const QList<QByteArray> names = replyPtr->rawHeaderList();
		for (const QByteArray& name : names){
			page.headers.insert(name.toLower(), replyPtr->rawHeader(name));
		}
		delete replyPtr;

		return page;
	}
};


/**
	Clients and grants of the OAuth authorization server.
*/
class CTestOAuthCollectionComp: public imtbase::CObjectCollectionComp
{
public:
	typedef imtbase::CObjectCollectionComp BaseClass;

	I_BEGIN_COMPONENT(CTestOAuthCollectionComp);
	I_END_COMPONENT;

protected:
	// reimplemented (imtbase::CObjectCollectionBase)
	virtual istd::IChangeableUniquePtr CreateObjectInstance(const QByteArray& /*typeId*/) const override
	{
		return istd::IChangeableUniquePtr(new imtauth::CIdentifiableOAuthRecord);
	}
};


/**
	The server of CSignInFixture with the OAuth pages instead of its own sign-in page.
*/
class COAuthFixture: public CSignInFixture
{
public:
	COAuthFixture()
	{
		applicationInfo->SetIdAttr("ApplicationId", "Puma");
		applicationInfo->InitComponent();
		tokenManager->InitComponent();
		clients->InitComponent();
		grants->InitComponent();

		oauthServlet->SetStringAttr("IssuerUrl", QString::fromLatin1(origin));
		oauthServlet->SetBoolAttr("OpenIdConnectEnabled", false);
		oauthServlet->SetRef("ApplicationInfo", applicationInfo);
		oauthServlet->SetRef("PersonalAccessTokenManager", tokenManager);
		oauthServlet->SetRef("ClientCollection", clients);
		oauthServlet->SetRef("GrantCollection", grants);
		oauthServlet->SetRef("GqlContextCreator", contexts);
		oauthServlet->InsertMultiRef("RequestHandlers", authorization);
		oauthServlet->InitComponent();

		handler->m_servletPtr = &*oauthServlet;
	}

	QUrl GetEndpointUrl(const QString& name) const
	{
		return QUrl(QString::fromLatin1(origin) + QStringLiteral("/Puma/oauth/") + name);
	}

	/**
		Register a client and open the sign-in page for it.
	*/
	Page OpenSignInPage()
	{
		const QString redirectUri = QStringLiteral("http://localhost:1234/callback");

		QJsonObject metadata;
		metadata["redirect_uris"] = QJsonArray{redirectUri};
		const Page client = PostBody(QByteArray(), GetEndpointUrl(QStringLiteral("register")), QJsonDocument(metadata).toJson());

		QUrlQuery query;
		query.addQueryItem(QStringLiteral("client_id"), QJsonDocument::fromJson(client.text.toUtf8()).object().value("client_id").toString());
		query.addQueryItem(QStringLiteral("redirect_uri"), redirectUri);
		query.addQueryItem(QStringLiteral("response_type"), QStringLiteral("code"));
		query.addQueryItem(QStringLiteral("code_challenge"), QString::fromLatin1(imtauth::COAuthAuthorizationServer::CreateCodeChallenge("verifier")));
		query.addQueryItem(QStringLiteral("code_challenge_method"), QStringLiteral("S256"));

		QUrl url = GetEndpointUrl(QStringLiteral("authorize"));
		url.setQuery(query);

		return Get(url);
	}

	icomp::TSimSharedComponentPtr<ibase::CApplicationInfoComp> applicationInfo;
	icomp::TSimSharedComponentPtr<imtauth::CPersonalAccessTokenManagerComp> tokenManager;
	icomp::TSimSharedComponentPtr<CTestOAuthCollectionComp> clients;
	icomp::TSimSharedComponentPtr<CTestOAuthCollectionComp> grants;
	icomp::TSimSharedComponentPtr<imtauthgql::COAuthServletComp> oauthServlet;
};


typedef imtauth::IExternalLoginController Login;


} // namespace


// private slots

void CAccountSignInTest::testProvider_OfferedWithSafeUrlOnly_data()
{
	QTest::addColumn<QString>("url");
	QTest::addColumn<bool>("isOffered");

	QTest::newRow("https") << QStringLiteral("https://auth.example.com/Puma/SignIn") << true;
	QTest::newRow("localhost") << QStringLiteral("http://localhost:7788/Puma/SignIn") << true;
	QTest::newRow("loopback") << QStringLiteral("http://[::1]:7788/Puma/SignIn") << true;
	QTest::newRow("empty") << QString() << false;
	QTest::newRow("plain http") << QStringLiteral("http://auth.example.com/Puma/SignIn") << false;
	QTest::newRow("like localhost") << QStringLiteral("http://localhost.example.com/Puma/SignIn") << false;
	QTest::newRow("script") << QStringLiteral("javascript:alert(1)") << false;
}


void CAccountSignInTest::testProvider_OfferedWithSafeUrlOnly()
{
	QFETCH(QString, url);
	QFETCH(bool, isOffered);

	CSignInFixture fixture;
	fixture.SetSignInUrl(url);

	const Login::Providers providers = fixture.controller->GetProviders();
	QCOMPARE(providers.size(), isOffered ? 2 : 1);
	QCOMPARE(providers.first().id, isOffered ? QByteArrayLiteral("account") : QByteArrayLiteral("corp"));

	QByteArray loginId;
	const QUrl pageUrl = fixture.Begin(loginId);
	QCOMPARE(!pageUrl.isEmpty(), isOffered);
	if (isOffered){
		QCOMPARE(providers.first().name, QStringLiteral("Puma"));
		QCOMPARE(providers.first().type, imtauth::CAccountLoginControllerComp::s_providerType);
		QVERIFY(pageUrl.toString().startsWith(url));
		// The application alone knows the login ID, the browser alone the state
		QVERIFY(!pageUrl.toString().contains(QString::fromLatin1(loginId)));
	}
}


void CAccountSignInTest::testProvider_OtherProvidersArePassedOn()
{
	CSignInFixture fixture;

	QByteArray loginId;
	QString url;
	QString message;
	QVERIFY(fixture.controller->BeginLogin("corp", s_product, "alice", QByteArray(), loginId, url, message));
	QCOMPARE(url, QStringLiteral("https://corp.example/authorize"));

	const Login::LoginResult result = fixture.controller->TakeLoginResult(loginId);
	QCOMPARE(result.status, Login::LS_SIGNED_IN);
	QVERIFY(fixture.controller->ReturnLoginResult(loginId, result));
	QVERIFY(fixture.controller->RegisterSession("client", result, QDateTime()));
	QCOMPARE(fixture.controller->EndSession("client"), QStringLiteral("https://corp.example/logout"));
	QCOMPARE(fixture.controller->GetLinkedAccounts("alice").size(), 1);

	QByteArray browserKey;
	QVERIFY(fixture.controller->HandleCallback("state", "code", QString(), message, browserKey));
	QCOMPARE(message, QStringLiteral("corp callback"));
}


void CAccountSignInTest::testBegin_LinkIsRefused()
{
	CSignInFixture fixture;

	QByteArray loginId;
	QString url;
	QString message;
	QVERIFY(!fixture.controller->BeginLogin("account", s_product, "alice", QByteArray(), loginId, url, message));
	QVERIFY(loginId.isEmpty());
	QVERIFY(url.isEmpty());
	QVERIFY(!message.isEmpty());
}


void CAccountSignInTest::testPage_HeadersAndEscaping()
{
	CSignInFixture fixture;

	QByteArray loginId;
	const QUrl url = fixture.Begin(loginId);
	const CSignInFixture::Page page = fixture.Get(url);
	QCOMPARE(page.status, 200);
	QVERIFY(page.text.contains(QStringLiteral("Sign in to Prismatik")));
	QCOMPARE(page.headers.value("x-frame-options"), QByteArrayLiteral("DENY"));
	QCOMPARE(page.headers.value("cache-control"), QByteArrayLiteral("no-store"));
	// With "no-referrer" a browser sends the form with "Origin: null", and the page would refuse its own form
	QCOMPARE(page.headers.value("referrer-policy"), QByteArrayLiteral("same-origin"));
	QVERIFY(page.headers.value("content-security-policy").contains("frame-ancestors 'none'"));

	const CSignInFixture::Page refused = fixture.Post(url, {{"login", "\"><script>x</script>"}, {"password", "wrong"}});
	QVERIFY(!refused.text.contains(QStringLiteral("<script>")));
	QVERIFY(refused.text.contains(QStringLiteral("&lt;script&gt;")));
	QVERIFY(refused.text.contains(QStringLiteral("Wrong &lt;password&gt;")));
}


void CAccountSignInTest::testPage_LanguageOfBrowser()
{
	const QRegularExpression placeholder(QStringLiteral("%\\d"));
	CSignInFixture fixture;

	QByteArray loginId;
	const QUrl url = fixture.Begin(loginId);

	// Without a known language the page is English, not in the language of the server
	const CSignInFixture::Page englishPage = fixture.Get(url);
	QVERIFY(englishPage.text.contains(QStringLiteral("<html lang=\"en\">")));
	QVERIFY(englishPage.text.contains(QStringLiteral("<h1>Sign in to Prismatik</h1>")));

	fixture.acceptLanguage = "de-AT,de;q=0.9,en;q=0.8";
	const CSignInFixture::Page form = fixture.Get(url);
	QVERIFY(form.text.contains(QStringLiteral("<html lang=\"de:en\">")));
	QVERIFY(form.text.contains(QStringLiteral("<h1>de:Sign in to Prismatik</h1>")));
	QVERIFY(form.text.contains(QStringLiteral(">de:Password</label>")));
	// The request limit knows the action by its name: it is not translated
	QVERIFY(form.text.contains(QStringLiteral("value=\"AccountSignIn\" class=\"allow\">de:Sign in</button>")));
	QVERIFY(!form.text.contains(placeholder));

	fixture.Post(url, {{"login", "alice"}, {"password", "wrong"}});
	QCOMPARE(fixture.authorization->m_languageId, QByteArrayLiteral("de_DE"));

	const CSignInFixture::Page signedIn = fixture.Post(url, {{"login", "alice"}, {"password", s_password}});
	QVERIFY(signedIn.text.contains(QStringLiteral("<h1>de:Signed in</h1>")));

	fixture.acceptLanguage = "ru";
	const CSignInFixture::Page confirmation = fixture.Get(fixture.Begin(loginId), signedIn.cookie.split(';').value(0));
	QVERIFY(confirmation.text.contains(QStringLiteral("ru:You are signed in as <b>Alice Adams (alice)</b>.")));
	QVERIFY(confirmation.text.contains(QStringLiteral(">ru:Use another account</button>")));
	QVERIFY(!confirmation.text.contains(placeholder));
}


void CAccountSignInTest::testPage_LanguageOfApplication()
{
	CSignInFixture fixture;
	fixture.acceptLanguage = "ru";

	// The user goes on in the language of the application, whatever the browser prefers
	QByteArray loginId;
	const QUrl url = fixture.Begin(loginId, "de_DE");
	QVERIFY(fixture.Get(url).text.contains(QStringLiteral("<h1>de:Sign in to Prismatik</h1>")));

	const CSignInFixture::Page refused = fixture.Post(url, {{"login", "alice"}, {"password", "wrong"}});
	QVERIFY(refused.text.contains(QStringLiteral(">de:Password</label>")));
	QCOMPARE(fixture.authorization->m_languageId, QByteArrayLiteral("de_DE"));

	// The sign-in is finished then, the last page knows its language still
	const CSignInFixture::Page signedIn = fixture.Post(url, {{"login", "alice"}, {"password", s_password}});
	QVERIFY(signedIn.text.contains(QStringLiteral("<h1>de:Signed in</h1>")));
	const QByteArray cookie = signedIn.cookie.split(';').value(0);
	QVERIFY(fixture.Get(fixture.Begin(loginId, "de_DE"), cookie).text.contains(QStringLiteral("de:You are signed in as")));

	// English needs no translation and is a choice too
	QVERIFY(fixture.Get(fixture.Begin(loginId, "en_US")).text.contains(QStringLiteral("<h1>Sign in to Prismatik</h1>")));

	// Without a language the server knows, that of the browser counts
	const QByteArrayList unknownIds = {QByteArray(), "fr_FR", QByteArray(10000, 'x'), "\"><script>"};
	for (const QByteArray& languageId : unknownIds){
		const CSignInFixture::Page page = fixture.Get(fixture.Begin(loginId, languageId));
		QVERIFY2(page.text.contains(QStringLiteral("<h1>ru:Sign in to Prismatik</h1>")), languageId.left(20).constData());
		QVERIFY(!page.text.contains(QStringLiteral("<script>")));
	}
}


void CAccountSignInTest::testPage_NameOfApplication()
{
	CSignInFixture fixture;
	fixture.products->m_names.insert(s_product, QStringLiteral("Impresono <Studio>"));

	QByteArray loginId;
	const QUrl url = fixture.Begin(loginId);
	const CSignInFixture::Page form = fixture.Get(url);
	QVERIFY(form.text.contains(QStringLiteral("<h1>Sign in to Impresono &lt;Studio&gt;</h1>")));
	QVERIFY(form.text.contains(QStringLiteral("Sign in only if you started this in Impresono &lt;Studio&gt; yourself.")));
	QVERIFY(!form.text.contains(QStringLiteral("Prismatik")));

	// The account is still checked for the product, not for its name
	const CSignInFixture::Page signedIn = fixture.Post(url, {{"login", "alice"}, {"password", s_password}});
	QCOMPARE(fixture.authorization->m_productId, s_product);
	const CSignInFixture::Page confirmation = fixture.Get(fixture.Begin(loginId), signedIn.cookie.split(';').value(0));
	QVERIFY(confirmation.text.contains(QStringLiteral("<h1>Sign in to Impresono &lt;Studio&gt;</h1>")));
	QVERIFY(confirmation.text.contains(QStringLiteral("Continue only if you started this in Impresono &lt;Studio&gt; yourself")));

	// An entry without a name
	fixture.products->m_names.insert(s_product, QStringLiteral(" "));
	QVERIFY(fixture.Get(fixture.Begin(loginId)).text.contains(QStringLiteral("<h1>Sign in to Prismatik</h1>")));
}


void CAccountSignInTest::testFindLanguage_data()
{
	QTest::addColumn<QByteArray>("acceptLanguage");
	QTest::addColumn<QByteArray>("languageId");

	QTest::newRow("none") << QByteArray() << QByteArray();
	QTest::newRow("exact") << QByteArrayLiteral("ru-RU") << QByteArrayLiteral("ru_RU");
	QTest::newRow("language only") << QByteArrayLiteral("de") << QByteArrayLiteral("de_DE");
	QTest::newRow("other region") << QByteArrayLiteral("de-CH, en;q=0.5") << QByteArrayLiteral("de_DE");
	QTest::newRow("quality") << QByteArrayLiteral("en;q=0.5, ru;q=0.7, de;q=0.6") << QByteArrayLiteral("ru_RU");
	QTest::newRow("first unknown") << QByteArrayLiteral("fr-FR,fr;q=0.9,de;q=0.8") << QByteArrayLiteral("de_DE");
	QTest::newRow("unknown") << QByteArrayLiteral("fr, *;q=0.1") << QByteArray();
	QTest::newRow("refused") << QByteArrayLiteral("de;q=0") << QByteArray();
	QTest::newRow("malformed") << QByteArrayLiteral(";;,,q=,de;q=x") << QByteArray();
}


void CAccountSignInTest::testFindLanguage()
{
	QFETCH(QByteArray, acceptLanguage);
	QFETCH(QByteArray, languageId);

	icomp::TSimSharedComponentPtr<CTestTranslationManagerComp> translations;
	QCOMPARE(imtauthgql::CAccountSignInServletComp::FindLanguage(acceptLanguage, translations->GetLanguagesInfo()), languageId);
}


void CAccountSignInTest::testPage_UnknownStateAndSecondUse()
{
	CSignInFixture fixture;

	QVERIFY(fixture.Get(QUrl(QString::fromLatin1(fixture.origin) + QStringLiteral("/Puma/SignIn"))).text.contains(QStringLiteral("Sign-in expired")));
	QVERIFY(fixture.Get(QUrl(QString::fromLatin1(fixture.origin) + QStringLiteral("/Puma/SignIn?state=foreign"))).text.contains(QStringLiteral("Sign-in expired")));

	QByteArray loginId;
	const QUrl url = fixture.Begin(loginId);
	fixture.Post(url, {{"login", "alice"}, {"password", s_password}});
	QVERIFY(fixture.Get(url).text.contains(QStringLiteral("Sign-in expired")));

	// The second form does not even sign in: no session is left behind
	const int sessionCount = fixture.sessions->GetSessions().size();
	QVERIFY(fixture.Post(url, {{"login", "bob"}, {"password", s_password}, {"code", s_code}}).text.contains(QStringLiteral("Sign-in expired")));
	QCOMPARE(fixture.sessions->GetSessions().size(), sessionCount);
	QCOMPARE(fixture.controller->TakeLoginResult(loginId).userId, QByteArrayLiteral("alice"));
}


void CAccountSignInTest::testPage_SignInIsVisibleToRequestLimit_data()
{
	QTest::addColumn<QByteArray>("body");
	QTest::addColumn<bool>("isAccepted");

	const QByteArray fields = QByteArrayLiteral("&login=alice&password=") + s_password.toLatin1();
	QTest::newRow("form of the page") << fields + "&action=AccountSignIn&state=" << true;
	QTest::newRow("without action") << fields + "&state=" << false;
	QTest::newRow("unknown action") << fields + "&action=signin&state=" << false;
	QTest::newRow("encoded") << fields + "&action=%41ccountSignIn&state=" << false;
	QTest::newRow("key of an object") << "{\"" + fields + "&action=AccountSignIn&a=\":1,\"&state=" << false;
	QTest::newRow("encoded in an array") << "[\"" + fields + "&action=%41ccountSignIn&a=\",\"&state=" << false;
}


// The request limit counts a sign-in by the name of the action in the body, so a body that hides it signs nobody in
void CAccountSignInTest::testPage_SignInIsVisibleToRequestLimit()
{
	QFETCH(QByteArray, body);
	QFETCH(bool, isAccepted);

	CSignInFixture fixture;

	QByteArray loginId;
	const QUrl url = fixture.Begin(loginId);
	body += QUrlQuery(url).queryItemValue(QStringLiteral("state")).toLatin1();
	if (body.startsWith('{')){
		body += "&a=\":1}";
	}
	else if (body.startsWith('[')){
		body += "&a=\"]";
	}

	const CSignInFixture::Page page = fixture.PostBody(fixture.origin, url, body);
	QCOMPARE(page.status, isAccepted ? 200 : 400);
	QCOMPARE(fixture.controller->TakeLoginResult(loginId).status, isAccepted ? Login::LS_SIGNED_IN : Login::LS_PENDING);
	QCOMPARE(imtrest::CRateLimitedServletComp::IsSensitive(body, {"AccountSignIn"}), isAccepted);
}


void CAccountSignInTest::testOAuthForm_SignInIsVisibleToRequestLimit_data()
{
	QTest::addColumn<QByteArray>("body");
	QTest::addColumn<bool>("isHidden");

	QTest::newRow("password") << QByteArrayLiteral("request_id=r&login=alice&password=p&action=OAuthSignIn") << false;
	QTest::newRow("external account") << QByteArrayLiteral("request_id=r&code=123456&action=OAuthExternalSignIn") << false;
	QTest::newRow("organization") << QByteArrayLiteral("request_id=r&organization=o&action=allow") << false;
	QTest::newRow("deny") << QByteArrayLiteral("request_id=r&action=deny") << false;
	QTest::newRow("provider") << QByteArrayLiteral("request_id=r&provider=corp") << false;
	QTest::newRow("encoded password") << QByteArrayLiteral("request_id=r&login=alice&password=p&action=%4FAuthSignIn") << true;
	QTest::newRow("encoded external account") << QByteArrayLiteral("request_id=r&code=123456&action=OAuth%45xternalSignIn") << true;
	QTest::newRow("key of an object") << QByteArrayLiteral("{\"&login=alice&password=p&action=OAuthSignIn&a=\":1,\"&request_id=r&b=\":1}") << true;
}


void CAccountSignInTest::testOAuthForm_SignInIsVisibleToRequestLimit()
{
	QFETCH(QByteArray, body);
	QFETCH(bool, isHidden);

	QCOMPARE(imtauthgql::COAuthServletComp::IsSignInHidden(body), isHidden);
}


void CAccountSignInTest::testOAuthPage_HiddenSignInIsRefused_data()
{
	QTest::addColumn<QByteArray>("body");
	QTest::addColumn<int>("status");
	QTest::addColumn<bool>("isPasswordChecked");

	QTest::newRow("form of the page") << QByteArrayLiteral("login=alice&password=wrong&action=OAuthSignIn&request_id=%1") << 200 << true;
	QTest::newRow("without the name") << QByteArrayLiteral("login=alice&password=wrong&action=allow&request_id=%1") << 200 << false;
	QTest::newRow("encoded") << QByteArrayLiteral("login=alice&password=wrong&action=%4FAuthSignIn&request_id=%1") << 400 << false;
	QTest::newRow("key of an object") << QByteArrayLiteral("{\"&login=alice&password=wrong&action=OAuthSignIn&a=\":1,\"&request_id=%1&b=\":1}") << 400 << false;
	QTest::newRow("encoded external account") << QByteArrayLiteral("code=123456&action=%4FAuthExternalSignIn&request_id=%1") << 400 << false;
}


// The servlet checks a password only if the request limit counts the form as a sign-in
void CAccountSignInTest::testOAuthPage_HiddenSignInIsRefused()
{
	QFETCH(QByteArray, body);
	QFETCH(int, status);
	QFETCH(bool, isPasswordChecked);

	COAuthFixture fixture;

	const CSignInFixture::Page signInPage = fixture.OpenSignInPage();
	QCOMPARE(signInPage.status, 200);
	QVERIFY(signInPage.text.contains(QStringLiteral("value=\"OAuthSignIn\"")));

	const QRegularExpressionMatch requestId = QRegularExpression(QStringLiteral("name=\"request_id\" value=\"([^\"]+)\"")).match(signInPage.text);
	QVERIFY(requestId.hasMatch());
	body.replace("%1", requestId.captured(1).toLatin1());

	const CSignInFixture::Page page = fixture.PostBody(fixture.origin, fixture.GetEndpointUrl(QStringLiteral("authorize")), body);
	QCOMPARE(page.status, status);
	QCOMPARE(page.text.contains(QStringLiteral("Wrong &lt;password&gt;")), isPasswordChecked);
	// The product arrives with every password that is checked
	QCOMPARE(fixture.authorization->m_productId, isPasswordChecked ? QByteArrayLiteral("Puma") : QByteArray());
	QCOMPARE(imtrest::CRateLimitedServletComp::IsSensitive(body, {"OAuthSignIn", "OAuthExternalSignIn"}), isPasswordChecked);
}


void CAccountSignInTest::testPage_ForeignOriginIsRefused_data()
{
	QTest::addColumn<QByteArray>("formOrigin");

	QTest::newRow("foreign") << QByteArrayLiteral("https://evil.example");
	QTest::newRow("null") << QByteArrayLiteral("null");
	QTest::newRow("missing") << QByteArray();
}


void CAccountSignInTest::testPage_ForeignOriginIsRefused()
{
	QFETCH(QByteArray, formOrigin);

	CSignInFixture fixture;
	Login::LoginResult result;
	const QByteArray cookie = fixture.SignIn(QStringLiteral("alice"), result);
	QCOMPARE(result.status, Login::LS_SIGNED_IN);

	QByteArray loginId;
	const QUrl url = fixture.Begin(loginId);
	QCOMPARE(fixture.PostFrom(formOrigin, url, {{"login", "bob"}, {"password", s_password}, {"code", s_code}}).status, 403);
	QCOMPARE(fixture.PostFrom(formOrigin, url, {{"action", "continue"}}, cookie).status, 403);
	QCOMPARE(fixture.controller->TakeLoginResult(loginId).status, Login::LS_PENDING);
}


void CAccountSignInTest::testSignIn_GivesUserAndProductOnce()
{
	CSignInFixture fixture;

	QByteArray loginId;
	const QUrl url = fixture.Begin(loginId);
	QCOMPARE(fixture.controller->TakeLoginResult(loginId).status, Login::LS_PENDING);
	QCOMPARE(fixture.controller->TakeLoginResult("foreign").status, Login::LS_UNKNOWN);

	const CSignInFixture::Page page = fixture.Post(url, {{"login", "alice"}, {"password", s_password}, {"action", "AccountSignIn"}});
	QVERIFY2(page.text.contains(QStringLiteral("You are signed in")), qPrintable(page.text));
	QVERIFY(page.cookie.startsWith("ImtAccount="));
	QVERIFY(page.cookie.contains("HttpOnly"));
	QVERIFY(page.cookie.contains("SameSite=Lax"));
	QCOMPARE(fixture.authorization->m_productId, s_product);

	const Login::LoginResult result = fixture.controller->TakeLoginResult(loginId);
	QCOMPARE(result.status, Login::LS_SIGNED_IN);
	QCOMPARE(result.userId, QByteArrayLiteral("alice"));
	QCOMPARE(result.productId, s_product);
	QCOMPARE(result.providerId, QByteArrayLiteral("account"));
	QVERIFY(!result.isSecondFactorChecked);
	QCOMPARE(fixture.controller->TakeLoginResult(loginId).status, Login::LS_UNKNOWN);

	// Over HTTPS the cookie is bound to the host
	QCOMPARE(imtauthgql::CAccountSignInServletComp::GetCookieName(true), QByteArrayLiteral("__Host-ImtAccount"));
}


void CAccountSignInTest::testSignIn_RefusalIsShownAndLoginWaits()
{
	CSignInFixture fixture;

	QByteArray loginId;
	const QUrl url = fixture.Begin(loginId);
	const CSignInFixture::Page page = fixture.Post(url, {{"login", "alice"}, {"password", "wrong"}});
	QVERIFY(page.text.contains(QStringLiteral("value=\"alice\"")));
	QVERIFY(!page.text.contains(QStringLiteral("value=\"wrong\"")));
	QVERIFY(page.cookie.isEmpty());
	QVERIFY(fixture.Post(url, {{"login", "alice"}}).text.contains(QStringLiteral("Enter your user name and password")));
	QCOMPARE(fixture.controller->TakeLoginResult(loginId).status, Login::LS_PENDING);

	fixture.Post(url, {{"login", "alice"}, {"password", s_password}});
	QCOMPARE(fixture.controller->TakeLoginResult(loginId).status, Login::LS_SIGNED_IN);
}


void CAccountSignInTest::testSignIn_ReportsOfAuthorization_data()
{
	QTest::addColumn<QJsonObject>("report");
	QTest::addColumn<QString>("text");

	QTest::newRow("disabled") << QJsonObject{{"accountDisabled", true}} << QStringLiteral("The account is disabled");
	QTest::newRow("expired") << QJsonObject{{"passwordExpired", true}} << QStringLiteral("The password has expired");
	QTest::newRow("setup") << QJsonObject{{"mfaSetupRequired", true}} << QStringLiteral("needs a second factor");
	QTest::newRow("provider") << QJsonObject{{"externalProviderRequired", QJsonObject{{"id", "corp"}, {"name", "Corp & Co"}}}} << QStringLiteral("signs in with Corp &amp; Co");
	QTest::newRow("no session") << QJsonObject{{"userId", "alice"}} << QStringLiteral("could not be checked");
}


void CAccountSignInTest::testSignIn_ReportsOfAuthorization()
{
	QFETCH(QJsonObject, report);
	QFETCH(QString, text);

	CSignInFixture fixture;
	fixture.authorization->m_report = report;

	QByteArray loginId;
	const CSignInFixture::Page page = fixture.Post(fixture.Begin(loginId), {{"login", "alice"}, {"password", s_password}});
	QVERIFY2(page.text.contains(text), qPrintable(page.text));
	QVERIFY(page.cookie.isEmpty());
	QCOMPARE(fixture.controller->TakeLoginResult(loginId).status, Login::LS_PENDING);
}


void CAccountSignInTest::testSignIn_SecondFactor()
{
	CSignInFixture fixture;

	QByteArray loginId;
	const QUrl url = fixture.Begin(loginId);
	QVERIFY(fixture.Post(url, {{"login", "bob"}, {"password", s_password}}).text.contains(QStringLiteral("the code from your authenticator app.</p>")));
	QCOMPARE(fixture.controller->TakeLoginResult(loginId).status, Login::LS_PENDING);

	const CSignInFixture::Page page = fixture.Post(url, {{"login", "bob"}, {"password", s_password}, {"code", s_code}});
	QVERIFY(fixture.controller->TakeLoginResult(loginId).isSecondFactorChecked);

	// The browser remembers that the code was checked
	const QUrl nextUrl = fixture.Begin(loginId);
	fixture.Post(nextUrl, {{"action", "continue"}}, page.cookie.split(';').value(0));
	const Login::LoginResult result = fixture.controller->TakeLoginResult(loginId);
	QCOMPARE(result.userId, QByteArrayLiteral("bob"));
	QVERIFY(result.isSecondFactorChecked);
}


void CAccountSignInTest::testSignIn_CodeWithoutSecondFactorSaysNothing()
{
	CSignInFixture fixture;

	// Nobody checks the code of a user without a second factor
	Login::LoginResult result;
	fixture.SignIn(QStringLiteral("alice"), result, QByteArray(), QStringLiteral("000000"));
	QCOMPARE(result.status, Login::LS_SIGNED_IN);
	QVERIFY(!result.isSecondFactorChecked);
}


void CAccountSignInTest::testSignIn_Cancel()
{
	CSignInFixture fixture;

	QByteArray loginId;
	const QUrl url = fixture.Begin(loginId);
	QVERIFY(fixture.Post(url, {{"action", "cancel"}}).text.contains(QStringLiteral("Sign-in cancelled")));

	const Login::LoginResult result = fixture.controller->TakeLoginResult(loginId);
	QCOMPARE(result.status, Login::LS_FAILED);
	QVERIFY(!result.message.isEmpty());
	QVERIFY(result.userId.isEmpty());
}


void CAccountSignInTest::testBrowser_ConfirmsInsteadOfPassword()
{
	CSignInFixture fixture;
	Login::LoginResult result;
	const QByteArray cookie = fixture.SignIn(QStringLiteral("alice"), result);

	QByteArray loginId;
	const QUrl url = fixture.Begin(loginId);
	const CSignInFixture::Page page = fixture.Get(url, cookie);
	QVERIFY2(page.text.contains(QStringLiteral("You are signed in as <b>Alice Adams (alice)</b>")), qPrintable(page.text));
	QVERIFY(!page.text.contains(QStringLiteral("type=\"password\"")));

	// Opening the page alone signs nobody in: the user may have been sent there by somebody else
	QCOMPARE(fixture.controller->TakeLoginResult(loginId).status, Login::LS_PENDING);

	QVERIFY(fixture.Post(url, {{"action", "continue"}}, cookie).text.contains(QStringLiteral("You are signed in")));
	result = fixture.controller->TakeLoginResult(loginId);
	QCOMPARE(result.status, Login::LS_SIGNED_IN);
	QCOMPARE(result.userId, QByteArrayLiteral("alice"));
	QCOMPARE(result.productId, s_product);
}


void CAccountSignInTest::testBrowser_AnotherAccountReplacesFirst()
{
	CSignInFixture fixture;
	Login::LoginResult result;
	const QByteArray firstCookie = fixture.SignIn(QStringLiteral("alice"), result);

	QByteArray loginId;
	const QUrl url = fixture.Begin(loginId);
	QVERIFY(fixture.Post(url, {{"action", "other"}}, firstCookie).text.contains(QStringLiteral("type=\"password\"")));

	const QByteArray secondCookie = fixture.SignIn(QStringLiteral("bob"), result, firstCookie, s_code);
	QCOMPARE(result.userId, QByteArrayLiteral("bob"));
	QVERIFY(firstCookie != secondCookie);
	QVERIFY(!fixture.IsSignedIn(firstCookie));
	QVERIFY(fixture.IsSignedIn(secondCookie));
	QCOMPARE(fixture.sessions->GetSessions().size(), 1);
}


void CAccountSignInTest::testBrowser_WithoutLifetimeSignsInEachTime()
{
	CSignInFixture fixture(0);

	QByteArray loginId;
	const CSignInFixture::Page page = fixture.Post(fixture.Begin(loginId), {{"login", "alice"}, {"password", s_password}});
	QCOMPARE(fixture.controller->TakeLoginResult(loginId).status, Login::LS_SIGNED_IN);
	QVERIFY(page.cookie.startsWith("ImtAccount=;"));
	QVERIFY(page.cookie.contains("Max-Age=0"));
	QVERIFY(fixture.sessions->GetSessions().isEmpty());
}


void CAccountSignInTest::testBrowser_EndsWithSessionUserAndProvider()
{
	CSignInFixture fixture;
	Login::LoginResult result;
	const QByteArray cookie = fixture.SignIn(QStringLiteral("alice"), result);
	QVERIFY(fixture.IsSignedIn(cookie));

	fixture.externalLogin->m_isRequired = true;
	QVERIFY(!fixture.IsSignedIn(cookie));
	fixture.externalLogin->m_isRequired = false;
	QVERIFY(fixture.IsSignedIn(cookie));

	fixture.AddUser("alice", QStringLiteral("Alice Adams"), QStringLiteral("alice@corp.example"), false);
	QVERIFY(!fixture.IsSignedIn(cookie));
	fixture.AddUser("alice", QStringLiteral("Alice Adams"), QStringLiteral("alice@corp.example"));
	QVERIFY(fixture.IsSignedIn(cookie));

	// A new password and the administrator close the sessions of the user
	QCOMPARE(fixture.sessions->GetSessions().size(), 1);
	QVERIFY(fixture.sessions->RemoveSession(fixture.sessions->GetSessions().first()));
	QVERIFY(!fixture.IsSignedIn(cookie));

	QByteArray loginId;
	const QUrl url = fixture.Begin(loginId);
	QVERIFY(fixture.Post(url, {{"action", "continue"}}, cookie).text.contains(QStringLiteral("Sign-in failed")));
	QCOMPARE(fixture.controller->TakeLoginResult(loginId).status, Login::LS_PENDING);
}


void CAccountSignInTest::testBrowser_EndsWithSignOutInApplication()
{
	CSignInFixture fixture;
	Login::LoginResult result;
	const QByteArray cookie = fixture.SignIn(QStringLiteral("alice"), result);
	QVERIFY(fixture.controller->RegisterSession("client", result, QDateTime()));

	QVERIFY(fixture.controller->EndSession("another").isEmpty());
	QVERIFY(fixture.IsSignedIn(cookie));

	QVERIFY(fixture.controller->EndSession("client").isEmpty());
	QVERIFY(!fixture.IsSignedIn(cookie));
	QVERIFY(fixture.sessions->GetSessions().isEmpty());
}


void CAccountSignInTest::testBrowser_UnknownKeyCannotContinue()
{
	CSignInFixture fixture;

	QByteArray loginId;
	const QUrl url = fixture.Begin(loginId);
	QVERIFY(fixture.Post(url, {{"action", "continue"}}).text.contains(QStringLiteral("Sign-in failed")));
	QVERIFY(fixture.Post(url, {{"action", "continue"}}, "ImtAccount=foreign").text.contains(QStringLiteral("Sign-in failed")));
	QCOMPARE(fixture.controller->TakeLoginResult(loginId).status, Login::LS_PENDING);
}


void CAccountSignInTest::testSecondFactorRetryIsLimited()
{
	CSignInFixture fixture;

	QByteArray loginId;
	const QUrl url = fixture.Begin(loginId);
	fixture.Post(url, {{"login", "alice"}, {"password", s_password}});

	// The caller counts the returns: a login cannot be kept open by asking again
	int returnCount = 0;
	for (int i = 0; i < 10; ++i){
		Login::LoginResult result = fixture.controller->TakeLoginResult(loginId);
		if (result.status != Login::LS_SIGNED_IN){
			break;
		}

		++result.secondFactorAttempts;
		if (fixture.controller->ReturnLoginResult(loginId, result)){
			++returnCount;
		}
	}

	QCOMPARE(returnCount, 4);
	QCOMPARE(fixture.controller->TakeLoginResult(loginId).status, Login::LS_UNKNOWN);
}


I_ADD_TEST(CAccountSignInTest);


