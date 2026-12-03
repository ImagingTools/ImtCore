// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtclientgql/CEnrollingServerCredentialProviderComp.h>


// Qt includes
#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QMutexLocker>
#include <QtCore/QRandomGenerator>
#include <QtCore/QSaveFile>
#include <QtCore/QStandardPaths>

// ImtCore includes
#include <imtclientgql/imtclientgql.h>
#include <imtgql/CGqlRequest.h>
#include <GeneratedFiles/imtauthsdl/SDL/1.0/CPP/ServerTokens.h>


namespace imtclientgql
{


// A server with a token asks now and then: it learns so that it was rejected
static const int s_approvedCheckInterval = 5 * 60 * 1000;


// public methods

// reimplemented (imtclientgql::IServerCredentialProvider)

QByteArray CEnrollingServerCredentialProviderComp::GetServerToken() const
{
	QMutexLocker locker(&m_mutex);

	return m_token;
}


// protected methods

// reimplemented (icomp::CComponentBase)

void CEnrollingServerCredentialProviderComp::OnComponentCreated()
{
	BaseClass::OnComponentCreated();

	// Read once and removed: the processes this server starts must not inherit the token
	const QByteArray variableName = GetServerCredentialVariableName(*m_serverProductIdAttrPtr);
	const QByteArray environmentToken = qgetenv(variableName.constData());
	qunsetenv(variableName.constData());
	if (!environmentToken.isEmpty()){
		QMutexLocker locker(&m_mutex);
		m_token = environmentToken;
		m_isEnvironmentToken = true;

		return;
	}

	// An auto instance is created before QCoreApplication, the request must not be sent that early
	QMetaObject::invokeMethod(this, [this](){
		// The data directory is known only with the application name
		Load();

		SendInfoMessage(0, QStringLiteral("This server asks %1 to connect it as '%2-%3'")
					.arg(QString::fromUtf8(*m_serverProductIdAttrPtr), QString::fromUtf8(*m_productIdAttrPtr), QString::fromUtf8(GetClientId())),
					"CEnrollingServerCredentialProviderComp");

		m_requestTimer.setSingleShot(true);
		connect(&m_requestTimer, &QTimer::timeout, this, &CEnrollingServerCredentialProviderComp::SendRequest);

		SendRequest();
	}, Qt::QueuedConnection);
}


void CEnrollingServerCredentialProviderComp::OnComponentDestroyed()
{
	m_requestTimer.stop();

	BaseClass::OnComponentDestroyed();
}


// private methods

QString CEnrollingServerCredentialProviderComp::GetFilePath() const
{
	const QString fileName = QString::fromUtf8(*m_serverProductIdAttrPtr) + QStringLiteral("ServerCredential.json");

	return QDir(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)).filePath(fileName);
}


void CEnrollingServerCredentialProviderComp::Load()
{
	QMutexLocker locker(&m_mutex);

	QFile file(GetFilePath());
	if (file.open(QIODevice::ReadOnly)){
		const QJsonObject object = QJsonDocument::fromJson(file.readAll()).object();
		m_secret = object.value("Secret").toString().toUtf8();
		m_token = object.value("Token").toString().toUtf8();
		m_clientId = object.value("ClientId").toString().toUtf8();
	}

	if (m_secret.isEmpty()){
		QByteArray randomBytes(32, Qt::Uninitialized);
		QRandomGenerator::system()->fillRange(reinterpret_cast<quint32*>(randomBytes.data()), randomBytes.size() / int(sizeof(quint32)));
		m_secret = randomBytes.toHex();
		m_token.clear();

		Save();
	}
}


void CEnrollingServerCredentialProviderComp::Save() const
{
	QJsonObject object;
	object.insert("Secret", QString::fromUtf8(m_secret));
	object.insert("Token", QString::fromUtf8(m_token));
	object.insert("ClientId", QString::fromUtf8(m_clientId));

	const QString filePath = GetFilePath();
	QDir().mkpath(QFileInfo(filePath).absolutePath());

	QSaveFile file(filePath);
	if (!file.open(QIODevice::WriteOnly) || file.write(QJsonDocument(object).toJson()) < 0 || !file.commit()){
		SendErrorMessage(0, QStringLiteral("Unable to write the credential for %1 to '%2'").arg(QString::fromUtf8(*m_serverProductIdAttrPtr), filePath), "CEnrollingServerCredentialProviderComp");

		return;
	}

	QFile::setPermissions(filePath, QFileDevice::ReadOwner | QFileDevice::WriteOwner);
}


