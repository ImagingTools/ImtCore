// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtcom/CVaultTransitKeyWrapperComp.h>


// Qt includes
#include <QtCore/QCryptographicHash>
#include <QtCore/QEventLoop>
#include <QtCore/QFile>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QThread>
#include <QtCore/QTimer>
#include <QtNetwork/QNetworkAccessManager>
#include <QtNetwork/QNetworkReply>
#include <QtNetwork/QNetworkRequest>
#include <QtNetwork/QSslCertificate>
#include <QtNetwork/QSslConfiguration>


namespace imtcom
{


namespace
{


const unsigned char s_formatVersion = 4;


void Wipe(QByteArray& data)
{
	if (!data.isEmpty()){
		data.fill('\0');
	}

	data.clear();
}


QByteArray GetWrapContext(const QByteArray& context)
{
	return QByteArrayLiteral("imtcore-wrap/v1/") + context;
}


// Requests run in a thread of their own; the network manager lives there. Neither is ever deleted: deleting them at
// process exit can run after Qt's thread infrastructure is gone.
QNetworkAccessManager* s_networkManagerPtr = nullptr;


/**
	Object in the network thread that requests are queued to. The calling thread waits without running its own events,
	so nothing re-enters a secret store that holds its lock during a request.
*/
QObject* GetNetworkContext()
{
	static QObject* s_contextPtr = [](){
		QThread* threadPtr = new QThread;
		threadPtr->setObjectName(QStringLiteral("VaultTransitNetwork"));
		QObject* contextPtr = new QObject;
		contextPtr->moveToThread(threadPtr);
		threadPtr->start();

		return contextPtr;
	}();

	return s_contextPtr;
}


} // namespace


CVaultTransitKeyWrapperComp::CVaultTransitKeyWrapperComp()
	:m_isKeyChecked(false)
{
}


// reimplemented (imtcrypt::IKeyWrapper)

imtcrypt::IKeyWrapper::KeyState CVaultTransitKeyWrapperComp::GetKeyState(QString* errorMessagePtr) const
{
	QMutexLocker locker(&m_mutex);

	// A store asks before every read; Vault is asked again only after a refused request
	if (m_isKeyChecked){
		if (errorMessagePtr != nullptr){
			errorMessagePtr->clear();
		}

		return KS_AVAILABLE;
	}

	const Response response = Send("GET", GetKeyPath("keys"));
	if (response.status == 404){
		return KS_MISSING;
	}

	QString errorMessage;
	if (response.status != 200){
		errorMessage = QStringLiteral("The Vault key cannot be read: %1").arg(GetErrorText(response));
	}
	else{
		// Without derivation the context would not be bound to the wrapped key
		const QJsonObject data = response.body.value(QStringLiteral("data")).toObject();
		if (!data.value(QStringLiteral("derived")).toBool()){
			errorMessage = QStringLiteral("The Vault key '%1' is not a derived key").arg(*m_keyNameAttrPtr);
		}
	}

	if (errorMessagePtr != nullptr){
		*errorMessagePtr = errorMessage;
	}

	m_isKeyChecked = errorMessage.isEmpty();

	return errorMessage.isEmpty() ? KS_AVAILABLE : KS_FAILED;
}


bool CVaultTransitKeyWrapperComp::CreateKey(QString& errorMessage)
{
	QMutexLocker locker(&m_mutex);

	const Response existing = Send("GET", GetKeyPath("keys"));
	if (existing.status != 404){
		errorMessage = existing.status == 200 ?
					QStringLiteral("Vault holds the key '%1' already").arg(*m_keyNameAttrPtr) :
					QStringLiteral("The Vault key cannot be read: %1").arg(GetErrorText(existing));

		return false;
	}

	QJsonObject body;
	body.insert(QStringLiteral("type"), QStringLiteral("aes256-gcm96"));
	body.insert(QStringLiteral("derived"), true);
	body.insert(QStringLiteral("exportable"), false);
	const Response response = Send("POST", GetKeyPath("keys"), body);
	if (response.status != 200 && response.status != 204){
		errorMessage = QStringLiteral("Vault cannot create the key: %1").arg(GetErrorText(response));

		return false;
	}

	locker.unlock();
	SendInfoMessage(0, QStringLiteral("A new master key '%1' was created in Vault").arg(*m_keyNameAttrPtr), "CVaultTransitKeyWrapperComp");

	return true;
}


QByteArray CVaultTransitKeyWrapperComp::GetKeyId() const
{
	// The key is known by its place; Vault keeps all its versions
	const QByteArray place = (*m_addressAttrPtr + '/' + *m_namespaceAttrPtr + '/' + *m_mountAttrPtr + '/' + *m_keyNameAttrPtr).toUtf8();

	return QCryptographicHash::hash(QByteArrayLiteral("vault/") + place, QCryptographicHash::Sha256).left(8).toHex();
}


bool CVaultTransitKeyWrapperComp::WrapKey(const QByteArray& key, const QByteArray& context, QByteArray& wrappedKey) const
{
	QMutexLocker locker(&m_mutex);

	QJsonObject body;
	body.insert(QStringLiteral("plaintext"), QString::fromLatin1(key.toBase64()));
	body.insert(QStringLiteral("context"), QString::fromLatin1(GetWrapContext(context).toBase64()));
	const Response response = Send("POST", GetKeyPath("encrypt"), body);
	const QString ciphertext = response.body.value(QStringLiteral("data")).toObject().value(QStringLiteral("ciphertext")).toString();
	if (response.status != 200 || !ciphertext.startsWith(QStringLiteral("vault:"))){
		locker.unlock();
		SendErrorMessage(0, QStringLiteral("Vault cannot wrap a key: %1").arg(GetErrorText(response)), "CVaultTransitKeyWrapperComp");

		return false;
	}

	wrappedKey = QByteArray(1, char(s_formatVersion)) + ciphertext.toUtf8();

	return true;
}


bool CVaultTransitKeyWrapperComp::UnwrapKey(const QByteArray& wrappedKey, const QByteArray& context, QByteArray& key) const
{
	if (wrappedKey.size() < 2 || quint8(wrappedKey.at(0)) != s_formatVersion){
		return false;
	}

	QMutexLocker locker(&m_mutex);

	QJsonObject body;
	body.insert(QStringLiteral("ciphertext"), QString::fromUtf8(wrappedKey.mid(1)));
	body.insert(QStringLiteral("context"), QString::fromLatin1(GetWrapContext(context).toBase64()));
	const Response response = Send("POST", GetKeyPath("decrypt"), body);
	if (response.status != 200){
		return false;
	}

	const QByteArray::FromBase64Result plain = QByteArray::fromBase64Encoding(
				response.body.value(QStringLiteral("data")).toObject().value(QStringLiteral("plaintext")).toString().toLatin1(),
				QByteArray::AbortOnBase64DecodingErrors);
	if (!plain || plain.decoded.isEmpty()){
		return false;
	}

	key = plain.decoded;

	return true;
}


QString CVaultTransitKeyWrapperComp::GetProtectionName() const
{
	return QStringLiteral("Vault transit key '%1'").arg(*m_keyNameAttrPtr);
}


bool CVaultTransitKeyWrapperComp::ExportKey(QByteArray& /*key*/, QString& errorMessage) const
{
	errorMessage = QStringLiteral("The key stays in Vault; back up Vault instead");

	return false;
}


bool CVaultTransitKeyWrapperComp::ImportKey(const QByteArray& /*key*/, QString& errorMessage)
{
	errorMessage = QStringLiteral("A key is not imported into Vault; restore Vault instead");

	return false;
}


bool CVaultTransitKeyWrapperComp::CreatePendingKey(QByteArray& pendingKeyId, QString& errorMessage)
{
	QMutexLocker locker(&m_mutex);

	// Vault rotates by adding a version: old wrapped keys still decrypt, new ones use the new version
	const Response response = Send("POST", GetKeyPath("keys") + QStringLiteral("/rotate"));
	if (response.status != 200 && response.status != 204){
		errorMessage = QStringLiteral("Vault cannot rotate the key: %1").arg(GetErrorText(response));

		return false;
	}

	pendingKeyId = GetKeyId();

	return true;
}


bool CVaultTransitKeyWrapperComp::WrapKeyWithPendingKey(const QByteArray& key, const QByteArray& context, QByteArray& wrappedKey) const
{
	return WrapKey(key, context, wrappedKey);
}


bool CVaultTransitKeyWrapperComp::CommitPendingKey(QString& /*errorMessage*/)
{
	return true;
}


void CVaultTransitKeyWrapperComp::DiscardPendingKey()
{
}


// protected methods

CVaultTransitKeyWrapperComp::Response CVaultTransitKeyWrapperComp::SendRequest(const QByteArray& method, const QString& path, const QJsonObject& body, const QByteArray& token) const
{
	QObject* contextPtr = GetNetworkContext();
	if (QThread::currentThread() == contextPtr->thread()){
		return ExecuteRequest(method, path, body, token);
	}

	Response retVal;
	QMetaObject::invokeMethod(
				contextPtr,
				[this, &retVal, &method, &path, &body, &token](){
					retVal = ExecuteRequest(method, path, body, token);
				},
				Qt::BlockingQueuedConnection);

	return retVal;
}


// private methods

CVaultTransitKeyWrapperComp::Response CVaultTransitKeyWrapperComp::ExecuteRequest(const QByteArray& method, const QString& path, const QJsonObject& body, const QByteArray& token) const
{
	Response retVal;

	if (s_networkManagerPtr == nullptr){
		s_networkManagerPtr = new QNetworkAccessManager;
	}

	QUrl url(*m_addressAttrPtr);
	url.setPath(url.path() + QStringLiteral("/v1/") + path);
	if (!url.isValid() || url.scheme().isEmpty()){
		retVal.error = QStringLiteral("'%1' is no valid Vault address").arg(*m_addressAttrPtr);

		return retVal;
	}

	QNetworkRequest request(url);
	request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
	if (!token.isEmpty()){
		request.setRawHeader("X-Vault-Token", token);
	}

	if (!(*m_namespaceAttrPtr).isEmpty()){
		request.setRawHeader("X-Vault-Namespace", (*m_namespaceAttrPtr).toUtf8());
	}

	if (!(*m_caCertificatePathAttrPtr).isEmpty()){
		const QList<QSslCertificate> certificates = QSslCertificate::fromPath(*m_caCertificatePathAttrPtr, QSsl::Pem);
		if (certificates.isEmpty()){
			retVal.error = QStringLiteral("No certificate in '%1'").arg(*m_caCertificatePathAttrPtr);

			return retVal;
		}

		QSslConfiguration sslConfiguration = QSslConfiguration::defaultConfiguration();
		sslConfiguration.addCaCertificates(certificates);
		request.setSslConfiguration(sslConfiguration);
	}

	request.setTransferTimeout(*m_timeoutAttrPtr);

	const QByteArray data = body.isEmpty() ? QByteArray() : QJsonDocument(body).toJson(QJsonDocument::Compact);
	QNetworkReply* replyPtr = s_networkManagerPtr->sendCustomRequest(request, method, data);

	// TLS errors are never ignored: a token must not reach anybody but the Vault server
	QEventLoop loop;
	QObject::connect(replyPtr, &QNetworkReply::finished, &loop, &QEventLoop::quit);

	// A timer of its own ends with the request, a QTimer::singleShot would run on until the timeout
	QTimer timeoutTimer;
	timeoutTimer.setSingleShot(true);
	QObject::connect(&timeoutTimer, &QTimer::timeout, &loop, &QEventLoop::quit);
	timeoutTimer.start(*m_timeoutAttrPtr);

	if (replyPtr->isRunning()){
		loop.exec(QEventLoop::ExcludeUserInputEvents);
	}

	if (replyPtr->isRunning()){
		replyPtr->abort();
		retVal.error = QStringLiteral("Vault did not answer in time");
	}
	else{
		retVal.status = replyPtr->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
		retVal.body = QJsonDocument::fromJson(replyPtr->readAll()).object();
		if (retVal.status == 0){
			retVal.error = replyPtr->errorString();
		}
	}

	replyPtr->deleteLater();

	return retVal;
}


CVaultTransitKeyWrapperComp::Response CVaultTransitKeyWrapperComp::Send(const QByteArray& method, const QString& path, const QJsonObject& body) const
{
	QString errorMessage;
	if (m_token.isEmpty() && !Login(errorMessage)){
		Response retVal;
		retVal.error = errorMessage;

		return retVal;
	}

	Response retVal = SendRequest(method, path, body, m_token);

	// A refused token (expired, revoked): one new login and one more try. A right missing in the policy is not
	// retried, so it never costs a login, e.g. a use of an AppRole secret ID with a limited number of uses
	if (retVal.status == 403 && !IsTokenAccepted()){
		Wipe(m_token);
		if (Login(errorMessage)){
			retVal = SendRequest(method, path, body, m_token);
		}
	}

	if (retVal.status != 200 && retVal.status != 204){
		m_isKeyChecked = false;
	}

	return retVal;
}


bool CVaultTransitKeyWrapperComp::IsTokenAccepted() const
{
	// Every token may look itself up (default policy of Vault and OpenBao)
	return SendRequest("GET", QStringLiteral("auth/token/lookup-self"), QJsonObject(), m_token).status == 200;
}


bool CVaultTransitKeyWrapperComp::Login(QString& errorMessage) const
{
	if ((*m_roleIdFilePathAttrPtr).isEmpty()){
		m_token = ReadFile(*m_tokenFilePathAttrPtr);
		if (m_token.isEmpty()){
			errorMessage = QStringLiteral("No Vault token in '%1'").arg(*m_tokenFilePathAttrPtr);

			return false;
		}

		return true;
	}

	QByteArray roleId = ReadFile(*m_roleIdFilePathAttrPtr);
	QByteArray secretId = ReadFile(*m_secretIdFilePathAttrPtr);
	if (roleId.isEmpty() || secretId.isEmpty()){
		Wipe(secretId);
		errorMessage = QStringLiteral("The AppRole role ID or secret ID cannot be read");

		return false;
	}

	QJsonObject body;
	body.insert(QStringLiteral("role_id"), QString::fromUtf8(roleId));
	body.insert(QStringLiteral("secret_id"), QString::fromUtf8(secretId));
	Wipe(secretId);

	const Response response = SendRequest("POST", QStringLiteral("auth/%1/login").arg(*m_authMountAttrPtr), body, QByteArray());
	const QString token = response.body.value(QStringLiteral("auth")).toObject().value(QStringLiteral("client_token")).toString();
	if (response.status != 200 || token.isEmpty()){
		errorMessage = QStringLiteral("The AppRole login at Vault failed: %1").arg(GetErrorText(response));

		return false;
	}

	m_token = token.toUtf8();

	return true;
}


QByteArray CVaultTransitKeyWrapperComp::ReadFile(const QString& path) const
{
	QString filePath = path;
	filePath.replace(QStringLiteral("$CREDENTIALS_DIRECTORY"), QString::fromLocal8Bit(qgetenv("CREDENTIALS_DIRECTORY")));

	QFile file(filePath);
	if (filePath.isEmpty() || !file.open(QIODevice::ReadOnly)){
		return QByteArray();
	}

	return file.read(4096).trimmed();
}


QString CVaultTransitKeyWrapperComp::GetKeyPath(const QString& operation) const
{
	return *m_mountAttrPtr + QLatin1Char('/') + operation + QLatin1Char('/') + *m_keyNameAttrPtr;
}


QString CVaultTransitKeyWrapperComp::GetErrorText(const Response& response)
{
	if (!response.error.isEmpty()){
		return response.error;
	}

	QStringList errors;
	const QJsonArray errorArray = response.body.value(QStringLiteral("errors")).toArray();
	for (const QJsonValue& error : errorArray){
		errors.append(error.toString());
	}

	return QStringLiteral("HTTP %1 %2").arg(response.status).arg(errors.join(QStringLiteral("; ")));
}


} // namespace imtcom


