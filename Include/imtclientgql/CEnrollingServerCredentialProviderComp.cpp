// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtclientgql/CEnrollingServerCredentialProviderComp.h>


// Qt includes
#include <QtCore/QCryptographicHash>
#include <QtCore/QMutexLocker>
#include <QtCore/QRandomGenerator>
#include <QtCore/QSysInfo>
#include <QtCore/QUuid>

// ACF includes
#include <istd/CChangeNotifier.h>

// ImtCore includes
#include <imtclientgql/imtclientgql.h>
#include <imtgql/CGqlRequest.h>
#include <GeneratedFiles/imtauthsdl/SDL/1.0/CPP/ServerTokens.h>


namespace imtclientgql
{


// A server that waits for its authorization asks more often: its users wait too
static const int s_waitingPollInterval = 10 * 1000;

// Many refusals come together: they are one question
static const int s_minCheckInterval = 2 * 1000;


// public methods

// reimplemented (imtclientgql::IServerCredentialProvider)

QByteArray CEnrollingServerCredentialProviderComp::GetServerToken() const
{
	QMutexLocker locker(&m_mutex);

	return m_token;
}


IServerCredentialProvider::AuthorizationStatus CEnrollingServerCredentialProviderComp::GetAuthorizationStatus() const
{
	QMutexLocker locker(&m_mutex);

	return m_authorizationStatus;
}


void CEnrollingServerCredentialProviderComp::CheckAuthorization()
{
	QMetaObject::invokeMethod(this, &CEnrollingServerCredentialProviderComp::CheckNow, Qt::QueuedConnection);
}


// protected methods

// reimplemented (icomp::CComponentBase)

void CEnrollingServerCredentialProviderComp::OnComponentCreated()
{
	BaseClass::OnComponentCreated();

	m_requestTimer.setSingleShot(true);
	connect(&m_requestTimer, &QTimer::timeout, this, &CEnrollingServerCredentialProviderComp::SendRequest);

	// An auto instance is created before QCoreApplication: the store and the request wait for the event loop
	QMetaObject::invokeMethod(this, &CEnrollingServerCredentialProviderComp::SendRequest, Qt::QueuedConnection);
}


void CEnrollingServerCredentialProviderComp::OnComponentDestroyed()
{
	m_requestTimer.stop();

	BaseClass::OnComponentDestroyed();
}


// private methods

QByteArray CEnrollingServerCredentialProviderComp::GetSecretName(const char* key) const
{
	return QByteArrayLiteral("server-link/") + (*m_serverProductIdAttrPtr).toLower() + '/' + key;
}


bool CEnrollingServerCredentialProviderComp::LoadIdentity()
{
	if (m_isIdentityLoaded){
		return true;
	}

	QByteArray instanceId;
	QByteArray secret;
	QByteArray token;
	imtcrypt::ISecretStore::ReadResult instanceResult = m_secretStoreCompPtr->GetSecret(GetSecretName("instance-id"), instanceId);
	imtcrypt::ISecretStore::ReadResult secretResult = m_secretStoreCompPtr->GetSecret(GetSecretName("secret"), secret);
	const imtcrypt::ISecretStore::ReadResult tokenResult = m_secretStoreCompPtr->GetSecret(GetSecretName("token"), token);
	if (instanceResult == imtcrypt::ISecretStore::RR_UNAVAILABLE
				|| secretResult == imtcrypt::ISecretStore::RR_UNAVAILABLE
				|| tokenResult == imtcrypt::ISecretStore::RR_UNAVAILABLE){
		return false;
	}

	// The first start: the identity is created once, a parallel start of the same installation keeps the first one
	if (instanceResult == imtcrypt::ISecretStore::RR_NOT_FOUND || secretResult == imtcrypt::ISecretStore::RR_NOT_FOUND){
		QByteArray randomBytes(32, Qt::Uninitialized);
		QRandomGenerator::system()->fillRange(reinterpret_cast<quint32*>(randomBytes.data()), randomBytes.size() / int(sizeof(quint32)));

		m_secretStoreCompPtr->AddSecret(GetSecretName("instance-id"), QUuid::createUuid().toByteArray(QUuid::WithoutBraces));
		m_secretStoreCompPtr->AddSecret(GetSecretName("secret"), randomBytes.toHex());

		instanceResult = m_secretStoreCompPtr->GetSecret(GetSecretName("instance-id"), instanceId);
		secretResult = m_secretStoreCompPtr->GetSecret(GetSecretName("secret"), secret);
		if (instanceResult != imtcrypt::ISecretStore::RR_FOUND || secretResult != imtcrypt::ISecretStore::RR_FOUND){
			return false;
		}

		// A token without its identity belongs to nobody
		token.clear();
		m_secretStoreCompPtr->RemoveSecret(GetSecretName("token"));
	}

	{
		QMutexLocker locker(&m_mutex);

		m_instanceId = instanceId;
		m_secret = secret;
		m_isIdentityLoaded = true;
		if (m_token == token){
			return true;
		}

		m_token = token;
	}

	// The stored token is known only now: its users may have started without it
	istd::CChangeNotifier notifier(this);

	return true;
}


QString CEnrollingServerCredentialProviderComp::GetInstanceName() const
{
	return QString::fromUtf8(GetInstallationClientId(m_instanceNameCompPtr.IsValid() ? m_instanceNameCompPtr->GetText() : QString()));
}


void CEnrollingServerCredentialProviderComp::CheckNow()
{
	// Not scheduled: a request is under way
	if (!m_requestTimer.isActive()){
		return;
	}

	// A server known as not authorized is asked about often enough
	if (GetAuthorizationStatus() == AS_NOT_AUTHORIZED){
		return;
	}

	const int delay = int(qMax<qint64>(0, s_minCheckInterval - m_lastRequestClock.elapsed()));
	if (delay < m_requestTimer.remainingTime()){
		m_requestTimer.start(delay);
	}
}


void CEnrollingServerCredentialProviderComp::SendRequest()
{
	m_lastRequestClock.start();

	const QString serverProductId = QString::fromUtf8(*m_serverProductIdAttrPtr);

	// A product that keeps no secrets works without a token, with a receiver that takes servers without tokens
	if (!m_secretStoreCompPtr.IsValid()){
		SendWarningMessage(0, QStringLiteral("This server has no secret store: it does not register at %1 and sends no server token").arg(serverProductId), "CEnrollingServerCredentialProviderComp");

		return;
	}

	if (!LoadIdentity()){
		if (m_lastError.isEmpty()){
			m_lastError = QStringLiteral("The secret store cannot be read");
			SendErrorMessage(0, QStringLiteral("The secret store of this server cannot be read: this server does not register at %1").arg(serverProductId), "CEnrollingServerCredentialProviderComp");
		}

		ScheduleRequest();

		return;
	}

	// Another server sharing the store may have stored a newer token: both go on with it
	QByteArray storedToken;
	if (m_secretStoreCompPtr->GetSecret(GetSecretName("token"), storedToken) == imtcrypt::ISecretStore::RR_FOUND && !storedToken.isEmpty()){
		QMutexLocker locker(&m_mutex);

		m_token = storedToken;
	}

	sdl::V1_0::imtauth::RequestServerEnrollmentRequestArguments arguments;
	arguments.input.emplace();
	{
		QMutexLocker locker(&m_mutex);

		arguments.input->instanceId = m_instanceId;
		arguments.input->secret = QString::fromUtf8(m_secret);
		arguments.input->tokenHash = m_token.isEmpty()
					? QString()
					: QString::fromLatin1(QCryptographicHash::hash(m_token, QCryptographicHash::Sha256).toHex());
	}
	arguments.input->productId = *m_productIdAttrPtr;
	arguments.input->instanceName = GetInstanceName();
	arguments.input->hostName = QSysInfo::machineHostName();
	if (m_applicationInfoCompPtr.IsValid()){
		arguments.input->productName = m_applicationInfoCompPtr->GetApplicationAttribute(ibase::IApplicationInfo::AA_PRODUCT_NAME);
		arguments.input->productVersion = m_applicationInfoCompPtr->GetApplicationAttribute(ibase::IApplicationInfo::AA_MAIN_VERSION);
	}

	if (m_productNameAttrPtr.IsValid() && !(*m_productNameAttrPtr).isEmpty()){
		arguments.input->productName = *m_productNameAttrPtr;
	}

	imtgql::CGqlRequest request;
	if (!sdl::V1_0::imtauth::CRequestServerEnrollmentGqlRequest::SetupGqlRequest(request, arguments)){
		ScheduleRequest();

		return;
	}

	m_asyncClientCompPtr->SendModelRequest<sdl::V1_0::imtauth::CRequestServerEnrollmentPayload>(request).then(this, [this](const GqlModelResult<sdl::V1_0::imtauth::CRequestServerEnrollmentPayload>& result){
		OnRequestFinished(result);
	});
}


void CEnrollingServerCredentialProviderComp::OnRequestFinished(const GqlModelResult<sdl::V1_0::imtauth::CRequestServerEnrollmentPayload>& result)
{
	const QString serverProductId = QString::fromUtf8(*m_serverProductIdAttrPtr);

	// Not answered: the token is kept, the remote server tells whether it still works
	if (result.errorCategory != IAsyncGqlClient::EC_NONE){
		// Told once: the server asks again and again while it is not reachable
		if (result.errorMessage != m_lastError){
			m_lastError = result.errorMessage;
			SendErrorMessage(0, QStringLiteral("%1 did not answer the registration of this server: %2").arg(serverProductId, result.errorMessage), "CEnrollingServerCredentialProviderComp");
		}

		ScheduleRequest();

		return;
	}

	m_lastError.clear();

	const QString status = result.model.status.HasValue() ? QString(*result.model.status) : QString();
	const QByteArray token = result.model.token.HasValue() ? QByteArray(*result.model.token) : QByteArray();
	const QString clientProductId = result.model.clientProductId.HasValue() ? QString::fromUtf8(*result.model.clientProductId) : QString();
	const QString verificationCode = result.model.verificationCode.HasValue() ? QString(*result.model.verificationCode) : QString();
	const bool areTokensEnabled = !result.model.serverTokensEnabled.HasValue() || *result.model.serverTokensEnabled;
	const QByteArrayList scopes = result.model.scopes.HasValue() ? result.model.scopes->ToList() : QByteArrayList();

	const AuthorizationStatus authorizationStatus = (status == QStringLiteral("Authorized") || !areTokensEnabled) ? AS_AUTHORIZED : AS_NOT_AUTHORIZED;
	bool isAuthorizationChanged = false;
	{
		QMutexLocker locker(&m_mutex);

		isAuthorizationChanged = m_authorizationStatus != authorizationStatus
					&& (m_authorizationStatus == AS_NOT_AUTHORIZED || authorizationStatus == AS_NOT_AUTHORIZED);
		m_authorizationStatus = authorizationStatus;
	}

	// A token is sent only where it is taken: a receiver that takes servers without tokens refuses their sessions with one
	bool isTokenChanged = false;
	if (status == QStringLiteral("Authorized") && areTokensEnabled){
		if (!token.isEmpty()){
			isTokenChanged = SetToken(token);
		}
	}
	else{
		isTokenChanged = SetToken(QByteArray());
	}

	// The subscriptions the receiver ended for the former permissions of the same token are registered again
	const bool areScopesChanged = m_areScopesKnown && scopes != m_scopes;
	m_scopes = scopes;
	m_areScopesKnown = true;
	if ((areScopesChanged || isAuthorizationChanged) && !isTokenChanged){
		istd::CChangeNotifier notifier(this);
	}

	if (status != m_lastStatus){
		m_lastStatus = status;
		if (status == QStringLiteral("Authorized")){
			SendInfoMessage(0, QStringLiteral("%1 authorized this server as '%2'").arg(serverProductId, clientProductId), "CEnrollingServerCredentialProviderComp");
		}
		else if (status == QStringLiteral("Rejected")){
			SendErrorMessage(0, QStringLiteral("%1 rejected this server as '%2'").arg(serverProductId, clientProductId), "CEnrollingServerCredentialProviderComp");
		}
		else{
			SendWarningMessage(0, QStringLiteral("This server waits for an administrator of %1 to authorize it as '%2' (%3). Verification code: %4")
						.arg(serverProductId, clientProductId, GetInstanceName(), verificationCode),
						"CEnrollingServerCredentialProviderComp");
		}
	}

	ScheduleRequest();
}


bool CEnrollingServerCredentialProviderComp::SetToken(const QByteArray& token)
{
	{
		QMutexLocker locker(&m_mutex);
		if (m_token == token){
			return false;
		}

		m_token = token;
	}

	istd::CChangeNotifier notifier(this);

	const bool isStored = token.isEmpty()
				? m_secretStoreCompPtr->RemoveSecret(GetSecretName("token"))
				: m_secretStoreCompPtr->SetSecret(GetSecretName("token"), token);
	if (!isStored){
		SendErrorMessage(0, QStringLiteral("The token for %1 could not be stored: after a restart this server gets a new one").arg(QString::fromUtf8(*m_serverProductIdAttrPtr)), "CEnrollingServerCredentialProviderComp");
	}

	return true;
}


void CEnrollingServerCredentialProviderComp::ScheduleRequest()
{
	// In every state: a waiting or rejected server gets its token, an authorized one learns that it was rejected or removed
	const int pollInterval = qMax(1000, *m_pollIntervalAttrPtr);
	m_requestTimer.start(GetAuthorizationStatus() == AS_NOT_AUTHORIZED ? qMin(pollInterval, s_waitingPollInterval) : pollInterval);
}


} // namespace imtclientgql