QByteArray CEnrollingServerCredentialProviderComp::GetClientId() const
{
	return GetInstallationClientId(m_clientIdCompPtr.IsValid() ? m_clientIdCompPtr->GetText() : QString());
}


void CEnrollingServerCredentialProviderComp::SendRequest()
{
	const QByteArray clientId = GetClientId();
	if (clientId.isEmpty()){
		if (m_lastError.isEmpty()){
			m_lastError = QStringLiteral("No client ID is set");
			SendErrorMessage(0, QStringLiteral("No client ID is set: this server does not ask %1 to connect it").arg(QString::fromUtf8(*m_serverProductIdAttrPtr)), "CEnrollingServerCredentialProviderComp");
		}

		ScheduleRequest();

		return;
	}

	sdl::V1_0::imtauth::RequestServerEnrollmentRequestArguments arguments;
	arguments.input.emplace();
	{
		QMutexLocker locker(&m_mutex);

		// A new client ID is a new server there: it is approved anew
		if (!m_token.isEmpty() && m_clientId != clientId){
			m_token.clear();
			m_clientId = clientId;
			Save();
		}

		arguments.input->secret = QString::fromUtf8(m_secret);
		arguments.input->hasToken = !m_token.isEmpty();
	}
	arguments.input->productId = *m_productIdAttrPtr;
	arguments.input->clientId = clientId;
	if (m_productNameAttrPtr.IsValid()){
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

	if (result.errorCategory != IAsyncGqlClient::EC_NONE){
		// Told once: the server asks again and again while it is not reachable
		if (result.errorMessage != m_lastError){
			m_lastError = result.errorMessage;
			SendErrorMessage(0, QStringLiteral("%1 did not answer the request to connect this server: %2").arg(serverProductId, result.errorMessage), "CEnrollingServerCredentialProviderComp");
		}

		ScheduleRequest();

		return;
	}

	m_lastError.clear();

	const QString status = result.model.status.HasValue() ? QString(*result.model.status) : QString();
	const QByteArray token = result.model.token.HasValue() ? QByteArray(*result.model.token) : QByteArray();
	const QString clientProductId = result.model.clientProductId.HasValue() ? QString::fromUtf8(*result.model.clientProductId) : QString();

	{
		QMutexLocker locker(&m_mutex);

		if (status == QStringLiteral("Approved") && !token.isEmpty()){
			m_token = token;
			m_clientId = GetClientId();
			Save();
		}
		else if (status != QStringLiteral("Approved") && !m_token.isEmpty()){
			m_token.clear();
			Save();
		}
	}

	if (status != m_lastStatus){
		m_lastStatus = status;
		if (status == QStringLiteral("Approved")){
			SendInfoMessage(0, QStringLiteral("%1 approved this server as '%2'").arg(serverProductId, clientProductId), "CEnrollingServerCredentialProviderComp");
		}
		else if (status == QStringLiteral("Rejected")){
			SendErrorMessage(0, QStringLiteral("%1 rejected this server as '%2'").arg(serverProductId, clientProductId), "CEnrollingServerCredentialProviderComp");
		}
		else{
			SendInfoMessage(0, QStringLiteral("This server waits for an administrator of %1 to approve it as '%2'").arg(serverProductId, clientProductId), "CEnrollingServerCredentialProviderComp");
		}
	}

	ScheduleRequest();
}


void CEnrollingServerCredentialProviderComp::ScheduleRequest()
{
	const bool hasToken = !GetServerToken().isEmpty();
	const int pollInterval = m_pollIntervalAttrPtr.IsValid() ? qMax(1000, *m_pollIntervalAttrPtr) : 30000;

	m_requestTimer.start(hasToken ? s_approvedCheckInterval : pollInterval);
}


} // namespace imtclientgql


