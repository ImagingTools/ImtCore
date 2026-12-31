// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauth/CAccountLoginControllerComp.h>


// Qt includes
#include <QtCore/QCryptographicHash>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QMutexLocker>
#include <QtCore/QRandomGenerator>
#include <QtCore/QUrl>
#include <QtCore/QUrlQuery>
#include <QtNetwork/QHostAddress>

// ImtCore includes
#include <imtauth/IUserInfo.h>


namespace imtauth
{


namespace
{


constexpr int		s_maxPendingLogins			= 10000;
constexpr qint64	s_cleanupIntervalSecs		= 60;
constexpr int		s_maxSecondFactorAttempts	= 5;
constexpr qint64	s_secondFactorTimeoutSecs	= 300;

// Kinds of their own: the records may share a table with those of the external providers
const QByteArray s_loginKind = QByteArrayLiteral("AccountLogin");
const QByteArray s_browserKind = QByteArrayLiteral("AccountBrowser");
const QByteArray s_sessionKind = QByteArrayLiteral("AccountSession");
const QByteArray s_loginPrefix = QByteArrayLiteral("accountlogin:");
const QByteArray s_browserPrefix = QByteArrayLiteral("accountbrowser:");
const QByteArray s_sessionPrefix = QByteArrayLiteral("accountsession:");


/**
	The secrets of the applications and browsers are stored as hashes only.
*/
QByteArray ToHash(const QByteArray& data)
{
	return QCryptographicHash::hash(data, QCryptographicHash::Sha256).toHex();
}


} // namespace


const QByteArray CAccountLoginControllerComp::s_providerType = QByteArrayLiteral("Account");


// public methods

// reimplemented (imtauth::IExternalLoginController)

IExternalLoginController::Providers CAccountLoginControllerComp::GetProviders() const
{
	Providers retVal;

	if (!GetSignInUrl().isEmpty()){
		ProviderInfo provider;
		provider.id = *m_providerIdAttrPtr;
		provider.type = s_providerType;
		provider.name = *m_providerNameAttrPtr;
		if (provider.name.isEmpty() && m_applicationInfoCompPtr.IsValid()){
			provider.name = m_applicationInfoCompPtr->GetApplicationAttribute(ibase::IApplicationInfo::AA_APPLICATION_NAME);
		}

		retVal.append(provider);
	}

	if (m_externalLoginControllerCompPtr.IsValid()){
		retVal += m_externalLoginControllerCompPtr->GetProviders();
	}

	return retVal;
}


bool CAccountLoginControllerComp::BeginLogin(
			const QByteArray& providerId,
			const QByteArray& productId,
			const QByteArray& linkUserId,
			QByteArray& loginId,
			QString& authorizationUrl,
			QString& errorMessage) const
{
	if (!IsOwnProvider(providerId)){
		if (!m_externalLoginControllerCompPtr.IsValid()){
			errorMessage = QStringLiteral("Unknown sign-in provider '%1'").arg(QString::fromUtf8(providerId));

			return false;
		}

		return m_externalLoginControllerCompPtr->BeginLogin(providerId, productId, linkUserId, loginId, authorizationUrl, errorMessage);
	}

	QUrl url(GetSignInUrl());
	if (url.isEmpty()){
		errorMessage = QStringLiteral("The sign-in in the browser is not configured");

		return false;
	}

	// The account of this server is the user itself, there is nothing to link
	if (!linkUserId.isEmpty()){
		errorMessage = QStringLiteral("Accounts of this server cannot be linked");

		return false;
	}

	RemoveExpiredRecords();

	const int pendingCount = m_recordStore.GetCount(s_loginKind);
	if (pendingCount < 0 || pendingCount >= s_maxPendingLogins){
		errorMessage = QStringLiteral("Too many sign-in requests. Please try again later.");
		SendWarningMessage(0, pendingCount < 0 ? QStringLiteral("The pending sign-ins cannot be counted") : errorMessage);

		return false;
	}

	LoginResult result;
	result.status = LS_PENDING;
	result.productId = productId;
	result.providerId = providerId;

	const QByteArray state = CreateRandomString();
	const QByteArray newLoginId = CreateRandomString();

	CExternalLoginRecord record;
	record.SetId(s_loginPrefix + ToHash(newLoginId));
	record.SetKind(s_loginKind);
	record.SetLookupKey(ToHash(state));
	record.SetExpiresAt(QDateTime::currentDateTimeUtc().addSecs(*m_loginTimeoutAttrPtr));
	record.SetData(SerializeResult(result));
	if (!m_recordStore.Insert(record)){
		errorMessage = QStringLiteral("The sign-in cannot start at the moment. Please try again later.");
		SendErrorMessage(0, QStringLiteral("The pending sign-in cannot be stored"));

		return false;
	}

	QUrlQuery query(url);
	query.addQueryItem(QStringLiteral("state"), QString::fromLatin1(state));
	url.setQuery(query);

	loginId = newLoginId;
	authorizationUrl = url.toString(QUrl::FullyEncoded);

	return true;
}


IExternalLoginController::LoginResult CAccountLoginControllerComp::TakeLoginResult(const QByteArray& loginId) const
{
	if (loginId.isEmpty()){
		return LoginResult();
	}

	const QByteArray recordId = s_loginPrefix + ToHash(loginId);

	CExternalLoginRecord record;
	bool isRead = true;
	if (!m_recordStore.Get(recordId, record, &isRead)){
		if (isRead && m_externalLoginControllerCompPtr.IsValid()){
			return m_externalLoginControllerCompPtr->TakeLoginResult(loginId);
		}

		return LoginResult();
	}

	LoginResult result;
	if (record.GetKind() != s_loginKind || !DeserializeResult(record.GetData(), result)){
		return LoginResult();
	}

	if (result.status == LS_PENDING){
		return result;
	}

	// A finished result is handed out once: only the caller that removes the record gets it
	if (!m_recordStore.Take(recordId, record) || !DeserializeResult(record.GetData(), result)){
		return LoginResult();
	}

	return result;
}


IExternalLoginController::LinkedAccounts CAccountLoginControllerComp::GetLinkedAccounts(const QByteArray& userId) const
{
	return m_externalLoginControllerCompPtr.IsValid() ? m_externalLoginControllerCompPtr->GetLinkedAccounts(userId) : LinkedAccounts();
}


bool CAccountLoginControllerComp::UnlinkAccount(const QByteArray& userId, const QByteArray& providerId, QString& errorMessage) const
{
	if (!m_externalLoginControllerCompPtr.IsValid()){
		errorMessage = QStringLiteral("The account is not linked");

		return false;
	}

	return m_externalLoginControllerCompPtr->UnlinkAccount(userId, providerId, errorMessage);
}


IExternalLoginController::ProviderInfo CAccountLoginControllerComp::FindProviderForEmail(const QString& email) const
{
	return m_externalLoginControllerCompPtr.IsValid() ? m_externalLoginControllerCompPtr->FindProviderForEmail(email) : ProviderInfo();
}


IExternalLoginController::ProviderInfo CAccountLoginControllerComp::GetRequiredProviderForEmail(const QString& email) const
{
	return m_externalLoginControllerCompPtr.IsValid() ? m_externalLoginControllerCompPtr->GetRequiredProviderForEmail(email) : ProviderInfo();
}


bool CAccountLoginControllerComp::ReturnLoginResult(const QByteArray& loginId, const LoginResult& result) const
{
	if (!IsOwnProvider(result.providerId)){
		return m_externalLoginControllerCompPtr.IsValid() && m_externalLoginControllerCompPtr->ReturnLoginResult(loginId, result);
	}

	if (loginId.isEmpty() || result.status != LS_SIGNED_IN || result.secondFactorAttempts >= s_maxSecondFactorAttempts){
		return false;
	}

	CExternalLoginRecord record;
	record.SetId(s_loginPrefix + ToHash(loginId));
	record.SetKind(s_loginKind);
	record.SetExpiresAt(QDateTime::currentDateTimeUtc().addSecs(qMin<qint64>(*m_loginTimeoutAttrPtr, s_secondFactorTimeoutSecs)));
	record.SetData(SerializeResult(result));

	return m_recordStore.Insert(record);
}


bool CAccountLoginControllerComp::RegisterSession(const QByteArray& sessionId, const LoginResult& result, const QDateTime& expiresAt) const
{
	if (!IsOwnProvider(result.providerId)){
		return m_externalLoginControllerCompPtr.IsValid() && m_externalLoginControllerCompPtr->RegisterSession(sessionId, result, expiresAt);
	}

	// Without a signed-in browser there is nothing the sign-out has to end
	CExternalLoginRecord browserRecord;
	const QByteArray browserRecordId = result.providerSessionId.toLatin1();
	if (sessionId.isEmpty() || browserRecordId.isEmpty() || !m_recordStore.Get(browserRecordId, browserRecord)){
		return false;
	}

	CExternalLoginRecord record;
	record.SetId(s_sessionPrefix + sessionId);
	record.SetKind(s_sessionKind);
	record.SetExpiresAt(browserRecord.GetExpiresAt());
	record.SetData(browserRecordId);
	if (!m_recordStore.Insert(record)){
		SendWarningMessage(0, QStringLiteral("The session '%1' is not remembered, its sign-out will not end the sign-in of the browser").arg(QString::fromUtf8(sessionId)));

		return false;
	}

	return true;
}


QString CAccountLoginControllerComp::EndSession(const QByteArray& sessionId) const
{
	CExternalLoginRecord record;
	if (!sessionId.isEmpty() && m_recordStore.Take(s_sessionPrefix + sessionId, record)){
		// The sign-in of the browser ends here, there is no page to open for it
		RemoveBrowserSession(record.GetData());

		return QString();
	}

	return m_externalLoginControllerCompPtr.IsValid() ? m_externalLoginControllerCompPtr->EndSession(sessionId) : QString();
}


bool CAccountLoginControllerComp::HandleBackchannelLogout(const QByteArray& logoutToken, QByteArrayList& sessionIds, QString& errorMessage) const
{
	if (!m_externalLoginControllerCompPtr.IsValid()){
		errorMessage = QStringLiteral("No external provider is configured");

		return false;
	}

	return m_externalLoginControllerCompPtr->HandleBackchannelLogout(logoutToken, sessionIds, errorMessage);
}


bool CAccountLoginControllerComp::HandleFrontchannelLogout(
			const QByteArray& browserKey,
			const QString& issuer,
			const QString& providerSessionId,
			QByteArrayList& sessionIds,
			QString& errorMessage) const
{
	if (!m_externalLoginControllerCompPtr.IsValid()){
		errorMessage = QStringLiteral("No external provider is configured");

		return false;
	}

	return m_externalLoginControllerCompPtr->HandleFrontchannelLogout(browserKey, issuer, providerSessionId, sessionIds, errorMessage);
}


IExternalLoginController::AccountSyncResult CAccountLoginControllerComp::SynchronizeAccounts() const
{
	return m_externalLoginControllerCompPtr.IsValid() ? m_externalLoginControllerCompPtr->SynchronizeAccounts() : AccountSyncResult();
}


// reimplemented (imtauth::IExternalLoginCallbackHandler)

bool CAccountLoginControllerComp::HandleCallback(
			const QByteArray& state,
			const QByteArray& code,
			const QString& providerError,
			QString& message,
			QByteArray& browserKey) const
{
	if (!m_externalLoginControllerCompPtr.IsValid()){
		message = QStringLiteral("The sign-in request is unknown or has expired. Please start the sign-in again.");

		return false;
	}

	return m_externalLoginControllerCompPtr->HandleCallback(state, code, providerError, message, browserKey);
}


// reimplemented (imtauth::IAccountSignInController)

QString CAccountLoginControllerComp::GetSignInUrl() const
{
	if (!m_signInUrlParamCompPtr.IsValid() || !m_jwtSessionControllerCompPtr.IsValid()){
		return QString();
	}

	const QString signInUrl = m_signInUrlParamCompPtr->GetText().trimmed();
	const QUrl url(signInUrl, QUrl::StrictMode);
	if (signInUrl.isEmpty() || !url.isValid() || url.host().isEmpty()){
		return QString();
	}

	// The page takes passwords: plain HTTP is accepted on the loopback address only (development, tests)
	const bool isLoopback = url.host() == QStringLiteral("localhost") || QHostAddress(url.host()).isLoopback();
	if (url.scheme() != QStringLiteral("https") && !(url.scheme() == QStringLiteral("http") && isLoopback)){
		return QString();
	}

	return signInUrl;
}


bool CAccountLoginControllerComp::FindSignIn(const QByteArray& state, QByteArray& productId) const
{
	CExternalLoginRecord record;
	LoginResult result;
	if (!FindPendingLogin(state, record) || !DeserializeResult(record.GetData(), result)){
		return false;
	}

	productId = result.productId;

	return true;
}


bool CAccountLoginControllerComp::FindBrowserAccount(const QByteArray& browserKey, BrowserAccount& account) const
{
	BrowserSession session;

	return FindBrowserSession(browserKey, session, account);
}


bool CAccountLoginControllerComp::CompleteSignIn(
			const QByteArray& state,
			const QByteArray& accessToken,
			bool isSecondFactorEntered,
			QByteArray& browserKey,
			QString& message) const
{
	const QByteArray previousBrowserKey = browserKey;
	browserKey.clear();

	RemoveExpiredRecords();

	if (!m_jwtSessionControllerCompPtr.IsValid()){
		message = QStringLiteral("The sign-in in the browser is not configured.");

		return false;
	}

	const QByteArray sessionId = m_jwtSessionControllerCompPtr->GetSessionFromJwt(accessToken);
	const QByteArray userId = m_jwtSessionControllerCompPtr->GetUserFromJwt(accessToken);

	CExternalLoginRecord record;
	if (sessionId.isEmpty() || userId.isEmpty() || !FindPendingLogin(state, record)){
		if (!sessionId.isEmpty()){
			m_jwtSessionControllerCompPtr->RemoveSession(sessionId);
		}

		message = QStringLiteral("The sign-in request is unknown or has expired. Please start the sign-in again.");

		return false;
	}

	LoginResult result;
	result.status = LS_SIGNED_IN;
	result.userId = userId;
	// The sign-in accepts any code of a user without a second factor: only a set up one was checked
	result.isSecondFactorChecked = isSecondFactorEntered && m_mfaManagerCompPtr.IsValid() && m_mfaManagerCompPtr->IsEnrolled(userId);

	// Another account may have used this browser before
	if (!previousBrowserKey.isEmpty()){
		RemoveBrowserSession(s_browserPrefix + ToHash(previousBrowserKey));
	}

	bool isRemembered = false;
	if (*m_browserSessionLifetimeAttrPtr > 0){
		const QByteArray newBrowserKey = CreateRandomString();

		QJsonObject data;
		data.insert(QStringLiteral("userId"), QString::fromUtf8(userId));
		data.insert(QStringLiteral("sessionId"), QString::fromUtf8(sessionId));
		data.insert(QStringLiteral("secondFactor"), result.isSecondFactorChecked);

		CExternalLoginRecord browserRecord;
		browserRecord.SetId(s_browserPrefix + ToHash(newBrowserKey));
		browserRecord.SetKind(s_browserKind);
		browserRecord.SetExpiresAt(QDateTime::currentDateTimeUtc().addSecs(*m_browserSessionLifetimeAttrPtr));
		browserRecord.SetData(QJsonDocument(data).toJson(QJsonDocument::Compact));
		isRemembered = m_recordStore.Insert(browserRecord);
		if (isRemembered){
			browserKey = newBrowserKey;
			result.providerSessionId = QString::fromLatin1(browserRecord.GetId());
		}
		else{
			SendWarningMessage(0, QStringLiteral("The sign-in of the browser cannot be stored, the user will sign in again next time"));
		}
	}

	if (!isRemembered){
		m_jwtSessionControllerCompPtr->RemoveSession(sessionId);
	}

	if (!FinishLogin(record, result)){
		message = QStringLiteral("The sign-in cannot be completed at the moment. Please start the sign-in again.");

		return false;
	}

	message = QStringLiteral("You are signed in. Return to the application to continue.");

	return true;
}


bool CAccountLoginControllerComp::ContinueSignIn(const QByteArray& state, const QByteArray& browserKey, QString& message) const
{
	CExternalLoginRecord record;
	if (!FindPendingLogin(state, record)){
		message = QStringLiteral("The sign-in request is unknown or has expired. Please start the sign-in again.");

		return false;
	}

	BrowserSession session;
	BrowserAccount account;
	if (!FindBrowserSession(browserKey, session, account)){
		message = QStringLiteral("You are no longer signed in in this browser. Please start the sign-in again.");

		return false;
	}

	LoginResult result;
	result.status = LS_SIGNED_IN;
	result.userId = session.userId;
	result.isSecondFactorChecked = session.isSecondFactorChecked;
	result.providerSessionId = QString::fromLatin1(s_browserPrefix + ToHash(browserKey));
	if (!FinishLogin(record, result)){
		message = QStringLiteral("The sign-in cannot be completed at the moment. Please start the sign-in again.");

		return false;
	}

	message = QStringLiteral("You are signed in. Return to the application to continue.");

	return true;
}


bool CAccountLoginControllerComp::CancelSignIn(const QByteArray& state) const
{
	CExternalLoginRecord record;
	if (!FindPendingLogin(state, record)){
		return false;
	}

	LoginResult result;
	result.status = LS_FAILED;
	result.message = QStringLiteral("The sign-in was cancelled.");

	return FinishLogin(record, result);
}


// protected methods

// reimplemented (icomp::CComponentBase)

void CAccountLoginControllerComp::OnComponentCreated()
{
	BaseClass::OnComponentCreated();

	m_recordStore.SetCollection(m_recordCollectionCompPtr.IsValid() ? m_recordCollectionCompPtr.GetPtr() : nullptr);

	if (m_signInUrlParamCompPtr.IsValid() && !m_signInUrlParamCompPtr->GetText().trimmed().isEmpty() && GetSignInUrl().isEmpty()){
		SendErrorMessage(0, QStringLiteral("The sign-in in the browser is off: its URL must be valid and use HTTPS, except on the loopback address"));
	}
}


// private methods

bool CAccountLoginControllerComp::IsOwnProvider(const QByteArray& providerId) const
{
	return !providerId.isEmpty() && providerId == *m_providerIdAttrPtr;
}


bool CAccountLoginControllerComp::FindPendingLogin(const QByteArray& state, CExternalLoginRecord& record) const
{
	if (state.isEmpty()){
		return false;
	}

	const CExternalLoginRecordStore::Records records = m_recordStore.FindByLookupKey(s_loginKind, ToHash(state));
	for (const CExternalLoginRecord& candidate : records){
		LoginResult result;
		if (DeserializeResult(candidate.GetData(), result) && result.status == LS_PENDING){
			record = candidate;

			return true;
		}
	}

	return false;
}


bool CAccountLoginControllerComp::FinishLogin(CExternalLoginRecord record, LoginResult result) const
{
	LoginResult pendingResult;
	if (!DeserializeResult(record.GetData(), pendingResult)){
		return false;
	}

	result.productId = pendingResult.productId;
	result.providerId = pendingResult.providerId;

	record.SetLookupKey(QByteArray());
	record.SetData(SerializeResult(result));
	if (!m_recordStore.Update(record)){
		SendErrorMessage(0, QStringLiteral("The result of a sign-in in the browser cannot be stored"));

		return false;
	}

	return true;
}


bool CAccountLoginControllerComp::FindBrowserSession(const QByteArray& browserKey, BrowserSession& session, BrowserAccount& account) const
{
	CExternalLoginRecord record;
	if (browserKey.isEmpty() || !m_jwtSessionControllerCompPtr.IsValid() ||
				!m_recordStore.Get(s_browserPrefix + ToHash(browserKey), record) || record.GetKind() != s_browserKind){
		return false;
	}

	const QJsonObject data = QJsonDocument::fromJson(record.GetData()).object();
	session.userId = data.value(QStringLiteral("userId")).toString().toUtf8();
	session.sessionId = data.value(QStringLiteral("sessionId")).toString().toUtf8();
	session.isSecondFactorChecked = data.value(QStringLiteral("secondFactor")).toBool();

	// A new password, a disabled account and the administrator close the sessions of a user: the browser is signed out with them
	if (session.userId.isEmpty() || session.sessionId.isEmpty() || !m_jwtSessionControllerCompPtr->ValidateSession(session.sessionId)){
		return false;
	}

	imtbase::IObjectCollection::DataPtr dataPtr;
	if (!m_userCollectionCompPtr.IsValid() || !m_userCollectionCompPtr->GetObjectData(session.userId, dataPtr)){
		return false;
	}

	const IUserInfo* userInfoPtr = dynamic_cast<const IUserInfo*>(dataPtr.GetPtr());
	if (userInfoPtr == nullptr || !userInfoPtr->IsEnabled()){
		return false;
	}

	// The organization of the user may have been given a provider of its own meanwhile
	if (!userInfoPtr->IsAdmin() && !GetRequiredProviderForEmail(userInfoPtr->GetMail()).id.isEmpty()){
		return false;
	}

	account.userId = session.userId;
	account.login = QString::fromUtf8(userInfoPtr->GetId());
	account.name = userInfoPtr->GetName();

	return true;
}


void CAccountLoginControllerComp::RemoveBrowserSession(const QByteArray& recordId) const
{
	CExternalLoginRecord record;
	if (!recordId.startsWith(s_browserPrefix) || !m_recordStore.Take(recordId, record)){
		return;
	}

	const QByteArray sessionId = QJsonDocument::fromJson(record.GetData()).object().value(QStringLiteral("sessionId")).toString().toUtf8();
	if (!sessionId.isEmpty() && m_jwtSessionControllerCompPtr.IsValid()){
		// Already closed, e.g. by the administrator, is not an error
		m_jwtSessionControllerCompPtr->RemoveSession(sessionId);
	}
}


void CAccountLoginControllerComp::RemoveExpiredRecords() const
{
	const QDateTime now = QDateTime::currentDateTimeUtc();
	{
		// At most once a minute: expired records are never returned, the cleanup only frees their space
		QMutexLocker locker(&m_cleanupMutex);
		if (m_lastCleanup.isValid() && m_lastCleanup.addSecs(s_cleanupIntervalSecs) > now){
			return;
		}

		m_lastCleanup = now;
	}

	m_recordStore.RemoveExpired(s_loginKind);
	m_recordStore.RemoveExpired(s_browserKind);
	m_recordStore.RemoveExpired(s_sessionKind);
}


// private static methods

QByteArray CAccountLoginControllerComp::SerializeResult(const LoginResult& result)
{
	QJsonObject data;
	data.insert(QStringLiteral("status"), int(result.status));
	data.insert(QStringLiteral("userId"), QString::fromUtf8(result.userId));
	data.insert(QStringLiteral("productId"), QString::fromUtf8(result.productId));
	data.insert(QStringLiteral("message"), result.message);
	data.insert(QStringLiteral("providerId"), QString::fromUtf8(result.providerId));
	data.insert(QStringLiteral("providerSessionId"), result.providerSessionId);
	data.insert(QStringLiteral("secondFactor"), result.isSecondFactorChecked);
	data.insert(QStringLiteral("secondFactorAttempts"), result.secondFactorAttempts);

	return QJsonDocument(data).toJson(QJsonDocument::Compact);
}


bool CAccountLoginControllerComp::DeserializeResult(const QByteArray& data, LoginResult& result)
{
	const QJsonDocument document = QJsonDocument::fromJson(data);
	if (!document.isObject()){
		return false;
	}

	const QJsonObject object = document.object();
	const int status = object.value(QStringLiteral("status")).toInt(LS_UNKNOWN);
	if (status <= LS_UNKNOWN || status > LS_FAILED){
		return false;
	}

	result = LoginResult();
	result.status = LoginStatus(status);
	result.userId = object.value(QStringLiteral("userId")).toString().toUtf8();
	result.productId = object.value(QStringLiteral("productId")).toString().toUtf8();
	result.message = object.value(QStringLiteral("message")).toString();
	result.providerId = object.value(QStringLiteral("providerId")).toString().toUtf8();
	result.providerSessionId = object.value(QStringLiteral("providerSessionId")).toString();
	result.isSecondFactorChecked = object.value(QStringLiteral("secondFactor")).toBool();
	result.secondFactorAttempts = object.value(QStringLiteral("secondFactorAttempts")).toInt();

	return true;
}


QByteArray CAccountLoginControllerComp::CreateRandomString()
{
	quint32 randomData[8];
	QRandomGenerator::system()->fillRange(randomData);

	return QByteArray(reinterpret_cast<const char*>(randomData), sizeof(randomData))
				.toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals);
}


} // namespace imtauth


