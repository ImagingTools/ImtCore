// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "CSecretStoreTest.h"


// STL includes
#include <limits>

// Qt includes
#include <QtCore/QCryptographicHash>
#include <QtCore/QFile>
#include <QtCore/QMap>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QJsonArray>
#include <QtCore/QMessageAuthenticationCode>
#include <QtCore/QProcess>
#include <QtCore/QScopeGuard>
#include <QtCore/QSet>
#include <QtCore/QUuid>
#include <QtNetwork/QTcpServer>
#include <QtNetwork/QTcpSocket>
#include <QtCore/QTemporaryDir>
#include <QtCore/QMutex>
#include <QtCore/QSharedPointer>
#include <QtCore/QThread>
#include <QtCore/QTimer>

// ACF includes
#include <icomp/CComponentBase.h>
#include <iprm/CNameParam.h>
#include <iprm/CTextParam.h>
#include <iser/CMemoryReadArchive.h>
#include <iser/CMemoryWriteArchive.h>
#include <icomp/TSimComponentWrap.h>
#include <itest/CStandardTestExecutor.h>

// ImtCore includes
#include <imtcrypt/CAesGcmSecretProtectorComp.h>
#include <imtcrypt/CFileSecretStoreComp.h>
#include <imtcrypt/CMasterKeyRecovery.h>
#include <imtcrypt/CMasterKeyWrapperComp.h>
#include <imtcrypt/CPlatformMasterKeySourceComp.h>
#include <imtcrypt/CSecretParamComp.h>
#include <imtcrypt/CSystemSecretProtectorComp.h>
#include <imtdb/CDatabaseAccessSettingsComp.h>
#include <imtcrypt/CPkcs11KeyWrapperComp.h>
#include <imtcom/CVaultTransitKeyWrapperComp.h>
#include <imtcrypt/CAuthenticatedEncryption.h>
#include <imtcrypt/CTpmKeyWrapperComp.h>

#include "TpmTestKey.h"


namespace
{


typedef imtcrypt::ISecretStore Store;
typedef imtcrypt::IMasterKeySource Source;
typedef imtcrypt::ISecretStoreMaintenance Maintenance;


/**
	Master key in memory. Like a real source it never hands out a key it does not have and refuses to create a
	second one.
*/
class CTestMasterKeySourceComp: public icomp::CComponentBase, virtual public Source
{
public:
	typedef icomp::CComponentBase BaseClass;

	I_BEGIN_COMPONENT(CTestMasterKeySourceComp);
		I_REGISTER_INTERFACE(Source);
	I_END_COMPONENT;

	virtual KeyState LoadMasterKey(QByteArray& key, QString& errorMessage) const override
	{
		++m_loadCount;
		if (m_isFailing){
			errorMessage = QStringLiteral("keychain locked");

			return KS_FAILED;
		}

		if (m_key.isEmpty()){
			return KS_MISSING;
		}

		key = m_key;

		return KS_AVAILABLE;
	}

	virtual bool CreateMasterKey(QByteArray& key, QString& errorMessage) override
	{
		if (m_isFailing || !m_key.isEmpty()){
			errorMessage = QStringLiteral("refused");

			return false;
		}

		// Another key for every source of the test, as random keys would be
		static int s_keyCount = 0;
		++s_keyCount;
		++m_createCount;
		m_key = QByteArray(KEY_SIZE, char(0x40 + s_keyCount));
		key = m_key;

		return true;
	}

	virtual bool StoreMasterKey(const QByteArray& key, QString& errorMessage) override
	{
		if (m_isFailing || !m_key.isEmpty() || key.size() != KEY_SIZE){
			errorMessage = QStringLiteral("refused");

			return false;
		}

		m_key = key;

		return true;
	}

	virtual bool ReplaceMasterKey(const QByteArray& key, QString& errorMessage) override
	{
		if (m_isFailing || m_isReplaceFailing || m_key.isEmpty() || key.size() != KEY_SIZE){
			errorMessage = QStringLiteral("refused");

			return false;
		}

		m_key = key;

		return true;
	}

	virtual QString GetProtectionName() const override
	{
		return QStringLiteral("Test");
	}

	QByteArray m_key;
	bool m_isFailing = false;
	bool m_isReplaceFailing = false;
	int m_createCount = 0;
	mutable int m_loadCount = 0;
};


/// Platform source with a chosen $CREDENTIALS_DIRECTORY
class CTestPlatformSourceComp: public imtcrypt::CPlatformMasterKeySourceComp
{
public:
	typedef imtcrypt::CPlatformMasterKeySourceComp BaseClass;

	I_BEGIN_COMPONENT(CTestPlatformSourceComp);
	I_END_COMPONENT;

	QString m_credentialsDirectory;

protected:
	virtual QString GetCredentialsDirectory() const override
	{
		return m_credentialsDirectory;
	}
};


struct CStoreFixture
{
	explicit CStoreFixture(const QString& filePath)
	{
		source->InitComponent();

		wrapper->SetRef("MasterKeySource", source);
		wrapper->InitComponent();

		store->SetRef("KeyWrapper", wrapper);
		store->SetStringAttr("FilePath", filePath);
		store->InitComponent();
	}

	icomp::TSimSharedComponentPtr<CTestMasterKeySourceComp> source;
	icomp::TSimSharedComponentPtr<imtcrypt::CMasterKeyWrapperComp> wrapper;
	icomp::TSimSharedComponentPtr<imtcrypt::CFileSecretStoreComp> store;
};


QJsonObject ReadStore(const QString& filePath)
{
	QFile file(filePath);
	if (!file.open(QIODevice::ReadOnly)){
		return QJsonObject();
	}

	return QJsonDocument::fromJson(file.readAll()).object();
}


bool WriteStore(const QString& filePath, const QJsonObject& root)
{
	QFile file(filePath);
	if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)){
		return false;
	}

	return file.write(QJsonDocument(root).toJson()) > 0;
}


bool WriteFile(const QString& filePath, const QByteArray& content)
{
	QFile file(filePath);
	if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)){
		return false;
	}

	return file.write(content) == content.size();
}


/// Secret parameter with a chosen time
class CTestSecretParamComp: public imtcrypt::CSecretParamComp
{
public:
	typedef imtcrypt::CSecretParamComp BaseClass;

	I_BEGIN_COMPONENT(CTestSecretParamComp);
	I_END_COMPONENT;

	QDateTime m_now = QDateTime(QDate(2026, 12, 1), QTime(12, 0), Qt::UTC);

protected:
	virtual QDateTime GetCurrentDateTime() const override
	{
		return m_now;
	}
};


/**
	A SoftHSM token in a temporary folder. The module and softhsm2-util must be installed; IMT_TEST_PKCS11_MODULE
	names another module path.
*/
class CSoftHsmToken
{
public:
	explicit CSoftHsmToken(const QString& directory)
	{
		m_modulePath = QString::fromLocal8Bit(qgetenv("IMT_TEST_PKCS11_MODULE"));
		if (m_modulePath.isEmpty()){
			m_modulePath = QStringLiteral("/usr/lib/softhsm/libsofthsm2.so");
		}

		if (!QFile::exists(m_modulePath)){
			return;
		}

		const QString tokenDirectory = directory + "/tokens";
		QDir().mkpath(tokenDirectory);
		const QString configPath = directory + "/softhsm2.conf";
		if (!WriteFile(configPath, ("directories.tokendir = " + tokenDirectory + "\nobjectstore.backend = file\n").toUtf8())){
			return;
		}

		// SoftHSM reads the configuration when the module is initialized
		qputenv("SOFTHSM2_CONF", configPath.toLocal8Bit());

		QProcess process;
		process.start("softhsm2-util", {"--init-token", "--free", "--label", "imt-test", "--pin", "1234", "--so-pin", "5678"});
		m_isReady = process.waitForFinished(30000) && process.exitCode() == 0;

		m_pinFilePath = directory + "/pin";
		m_isReady = m_isReady && WriteFile(m_pinFilePath, "1234\n");
	}

	icomp::TSimSharedComponentPtr<imtcrypt::CPkcs11KeyWrapperComp> CreateWrapper(const QString& pinFilePath = QString(), const QByteArray& keyLabel = "imtcore-master-key") const
	{
		icomp::TSimSharedComponentPtr<imtcrypt::CPkcs11KeyWrapperComp> retVal;
		retVal->SetStringAttr("ModulePath", m_modulePath);
		retVal->SetStringAttr("TokenLabel", "imt-test");
		retVal->SetIdAttr("KeyLabel", keyLabel);
		retVal->SetStringAttr("PinFilePath", pinFilePath.isEmpty() ? m_pinFilePath : pinFilePath);
		retVal->InitComponent();

		return retVal;
	}

	bool m_isReady = false;
	QString m_modulePath;
	QString m_pinFilePath;
};


/**
	Vault transit engine in memory, as strict as Vault for what the wrapper uses: a token or AppRole login,
	derived keys whose context is required, key versions on rotation.
*/
class CFakeVaultKeyWrapperComp: public imtcom::CVaultTransitKeyWrapperComp
{
public:
	typedef imtcom::CVaultTransitKeyWrapperComp BaseClass;

	I_BEGIN_COMPONENT(CFakeVaultKeyWrapperComp);
	I_END_COMPONENT;

	struct Key
	{
		bool isDerived = true;
		QList<QByteArray> versions;
	};

	QMap<QString, Key> m_keys;
	QSet<QByteArray> m_validTokens = {"file-token"};
	/// Paths the policy of a valid token does not allow
	QSet<QString> m_deniedPaths;
	QByteArray m_roleId = "role";
	QByteArray m_secretId = "secret";
	int m_loginCount = 0;
	QStringList m_paths;

protected:
	virtual Response SendRequest(const QByteArray& method, const QString& path, const QJsonObject& body, const QByteArray& token) const override
	{
		CFakeVaultKeyWrapperComp& self = const_cast<CFakeVaultKeyWrapperComp&>(*this);
		self.m_paths.append(path);

		Response response;
		if (path == "auth/approle/login"){
			if (body.value("role_id").toString().toUtf8() != m_roleId || body.value("secret_id").toString().toUtf8() != m_secretId){
				response.status = 400;

				return response;
			}

			const QByteArray newToken = "login-" + QByteArray::number(++self.m_loginCount);
			self.m_validTokens.insert(newToken);
			response.status = 200;
			response.body.insert("auth", QJsonObject({{"client_token", QString::fromLatin1(newToken)}}));

			return response;
		}

		if (!m_validTokens.contains(token) || m_deniedPaths.contains(path)){
			response.status = 403;
			response.body.insert("errors", QJsonArray({"permission denied"}));

			return response;
		}

		if (path == "auth/token/lookup-self" && method == "GET"){
			response.status = 200;
			response.body.insert("data", QJsonObject({{"id", QString::fromLatin1(token)}}));

			return response;
		}

		const QStringList parts = path.split('/');
		if (parts.size() < 3 || parts[0] != "transit"){
			response.status = 404;

			return response;
		}

		const QString operation = parts[1];
		const QString name = parts[2];
		if (operation == "keys" && parts.size() == 3 && method == "GET"){
			if (!m_keys.contains(name)){
				response.status = 404;

				return response;
			}

			response.status = 200;
			response.body.insert("data", QJsonObject({{"derived", m_keys[name].isDerived}, {"type", "aes256-gcm96"}}));

			return response;
		}

		if (operation == "keys" && parts.size() == 3 && method == "POST"){
			if (body.value("type").toString() != "aes256-gcm96"){
				response.status = 400;

				return response;
			}

			Key key;
			key.isDerived = body.value("derived").toBool();
			key.versions.append(QByteArray(32, char('A' + m_keys.size())));
			self.m_keys.insert(name, key);
			response.status = 204;

			return response;
		}

		if (operation == "keys" && parts.size() == 4 && parts[3] == "rotate" && method == "POST" && m_keys.contains(name)){
			self.m_keys[name].versions.append(QByteArray(32, char('a' + m_keys[name].versions.size())));
			response.status = 204;

			return response;
		}

		if ((operation == "encrypt" || operation == "decrypt") && m_keys.contains(name)){
			const Key& key = m_keys[name];
			const QByteArray context = QByteArray::fromBase64(body.value("context").toString().toLatin1());
			if (key.isDerived && context.isEmpty()){
				response.status = 400;

				return response;
			}

			if (operation == "encrypt"){
				const int version = key.versions.size();
				const QByteArray derived = QMessageAuthenticationCode::hash(context, key.versions.last(), QCryptographicHash::Sha256);
				const QByteArray cipher = imtcrypt::CAuthenticatedEncryption::Encrypt(derived, QByteArray::fromBase64(body.value("plaintext").toString().toLatin1()), QByteArray());
				response.status = 200;
				response.body.insert("data", QJsonObject({{"ciphertext", QString("vault:v%1:%2").arg(version).arg(QString::fromLatin1(cipher.toBase64()))}}));

				return response;
			}

			const QStringList cipherParts = body.value("ciphertext").toString().split(':');
			const int version = cipherParts.size() == 3 ? cipherParts[1].mid(1).toInt() : 0;
			QByteArray plain;
			if (version < 1 || version > key.versions.size() ||
						!imtcrypt::CAuthenticatedEncryption::Decrypt(
									QMessageAuthenticationCode::hash(context, key.versions[version - 1], QCryptographicHash::Sha256),
									QByteArray::fromBase64(cipherParts[2].toLatin1()),
									QByteArray(),
									plain)){
				response.status = 400;
				response.body.insert("errors", QJsonArray({"cipher: message authentication failed"}));

				return response;
			}

			response.status = 200;
			response.body.insert("data", QJsonObject({{"plaintext", QString::fromLatin1(plain.toBase64())}}));

			return response;
		}

		response.status = 404;

		return response;
	}
};


typedef icomp::TSimSharedComponentPtr<CTestSecretParamComp> SecretParamPtr;


SecretParamPtr CreateSecretParam(const icomp::TSimSharedComponentPtr<imtcrypt::CFileSecretStoreComp>& storePtr, const QByteArray& name, const QByteArray& tagId = "Text", bool migrate = true, int generatedLength = 0)
{
	SecretParamPtr retVal;
	retVal->SetRef("SecretStore", storePtr);
	retVal->SetIdAttr("SecretName", name);
	retVal->SetIdAttr("ArchiveTagId", tagId);
	retVal->SetBoolAttr("MigrateLegacyValue", migrate);
	retVal->SetIntAttr("GeneratedLength", generatedLength);
	retVal->SetIntAttr("CacheSeconds", 60);
	retVal->InitComponent();

	return retVal;
}


/**
	Key wrapper that keeps its keys under labels like a PKCS#11 token: a commit relabels the current key as retired
	first and the new one as current second, and every call starts with what a new session does: a new key left
	alone by a stopped commit becomes the current one.
*/
class CTokenKeyWrapperComp: public icomp::CComponentBase, virtual public imtcrypt::IKeyWrapper
{
public:
	typedef icomp::CComponentBase BaseClass;

	I_BEGIN_COMPONENT(CTokenKeyWrapperComp);
		I_REGISTER_INTERFACE(imtcrypt::IKeyWrapper);
	I_END_COMPONENT;

	QMap<QByteArray, QByteArray> m_keys;
	/// Label changes a commit makes before it stops with an error
	int m_commitStepCount = 2;
	/// The token goes away when a commit stops
	bool m_isLostInCommit = false;
	bool m_isAway = false;
	int m_createdKeyCount = 0;

	virtual KeyState GetKeyState(QString* errorMessagePtr = nullptr) const override
	{
		if (!StartSession()){
			if (errorMessagePtr != nullptr){
				*errorMessagePtr = QStringLiteral("no token");
			}

			return KS_FAILED;
		}

		return m_keys.contains("current") ? KS_AVAILABLE : KS_MISSING;
	}

	virtual bool CreateKey(QString& errorMessage) override
	{
		if (!StartSession() || m_keys.contains("current")){
			errorMessage = QStringLiteral("no token or a key exists");

			return false;
		}

		m_keys.insert("current", CreateNewKey());

		return true;
	}

	virtual QByteArray GetKeyId() const override
	{
		return StartSession() && m_keys.contains("current") ? CalculateKeyId(m_keys.value("current")) : QByteArray();
	}

	virtual bool WrapKey(const QByteArray& key, const QByteArray& context, QByteArray& wrappedKey) const override
	{
		return Wrap("current", key, context, wrappedKey);
	}

	virtual bool UnwrapKey(const QByteArray& wrappedKey, const QByteArray& context, QByteArray& key) const override
	{
		return StartSession() && m_keys.contains("current") && imtcrypt::CAuthenticatedEncryption::Decrypt(m_keys.value("current"), wrappedKey, context, key);
	}

	virtual QString GetProtectionName() const override
	{
		return QStringLiteral("test token");
	}

	virtual bool ExportKey(QByteArray& /*key*/, QString& errorMessage) const override
	{
		errorMessage = QStringLiteral("not supported");

		return false;
	}

	virtual bool ImportKey(const QByteArray& /*key*/, QString& errorMessage) override
	{
		errorMessage = QStringLiteral("not supported");

		return false;
	}

	virtual bool CreatePendingKey(QByteArray& pendingKeyId, QString& errorMessage) override
	{
		if (!StartSession() || !m_keys.contains("current")){
			errorMessage = QStringLiteral("no key to rotate");

			return false;
		}

		m_keys.insert("pending", CreateNewKey());
		pendingKeyId = CalculateKeyId(m_keys.value("pending"));

		return true;
	}

	virtual bool WrapKeyWithPendingKey(const QByteArray& key, const QByteArray& context, QByteArray& wrappedKey) const override
	{
		return Wrap("pending", key, context, wrappedKey);
	}

	virtual bool CommitPendingKey(QString& errorMessage) override
	{
		if (!StartSession() || !m_keys.contains("current") || !m_keys.contains("pending")){
			errorMessage = QStringLiteral("no keys to commit");

			return false;
		}

		if (m_commitStepCount >= 1){
			m_keys.insert("retired", m_keys.take("current"));
		}

		if (m_commitStepCount >= 2){
			m_keys.insert("current", m_keys.take("pending"));

			return true;
		}

		m_isAway = m_isLostInCommit;
		errorMessage = QStringLiteral("the commit stopped");

		return false;
	}

	virtual void DiscardPendingKey() override
	{
		if (StartSession() && m_keys.contains("current")){
			m_keys.remove("pending");
		}
	}

	static QByteArray CalculateKeyId(const QByteArray& key)
	{
		return QCryptographicHash::hash(key, QCryptographicHash::Sha256).left(8).toHex();
	}

private:
	bool StartSession() const
	{
		if (m_isAway){
			return false;
		}

		CTokenKeyWrapperComp& self = const_cast<CTokenKeyWrapperComp&>(*this);
		if (!m_keys.contains("current") && m_keys.contains("pending")){
			self.m_keys.insert("current", self.m_keys.take("pending"));
		}

		return true;
	}

	QByteArray CreateNewKey()
	{
		return QCryptographicHash::hash(QByteArray::number(++m_createdKeyCount), QCryptographicHash::Sha256);
	}

	bool Wrap(const QByteArray& label, const QByteArray& key, const QByteArray& context, QByteArray& wrappedKey) const
	{
		if (!StartSession() || !m_keys.contains(label)){
			return false;
		}

		wrappedKey = imtcrypt::CAuthenticatedEncryption::Encrypt(m_keys.value(label), key, context);

		return !wrappedKey.isEmpty();
	}
};


/**
	HTTP server in a thread of its own that answers every request with \c body and keeps the last request.
*/
class CHttpTestServer
{
public:
	explicit CHttpTestServer(const QByteArray& body)
		:m_serverPtr(new QTcpServer),
		m_port(0)
	{
		m_thread.start();
		m_serverPtr->moveToThread(&m_thread);

		QTcpServer* serverPtr = m_serverPtr;
		QMutex* mutexPtr = &m_mutex;
		QByteArray* requestPtr = &m_request;
		quint16* portPtr = &m_port;
		QMetaObject::invokeMethod(serverPtr, [serverPtr, mutexPtr, requestPtr, portPtr, body](){
			if (!serverPtr->listen(QHostAddress::LocalHost)){
				return;
			}

			*portPtr = serverPtr->serverPort();
			QObject::connect(serverPtr, &QTcpServer::newConnection, serverPtr, [serverPtr, mutexPtr, requestPtr, body](){
				QTcpSocket* socketPtr = serverPtr->nextPendingConnection();
				QSharedPointer<QByteArray> receivedPtr(new QByteArray);
				QObject::connect(socketPtr, &QTcpSocket::readyRead, socketPtr, [socketPtr, mutexPtr, requestPtr, receivedPtr, body](){
					QByteArray& received = *receivedPtr;
					received += socketPtr->readAll();
					const int headerEnd = received.indexOf("\r\n\r\n");
					if (headerEnd < 0){
						return;
					}

					const int lengthStart = received.toLower().indexOf("content-length:");
					const int length = lengthStart < 0 ? 0 : received.mid(lengthStart + 15, received.indexOf("\r\n", lengthStart) - lengthStart - 15).trimmed().toInt();
					if (received.size() < headerEnd + 4 + length){
						return;
					}

					{
						QMutexLocker locker(mutexPtr);
						*requestPtr = received;
					}

					socketPtr->write("HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nContent-Length: " + QByteArray::number(body.size()) + "\r\nConnection: close\r\n\r\n" + body);
					socketPtr->disconnectFromHost();
				});
			});
		}, Qt::BlockingQueuedConnection);
	}

	~CHttpTestServer()
	{
		QTcpServer* serverPtr = m_serverPtr;
		QMetaObject::invokeMethod(serverPtr, [serverPtr](){
			delete serverPtr;
		}, Qt::BlockingQueuedConnection);

		m_thread.quit();
		m_thread.wait();
	}

	quint16 GetPort() const
	{
		return m_port;
	}

	QByteArray GetRequest() const
	{
		QMutexLocker locker(&m_mutex);

		return m_request;
	}

	void Close()
	{
		QTcpServer* serverPtr = m_serverPtr;
		QMetaObject::invokeMethod(serverPtr, [serverPtr](){
			serverPtr->close();
		}, Qt::BlockingQueuedConnection);
	}

private:
	QThread m_thread;
	QTcpServer* m_serverPtr;
	quint16 m_port;
	mutable QMutex m_mutex;
	QByteArray m_request;
};


icomp::TSimSharedComponentPtr<CFakeVaultKeyWrapperComp> CreateVault(const QString& tokenFilePath, const QString& roleIdFilePath = QString(), const QString& secretIdFilePath = QString())
{
	icomp::TSimSharedComponentPtr<CFakeVaultKeyWrapperComp> retVal;
	retVal->SetStringAttr("Address", "https://vault.example:8200");
	retVal->SetStringAttr("Namespace", "");
	retVal->SetStringAttr("Mount", "transit");
	retVal->SetStringAttr("KeyName", "imtcore-master-key");
	retVal->SetStringAttr("TokenFilePath", tokenFilePath);
	retVal->SetStringAttr("AppRoleMount", "approle");
	retVal->SetStringAttr("RoleIdFilePath", roleIdFilePath);
	retVal->SetStringAttr("SecretIdFilePath", secretIdFilePath);
	retVal->SetStringAttr("CaCertificatePath", "");
	retVal->SetIntAttr("Timeout", 1000);
	retVal->InitComponent();

	return retVal;
}


QByteArray Write(iser::ISerializable& object)
{
	iser::CMemoryWriteArchive archive;
	if (!object.Serialize(archive)){
		return QByteArray();
	}

	return QByteArray(static_cast<const char*>(archive.GetBuffer()), archive.GetBufferSize());
}


bool Read(iser::ISerializable& object, const QByteArray& data)
{
	iser::CMemoryReadArchive archive(data.constData(), data.size());

	return object.Serialize(archive);
}


bool Contains(const QByteArray& data, const QString& text)
{
	return data.contains(text.toUtf8()) || data.contains(QByteArray(reinterpret_cast<const char*>(text.utf16()), text.size() * 2));
}


/// Password a settings file of \c settings would hold (the file obfuscates it, so it is read back)
QString PasswordInSettings(iser::ISerializable& settings)
{
	imtdb::CDatabaseAccessSettings reread;
	if (!Read(reread, Write(settings))){
		return QStringLiteral("<unreadable>");
	}

	return reread.GetPassword();
}


} // namespace


void CSecretStoreTest::testStore_SetGetRemove()
{
	QTemporaryDir dir;
	QVERIFY(dir.isValid());
	CStoreFixture fixture(dir.filePath("Secrets/store.json"));
	Store& store = *fixture.store;

	QByteArray secret;
	QCOMPARE(store.GetSecret("smtp/password", secret), Store::RR_NOT_FOUND);
	bool isRead = false;
	QVERIFY(store.GetSecretNames(&isRead).isEmpty());
	QVERIFY(isRead);

	QVERIFY(store.SetSecret("smtp/password", "first value"));
	QVERIFY(store.SetSecret("ldap/bind", QByteArray("\x00\x01" "binary" "\xff", 9)));
	QCOMPARE(store.GetSecret("smtp/password", secret), Store::RR_FOUND);
	QCOMPARE(secret, QByteArray("first value"));
	QCOMPARE(store.GetSecret("ldap/bind", secret), Store::RR_FOUND);
	QCOMPARE(secret, QByteArray("\x00\x01" "binary" "\xff", 9));

	// Replacing counts the version up
	QVERIFY(store.SetSecret("smtp/password", "second value"));
	QCOMPARE(store.GetSecret("smtp/password", secret), Store::RR_FOUND);
	QCOMPARE(secret, QByteArray("second value"));
	QCOMPARE(ReadStore(dir.filePath("Secrets/store.json")).value("secrets").toObject().value("smtp/password").toObject().value("version").toInt(), 2);

	// An empty secret is a secret
	QVERIFY(store.SetSecret("empty", QByteArray()));
	QCOMPARE(store.GetSecret("empty", secret), Store::RR_FOUND);
	QVERIFY(secret.isEmpty());

	QByteArrayList names = store.GetSecretNames(&isRead);
	std::sort(names.begin(), names.end());
	QCOMPARE(names, QByteArrayList({"empty", "ldap/bind", "smtp/password"}));

	QVERIFY(store.RemoveSecret("smtp/password"));
	QVERIFY(store.RemoveSecret("smtp/password"));
	QCOMPARE(store.GetSecret("smtp/password", secret), Store::RR_NOT_FOUND);
	QCOMPARE(store.GetSecret("ldap/bind", secret), Store::RR_FOUND);

	// One master key for all secrets
	QCOMPARE(fixture.source->m_createCount, 1);

#ifndef Q_OS_WIN
	QCOMPARE(QFile::permissions(dir.filePath("Secrets/store.json")) & (QFileDevice::ReadGroup | QFileDevice::ReadOther | QFileDevice::WriteGroup | QFileDevice::WriteOther), QFileDevice::Permissions());
#endif
}


void CSecretStoreTest::testStore_FileHoldsNoPlainText()
{
	QTemporaryDir dir;
	QVERIFY(dir.isValid());
	const QString filePath = dir.filePath("store.json");
	CStoreFixture fixture(filePath);

	const QByteArray secret = "correct horse battery staple";
	QVERIFY(fixture.store->SetSecret("db/password", secret));

	QFile file(filePath);
	QVERIFY(file.open(QIODevice::ReadOnly));
	const QByteArray content = file.readAll();
	// An open file cannot be replaced on Windows
	file.close();
	QVERIFY(!content.contains(secret));
	QVERIFY(!content.contains(secret.toBase64()));
	QVERIFY(!content.contains(fixture.source->m_key));
	QVERIFY(!content.contains(fixture.source->m_key.toBase64()));
	QVERIFY(content.contains(imtcrypt::CMasterKeyWrapperComp::CalculateKeyId(fixture.source->m_key)));

	// The same secret twice gives other values: own data key and nonce each time
	QVERIFY(fixture.store->SetSecret("db/password2", secret));
	const QJsonObject secrets = ReadStore(filePath).value("secrets").toObject();
	QVERIFY(secrets.value("db/password").toObject().value("value") != secrets.value("db/password2").toObject().value("value"));
	QVERIFY(secrets.value("db/password").toObject().value("wrappedKey") != secrets.value("db/password2").toObject().value("wrappedKey"));
}


void CSecretStoreTest::testStore_ChangedOrMovedValueIsRefused()
{
	QTemporaryDir dir;
	QVERIFY(dir.isValid());
	const QString filePath = dir.filePath("store.json");
	CStoreFixture fixture(filePath);
	Store& store = *fixture.store;

	QVERIFY(store.SetSecret("a", "secret of a"));
	QVERIFY(store.SetSecret("b", "secret of b"));
	const QJsonObject root = ReadStore(filePath);
	QJsonObject secrets = root.value("secrets").toObject();

	// The entry of a under the name b: the name is bound to key and value
	QJsonObject moved = root;
	QJsonObject movedSecrets = secrets;
	movedSecrets.insert("b", secrets.value("a"));
	moved.insert("secrets", movedSecrets);
	QVERIFY(WriteStore(filePath, moved));
	QByteArray secret;
	QCOMPARE(store.GetSecret("b", secret), Store::RR_UNAVAILABLE);
	QVERIFY(secret.isEmpty());
	QCOMPARE(store.GetSecret("a", secret), Store::RR_FOUND);

	// Another version number: the version is bound to the value
	QJsonObject versioned = root;
	QJsonObject versionedSecrets = secrets;
	QJsonObject entry = secrets.value("a").toObject();
	entry.insert("version", 7);
	versionedSecrets.insert("a", entry);
	versioned.insert("secrets", versionedSecrets);
	QVERIFY(WriteStore(filePath, versioned));
	QCOMPARE(store.GetSecret("a", secret), Store::RR_UNAVAILABLE);

	// One changed byte of the value
	QJsonObject changed = root;
	QJsonObject changedSecrets = secrets;
	entry = secrets.value("a").toObject();
	QByteArray value = QByteArray::fromBase64(entry.value("value").toString().toLatin1());
	value[value.size() / 2] = char(value[value.size() / 2] ^ 0x01);
	entry.insert("value", QString::fromLatin1(value.toBase64()));
	changedSecrets.insert("a", entry);
	changed.insert("secrets", changedSecrets);
	QVERIFY(WriteStore(filePath, changed));
	QCOMPARE(store.GetSecret("a", secret), Store::RR_UNAVAILABLE);

	// An entry with missing fields
	QJsonObject broken = root;
	QJsonObject brokenSecrets = secrets;
	brokenSecrets.insert("a", QJsonObject({{"version", 1}}));
	broken.insert("secrets", brokenSecrets);
	QVERIFY(WriteStore(filePath, broken));
	QCOMPARE(store.GetSecret("a", secret), Store::RR_UNAVAILABLE);
	QCOMPARE(store.GetSecret("b", secret), Store::RR_FOUND);
	QCOMPARE(secret, QByteArray("secret of b"));
}


void CSecretStoreTest::testStore_DamagedFileIsNeverOverwritten()
{
	QTemporaryDir dir;
	QVERIFY(dir.isValid());
	const QString filePath = dir.filePath("store.json");
	CStoreFixture fixture(filePath);
	Store& store = *fixture.store;

	const QList<QByteArray> damagedContents = {
		QByteArray("{ not json"),
		QByteArray("{\"format\":\"Other\",\"version\":1,\"secrets\":{}}"),
		QByteArray("{\"format\":\"ImtCoreSecretStore\",\"version\":2,\"secrets\":{}}"),
		QByteArray("{\"format\":\"ImtCoreSecretStore\",\"version\":1,\"secrets\":[]}")
	};

	for (const QByteArray& content : damagedContents){
		QVERIFY(WriteFile(filePath, content));

		QByteArray secret;
		QCOMPARE(store.GetSecret("a", secret), Store::RR_UNAVAILABLE);
		bool isRead = true;
		QVERIFY(store.GetSecretNames(&isRead).isEmpty());
		QVERIFY(!isRead);
		QVERIFY(!store.SetSecret("a", "value"));
		QVERIFY(!store.RemoveSecret("a"));

		QFile file(filePath);
		QVERIFY(file.open(QIODevice::ReadOnly));
		QCOMPARE(file.readAll(), content);
	}

	// No master key was created for a store that could not be read
	QCOMPARE(fixture.source->m_createCount, 0);
}


void CSecretStoreTest::testStore_MissingKeyIsCreatedForEmptyStoreOnly()
{
	QTemporaryDir dir;
	QVERIFY(dir.isValid());
	const QString filePath = dir.filePath("store.json");
	CStoreFixture fixture(filePath);

	// Reading needs no key and creates none
	QByteArray secret;
	QCOMPARE(fixture.store->GetSecret("a", secret), Store::RR_NOT_FOUND);
	QCOMPARE(fixture.source->m_createCount, 0);

	QVERIFY(fixture.store->SetSecret("a", "value"));
	QCOMPARE(fixture.source->m_createCount, 1);

	// The key is lost (for example a new machine without the Keychain item): a new store instance with an empty source
	CStoreFixture lost(filePath);
	QCOMPARE(lost.store->GetSecret("a", secret), Store::RR_UNAVAILABLE);
	QVERIFY(!lost.store->SetSecret("b", "value"));
	QCOMPARE(lost.source->m_createCount, 0);
	QVERIFY(lost.store->GetSecretNames().contains("a"));

	// Removing the last entry makes the store empty: then a new key may be created
	QVERIFY(lost.store->RemoveSecret("a"));
	QVERIFY(lost.store->SetSecret("b", "value"));
	QCOMPARE(lost.source->m_createCount, 1);
	QCOMPARE(lost.store->GetSecret("b", secret), Store::RR_FOUND);
}


void CSecretStoreTest::testStore_OtherMasterKeyIsRefused()
{
	QTemporaryDir dir;
	QVERIFY(dir.isValid());
	const QString filePath = dir.filePath("store.json");
	CStoreFixture fixture(filePath);
	QVERIFY(fixture.store->SetSecret("a", "value"));

	CStoreFixture other(filePath);
	other.source->m_key = QByteArray(Source::KEY_SIZE, 'Z');

	QByteArray secret;
	QCOMPARE(other.store->GetSecret("a", secret), Store::RR_UNAVAILABLE);
	// A mix of master keys in one store would hide that the old one is lost
	QVERIFY(!other.store->SetSecret("b", "value"));
	QCOMPARE(fixture.store->GetSecret("a", secret), Store::RR_FOUND);
	QCOMPARE(fixture.store->GetSecret("b", secret), Store::RR_NOT_FOUND);
}


void CSecretStoreTest::testStore_FailingKeySource()
{
	QTemporaryDir dir;
	QVERIFY(dir.isValid());
	const QString filePath = dir.filePath("store.json");

	// A source that cannot be read (locked Keychain) on an empty store: no new key
	CStoreFixture empty(filePath);
	empty.source->m_isFailing = true;
	QVERIFY(!empty.store->SetSecret("a", "value"));
	QCOMPARE(empty.source->m_createCount, 0);
	QVERIFY(!QFile::exists(filePath));

	// The source recovers: the wrapper tries again
	empty.source->m_isFailing = false;
	QVERIFY(empty.store->SetSecret("a", "value"));

	// A source that fails after the start, before the key was read
	CStoreFixture failing(filePath);
	failing.source->m_key = empty.source->m_key;
	failing.source->m_isFailing = true;
	QByteArray secret;
	QCOMPARE(failing.store->GetSecret("a", secret), Store::RR_UNAVAILABLE);
	QVERIFY(!failing.store->SetSecret("a", "other"));
	failing.source->m_isFailing = false;
	QCOMPARE(failing.store->GetSecret("a", secret), Store::RR_FOUND);
	QCOMPARE(secret, QByteArray("value"));

	// The key is read once and kept
	const int loadCount = failing.source->m_loadCount;
	QCOMPARE(failing.store->GetSecret("a", secret), Store::RR_FOUND);
	QCOMPARE(failing.source->m_loadCount, loadCount);
}


void CSecretStoreTest::testStore_InvalidNames()
{
	QTemporaryDir dir;
	QVERIFY(dir.isValid());
	CStoreFixture fixture(dir.filePath("store.json"));

	const QList<QByteArray> invalidNames = {QByteArray(), QByteArray("with space"), QByteArray("quote\""), QByteArray("umlaut\xc3\xa4"), QByteArray(129, 'a')};
	for (const QByteArray& name : invalidNames){
		QVERIFY(!imtcrypt::CFileSecretStoreComp::IsValidName(name));
		QVERIFY(!fixture.store->SetSecret(name, "value"));
	}

	QVERIFY(imtcrypt::CFileSecretStoreComp::IsValidName(QByteArray(128, 'a')));
	QVERIFY(imtcrypt::CFileSecretStoreComp::IsValidName("oauth/client-1.secret_v2"));
}


void CSecretStoreTest::testStore_SecondInstanceSharesTheFile()
{
	QTemporaryDir dir;
	QVERIFY(dir.isValid());
	const QString filePath = dir.filePath("store.json");
	CStoreFixture first(filePath);
	CStoreFixture second(filePath);

	QVERIFY(first.store->SetSecret("a", "from first"));
	second.source->m_key = first.source->m_key;

	// Each write reads the file again: nothing of the other instance is lost
	QVERIFY(second.store->SetSecret("b", "from second"));
	QVERIFY(first.store->SetSecret("c", "from first again"));

	QByteArray secret;
	QCOMPARE(second.store->GetSecret("a", secret), Store::RR_FOUND);
	QCOMPARE(second.store->GetSecret("c", secret), Store::RR_FOUND);
	QCOMPARE(first.store->GetSecret("b", secret), Store::RR_FOUND);
	QCOMPARE(secret, QByteArray("from second"));
	QVERIFY(!QFile::exists(filePath + ".lock"));
}


void CSecretStoreTest::testStore_AddKeepsExistingSecret()
{
	QTemporaryDir dir;
	QVERIFY(dir.isValid());
	const QString filePath = dir.filePath("store.json");
	CStoreFixture first(filePath);
	CStoreFixture second(filePath);

	QVERIFY(first.store->AddSecret("mfa/key", "first key"));
	second.source->m_key = first.source->m_key;

	// Another instance on the same file finds it and keeps it; a replacement is refused, not merged
	QVERIFY(!second.store->AddSecret("mfa/key", "second key"));
	QVERIFY(!first.store->AddSecret("mfa/key", "first again"));

	QByteArray secret;
	QCOMPARE(second.store->GetSecret("mfa/key", secret), Store::RR_FOUND);
	QCOMPARE(secret, QByteArray("first key"));

	// SetSecret still replaces
	QVERIFY(first.store->SetSecret("mfa/key", "replaced"));
	QCOMPARE(second.store->GetSecret("mfa/key", secret), Store::RR_FOUND);
	QCOMPARE(secret, QByteArray("replaced"));

	QVERIFY(!first.store->AddSecret("bad name!", "value"));
	QVERIFY(!QFile::exists(filePath + ".lock"));
}


void CSecretStoreTest::testStore_LimitsAreKept()
{
	QTemporaryDir dir;
	QVERIFY(dir.isValid());
	const QString filePath = dir.filePath("store.json");
	CStoreFixture fixture(filePath);
	Store& store = *fixture.store;

	QVERIFY(store.SetSecret("a", "value of a"));

	// A store too large to be read again is never written
	QVERIFY(!store.SetSecret("large", QByteArray(13 * 1024 * 1024, 'x')));
	QByteArray secret;
	QCOMPARE(store.GetSecret("large", secret), Store::RR_NOT_FOUND);
	QCOMPARE(store.GetSecret("a", secret), Store::RR_FOUND);
	QCOMPARE(secret, QByteArray("value of a"));

	// The last possible version cannot be counted up
	QJsonObject root = ReadStore(filePath);
	QJsonObject secrets = root.value("secrets").toObject();
	QJsonObject entry = secrets.value("a").toObject();
	entry.insert("version", std::numeric_limits<int>::max());
	secrets.insert("a", entry);
	root.insert("secrets", secrets);
	QVERIFY(WriteStore(filePath, root));

	QFile file(filePath);
	QVERIFY(file.open(QIODevice::ReadOnly));
	const QByteArray content = file.readAll();
	file.close();

	QVERIFY(!store.SetSecret("a", "other value"));
	QVERIFY(file.open(QIODevice::ReadOnly));
	QCOMPARE(file.readAll(), content);
}


void CSecretStoreTest::testSecretParam_ReadsAndWritesTheStore()
{
	QTemporaryDir dir;
	QVERIFY(dir.isValid());
	CStoreFixture fixture(dir.filePath("store.json"));
	SecretParamPtr param = CreateSecretParam(fixture.store, "smtp/password");

	QVERIFY(param->GetText().isEmpty());
	param->SetText("mail password");
	QByteArray secret;
	QCOMPARE(fixture.store->GetSecret("smtp/password", secret), Store::RR_FOUND);
	QCOMPARE(secret, QByteArray("mail password"));
	QCOMPARE(param->GetText(), QStringLiteral("mail password"));
	QCOMPARE(param->GetName(), QStringLiteral("mail password"));

	// A change by another process (the tool) is seen after CacheSeconds
	QVERIFY(fixture.store->SetSecret("smtp/password", "changed by the tool"));
	QCOMPARE(param->GetText(), QStringLiteral("mail password"));
	param->m_now = param->m_now.addSecs(61);
	QCOMPARE(param->GetText(), QStringLiteral("changed by the tool"));

	// Copying a text parameter stores its text; an empty text removes the secret
	iprm::CTextParam source;
	source.SetText("copied");
	QVERIFY(param->CopyFrom(source));
	QCOMPARE(fixture.store->GetSecret("smtp/password", secret), Store::RR_FOUND);
	QCOMPARE(secret, QByteArray("copied"));
	param->SetText(QString());
	QCOMPARE(fixture.store->GetSecret("smtp/password", secret), Store::RR_NOT_FOUND);
	QVERIFY(param->GetText().isEmpty());
}


void CSecretStoreTest::testSecretParam_SettingsHoldNoSecret()
{
	QTemporaryDir dir;
	QVERIFY(dir.isValid());
	CStoreFixture fixture(dir.filePath("store.json"));

	// An old settings file with the client secret as a text parameter
	iprm::CTextParam legacy;
	legacy.SetText("legacy client secret");
	const QByteArray legacyData = Write(legacy);
	QVERIFY(!legacyData.isEmpty());

	SecretParamPtr param = CreateSecretParam(fixture.store, "oidc/client-secret");
	QVERIFY(Read(*param, legacyData));
	QCOMPARE(param->GetText(), QStringLiteral("legacy client secret"));

	// Saved again: the tag stays, the secret is gone, and the file reads as an empty text parameter
	const QByteArray savedData = Write(*param);
	QVERIFY(!savedData.isEmpty());
	QVERIFY(!Contains(savedData, QStringLiteral("legacy client secret")));
	iprm::CTextParam reread;
	reread.SetText("x");
	QVERIFY(Read(reread, savedData));
	QVERIFY(reread.GetText().isEmpty());

	// Loading the saved file changes nothing
	QVERIFY(Read(*param, savedData));
	QCOMPARE(param->GetText(), QStringLiteral("legacy client secret"));

	// The tag of a name parameter (the UUID of the JWT key) and no migration: the old value is not taken
	iprm::CNameParam legacyName;
	legacyName.SetName("{0b1c2d3e-old-uuid}");
	SecretParamPtr keyParam = CreateSecretParam(fixture.store, "jwt/key", "Name", false, 32);
	QVERIFY(Read(*keyParam, Write(legacyName)));
	QVERIFY(keyParam->GetName() != QStringLiteral("{0b1c2d3e-old-uuid}"));
	QVERIFY(!Contains(Write(*keyParam), keyParam->GetName()));
}


void CSecretStoreTest::testSecretParam_GeneratedKey()
{
	QTemporaryDir dir;
	QVERIFY(dir.isValid());
	CStoreFixture fixture(dir.filePath("store.json"));
	SecretParamPtr param = CreateSecretParam(fixture.store, "jwt/key", "Name", false, 32);

	const QString key = param->GetName();
	// 32 random bytes, base64url without padding
	QCOMPARE(key.size(), 43);
	QCOMPARE(param->GetName(), key);

	// Kept in the store: another instance (another server process) uses the same key
	SecretParamPtr second = CreateSecretParam(fixture.store, "jwt/key", "Name", false, 32);
	QCOMPARE(second->GetName(), key);

	// Another store gets another key
	QTemporaryDir otherDir;
	CStoreFixture other(otherDir.filePath("store.json"));
	SecretParamPtr otherParam = CreateSecretParam(other.store, "jwt/key", "Name", false, 32);
	QVERIFY(otherParam->GetName() != key);
}


void CSecretStoreTest::testSecretParam_UnavailableStore()
{
	QTemporaryDir dir;
	QVERIFY(dir.isValid());
	const QString filePath = dir.filePath("store.json");
	CStoreFixture fixture(filePath);
	QVERIFY(fixture.store->SetSecret("jwt/key", "the key"));

	// The store cannot be read from the start: empty, never a generated or default key
	CStoreFixture failing(filePath);
	failing.source->m_key = fixture.source->m_key;
	failing.source->m_isFailing = true;
	SecretParamPtr param = CreateSecretParam(failing.store, "jwt/key", "Name", false, 32);
	QVERIFY(param->GetName().isEmpty());
	QCOMPARE(failing.source->m_createCount, 0);

	// Read once, then the store fails: the value read stays
	failing.source->m_isFailing = false;
	param->m_now = param->m_now.addSecs(61);
	QCOMPARE(param->GetName(), QStringLiteral("the key"));
	QVERIFY(WriteFile(filePath, "{ damaged"));
	param->m_now = param->m_now.addSecs(61);
	QCOMPARE(param->GetName(), QStringLiteral("the key"));

	// Writing to a damaged store fails and leaves the file alone
	param->SetText("other");
	QFile file(filePath);
	QVERIFY(file.open(QIODevice::ReadOnly));
	QCOMPARE(file.readAll(), QByteArray("{ damaged"));
}


void CSecretStoreTest::testSecretParam_WithoutStore()
{
	// Without a store it is the text parameter it replaces in the compositions (SMTP password)
	SecretParamPtr param;
	param->SetIdAttr("SecretName", "smtp/password");
	param->SetIdAttr("ArchiveTagId", "Text");
	param->SetBoolAttr("MigrateLegacyValue", true);
	param->SetIntAttr("GeneratedLength", 0);
	param->SetIntAttr("CacheSeconds", 60);
	param->InitComponent();

	QVERIFY(param->GetText().isEmpty());
	iprm::CTextParam legacy;
	legacy.SetText("plain password");
	QVERIFY(Read(*param, Write(legacy)));
	QCOMPARE(param->GetText(), QStringLiteral("plain password"));

	// Written like a text parameter
	param->SetText("changed");
	iprm::CTextParam reread;
	QVERIFY(Read(reread, Write(*param)));
	QCOMPARE(reread.GetText(), QStringLiteral("changed"));

	// A copy for a settings page and back
	istd::IChangeableUniquePtr clonePtr = param->CloneMe();
	iprm::ITextParam* cloneTextPtr = dynamic_cast<iprm::ITextParam*>(clonePtr.GetPtr());
	QVERIFY(cloneTextPtr != nullptr);
	QCOMPARE(cloneTextPtr->GetText(), QStringLiteral("changed"));
	QVERIFY(param->IsEqual(*clonePtr));
	cloneTextPtr->SetText("edited");
	QVERIFY(!param->IsEqual(*clonePtr));
	QVERIFY(param->CopyFrom(*clonePtr));
	QCOMPARE(param->GetText(), QStringLiteral("edited"));

	// The JWT key: generated once, kept in key.xml like the UUID before; an old UUID stays the key
	SecretParamPtr key;
	key->SetIdAttr("SecretName", "jwt/key");
	key->SetIdAttr("ArchiveTagId", "Name");
	key->SetBoolAttr("MigrateLegacyValue", false);
	key->SetIntAttr("GeneratedLength", 32);
	key->SetIntAttr("CacheSeconds", 60);
	key->InitComponent();
	const QString generated = key->GetName();
	QCOMPARE(generated.size(), 43);
	QCOMPARE(key->GetName(), generated);
	iprm::CNameParam keyFile;
	QVERIFY(Read(keyFile, Write(*key)));
	QCOMPARE(keyFile.GetName(), generated);

	iprm::CNameParam oldKeyFile;
	oldKeyFile.SetName("{6f9619ff-8b86-d011-b42d-00c04fc964ff}");
	QVERIFY(Read(*key, Write(oldKeyFile)));
	QCOMPARE(key->GetName(), QStringLiteral("{6f9619ff-8b86-d011-b42d-00c04fc964ff}"));
}


void CSecretStoreTest::testDatabaseSettings_PasswordInParam()
{
	QTemporaryDir dir;
	QVERIFY(dir.isValid());
	CStoreFixture fixture(dir.filePath("store.json"));
	SecretParamPtr passwordParam = CreateSecretParam(fixture.store, "database/password");

	icomp::TSimSharedComponentPtr<imtdb::CDatabaseAccessSettingsComp> settings;
	settings->SetIdAttr("DbName", "puma");
	settings->SetIdAttr("DbPath", "");
	settings->SetIdAttr("UserName", "puma");
	settings->SetIdAttr("Password", "password from the composition");
	settings->SetIdAttr("HostName", "localhost");
	settings->SetIntAttr("Port", 5432);
	settings->SetBoolAttr("UseSSL", false);
	settings->SetRef("PasswordParam", passwordParam);
	settings->InitComponent();

	// The password of the composition moves to the store once
	QByteArray secret;
	QCOMPARE(fixture.store->GetSecret("database/password", secret), Store::RR_FOUND);
	QCOMPARE(secret, QByteArray("password from the composition"));
	QCOMPARE(settings->GetPassword(), QStringLiteral("password from the composition"));

	// Settings files hold no password
	QVERIFY(PasswordInSettings(*settings).isEmpty());

	settings->SetPassword("changed in the settings page");
	QCOMPARE(fixture.store->GetSecret("database/password", secret), Store::RR_FOUND);
	QCOMPARE(secret, QByteArray("changed in the settings page"));

	// An old settings file with a password: it moves to the store
	imtdb::CDatabaseAccessSettings legacy;
	legacy.SetHost("db.example");
	legacy.SetPort(5433);
	legacy.SetDatabaseName("puma");
	legacy.SetUserName("puma");
	legacy.SetPassword("password of an old file");
	QVERIFY(Read(*settings, Write(legacy)));
	QCOMPARE(settings->GetHost(), QStringLiteral("db.example"));
	QCOMPARE(settings->GetPassword(), QStringLiteral("password of an old file"));
	QCOMPARE(fixture.store->GetSecret("database/password", secret), Store::RR_FOUND);
	QCOMPARE(secret, QByteArray("password of an old file"));
	QVERIFY(PasswordInSettings(*settings).isEmpty());

	// A copy (settings page) carries the password and compares equal; copied back it goes to the store
	imtdb::CDatabaseAccessSettings copy;
	QVERIFY(copy.CopyFrom(*settings));
	QCOMPARE(copy.GetPassword(), QStringLiteral("password of an old file"));
	QVERIFY(settings->IsEqual(copy));
	copy.SetPassword("edited copy");
	QVERIFY(!settings->IsEqual(copy));
	QVERIFY(settings->CopyFrom(copy));
	QCOMPARE(fixture.store->GetSecret("database/password", secret), Store::RR_FOUND);
	QCOMPARE(secret, QByteArray("edited copy"));
	QVERIFY(PasswordInSettings(*settings).isEmpty());

	// The store refuses (damaged file): the password of an old file stays in the settings and is used
	QVERIFY(WriteFile(dir.filePath("store.json"), "{ damaged"));
	passwordParam->m_now = passwordParam->m_now.addSecs(61);
	legacy.SetPassword("kept in the settings");
	QVERIFY(Read(*settings, Write(legacy)));
	QCOMPARE(settings->GetPassword(), QStringLiteral("kept in the settings"));
	QCOMPARE(PasswordInSettings(*settings), QStringLiteral("kept in the settings"));
}


void CSecretStoreTest::testStore_Status()
{
	QTemporaryDir dir;
	QVERIFY(dir.isValid());
	const QString filePath = dir.filePath("store.json");
	CStoreFixture fixture(filePath);
	Maintenance& maintenance = *fixture.store;

	Maintenance::Status status = maintenance.GetStatus();
	QVERIFY(status.isReadable);
	QVERIFY(status.isKeyMissing);
	QVERIFY(!status.isKeyAvailable);
	QCOMPARE(status.secretCount, 0);
	QVERIFY(status.problem.isEmpty());
	QCOMPARE(status.keyProtection, QStringLiteral("Test"));

	QVERIFY(fixture.store->SetSecret("a", "1"));
	QVERIFY(fixture.store->SetSecret("b", "2"));
	status = maintenance.GetStatus();
	QVERIFY(status.isKeyAvailable);
	QCOMPARE(status.secretCount, 2);
	QCOMPARE(status.keyId, imtcrypt::CMasterKeyWrapperComp::CalculateKeyId(fixture.source->m_key));
	QVERIFY(status.foreignKeyIds.isEmpty());
	QVERIFY(status.problem.isEmpty());

	// The key is lost: a problem, with the ID of the key to restore
	CStoreFixture lost(filePath);
	status = lost.store->GetStatus();
	QVERIFY(status.isKeyMissing);
	QVERIFY(!status.problem.isEmpty());
	QCOMPARE(status.foreignKeyIds, QByteArrayList({imtcrypt::CMasterKeyWrapperComp::CalculateKeyId(fixture.source->m_key)}));

	QVERIFY(WriteFile(filePath, "{ damaged"));
	status = maintenance.GetStatus();
	QVERIFY(!status.isReadable);
	QVERIFY(!status.problem.isEmpty());
}


void CSecretStoreTest::testRecovery_Document()
{
	const QByteArray masterKey(Source::KEY_SIZE, 'K');
	const QByteArray passphrase = "a long recovery passphrase";
	QString errorMessage;

	// The lowest cost keeps the test fast; the default is 2^17
	const QByteArray document = imtcrypt::CMasterKeyRecovery::CreateRecoveryDocument(masterKey, passphrase, errorMessage, 14);
	QVERIFY2(!document.isEmpty(), qPrintable(errorMessage));
	QVERIFY(!document.contains(masterKey));
	QVERIFY(!document.contains(masterKey.toBase64()));

	QByteArray key;
	QByteArray keyId;
	QVERIFY(imtcrypt::CMasterKeyRecovery::OpenRecoveryDocument(document, passphrase, key, keyId, errorMessage));
	QCOMPARE(key, masterKey);
	QCOMPARE(keyId, imtcrypt::CMasterKeyWrapperComp::CalculateKeyId(masterKey));

	QVERIFY(!imtcrypt::CMasterKeyRecovery::OpenRecoveryDocument(document, "a wrong recovery passphrase", key, keyId, errorMessage));

	// Short passphrases, wrong keys and costs out of range are refused
	QVERIFY(imtcrypt::CMasterKeyRecovery::CreateRecoveryDocument(masterKey, "short", errorMessage, 14).isEmpty());
	QVERIFY(imtcrypt::CMasterKeyRecovery::CreateRecoveryDocument(QByteArray(16, 'K'), passphrase, errorMessage, 14).isEmpty());
	QVERIFY(imtcrypt::CMasterKeyRecovery::CreateRecoveryDocument(masterKey, passphrase, errorMessage, 13).isEmpty());
	QVERIFY(imtcrypt::CMasterKeyRecovery::CreateRecoveryDocument(masterKey, passphrase, errorMessage, 21).isEmpty());

	// Changed fields: a file must not choose the cost or another key ID
	const QJsonObject root = QJsonDocument::fromJson(document).object();
	QJsonObject changed = root;
	changed.insert("keyId", "0011223344556677");
	QVERIFY(!imtcrypt::CMasterKeyRecovery::OpenRecoveryDocument(QJsonDocument(changed).toJson(), passphrase, key, keyId, errorMessage));
	changed = root;
	QJsonObject kdf = root.value("kdf").toObject();
	kdf.insert("costLog2", 30);
	changed.insert("kdf", kdf);
	QVERIFY(!imtcrypt::CMasterKeyRecovery::OpenRecoveryDocument(QJsonDocument(changed).toJson(), passphrase, key, keyId, errorMessage));
	changed = root;
	kdf = root.value("kdf").toObject();
	kdf.insert("r", 1);
	changed.insert("kdf", kdf);
	QVERIFY(!imtcrypt::CMasterKeyRecovery::OpenRecoveryDocument(QJsonDocument(changed).toJson(), passphrase, key, keyId, errorMessage));
	QVERIFY(!imtcrypt::CMasterKeyRecovery::OpenRecoveryDocument("{}", passphrase, key, keyId, errorMessage));
}


void CSecretStoreTest::testRecovery_ExportAndImport()
{
	QTemporaryDir dir;
	QVERIFY(dir.isValid());
	const QString filePath = dir.filePath("store.json");
	CStoreFixture fixture(filePath);
	QVERIFY(fixture.store->SetSecret("db/password", "database secret"));
	QVERIFY(fixture.store->SetSecret("smtp/password", "mail secret"));

	const QByteArray passphrase = "correct horse battery staple";
	QByteArray document;
	QString errorMessage;
	QVERIFY(!fixture.store->ExportRecovery("short", document, errorMessage));
	QVERIFY2(fixture.store->ExportRecovery(passphrase, document, errorMessage), qPrintable(errorMessage));

	// A key that exists is never overwritten by an import
	QVERIFY(!fixture.store->ImportRecovery(document, passphrase, errorMessage));

	// A new machine: the store file is there, the master key is not
	CStoreFixture restored(filePath);
	QByteArray secret;
	QCOMPARE(restored.store->GetSecret("db/password", secret), Store::RR_UNAVAILABLE);
	QVERIFY(!restored.store->ImportRecovery(document, "wrong but long passphrase", errorMessage));
	QVERIFY(restored.source->m_key.isEmpty());

	// The recovery file of another store does not fit these secrets
	QTemporaryDir otherDir;
	CStoreFixture other(otherDir.filePath("store.json"));
	QVERIFY(other.store->SetSecret("x", "y"));
	QByteArray otherDocument;
	QVERIFY(other.store->ExportRecovery(passphrase, otherDocument, errorMessage));
	QVERIFY(!restored.store->ImportRecovery(otherDocument, passphrase, errorMessage));
	QVERIFY(restored.source->m_key.isEmpty());

	QVERIFY2(restored.store->ImportRecovery(document, passphrase, errorMessage), qPrintable(errorMessage));
	QCOMPARE(restored.source->m_key, fixture.source->m_key);
	QCOMPARE(restored.store->GetSecret("db/password", secret), Store::RR_FOUND);
	QCOMPARE(secret, QByteArray("database secret"));
	QVERIFY(restored.store->SetSecret("ldap/bind", "directory secret"));
	QVERIFY(restored.store->GetStatus().problem.isEmpty());
}


void CSecretStoreTest::testRotation_ReplacesKeyAndKeepsValues()
{
	QTemporaryDir dir;
	QVERIFY(dir.isValid());
	const QString filePath = dir.filePath("store.json");
	CStoreFixture fixture(filePath);
	QVERIFY(fixture.store->SetSecret("a", "secret of a"));
	QVERIFY(fixture.store->SetSecret("b", "secret of b"));

	const QByteArray oldKey = fixture.source->m_key;
	const QByteArray oldKeyId = imtcrypt::CMasterKeyWrapperComp::CalculateKeyId(oldKey);
	const QJsonObject before = ReadStore(filePath).value("secrets").toObject();

	QByteArray newKeyId;
	QString errorMessage;
	QVERIFY2(fixture.store->RotateMasterKey(newKeyId, errorMessage), qPrintable(errorMessage));
	QVERIFY(newKeyId != oldKeyId);
	QVERIFY(fixture.source->m_key != oldKey);
	QCOMPARE(newKeyId, imtcrypt::CMasterKeyWrapperComp::CalculateKeyId(fixture.source->m_key));
	QVERIFY(!QFile::exists(filePath + ".rotating"));

	// Only the wrapped keys change; the values and versions stay
	const QJsonObject after = ReadStore(filePath).value("secrets").toObject();
	for (const QString& name : {QStringLiteral("a"), QStringLiteral("b")}){
		QCOMPARE(after.value(name).toObject().value("keyId").toString().toLatin1(), newKeyId);
		QCOMPARE(after.value(name).toObject().value("value"), before.value(name).toObject().value("value"));
		QCOMPARE(after.value(name).toObject().value("version"), before.value(name).toObject().value("version"));
		QVERIFY(after.value(name).toObject().value("wrappedKey") != before.value(name).toObject().value("wrappedKey"));
	}

	QByteArray secret;
	QCOMPARE(fixture.store->GetSecret("a", secret), Store::RR_FOUND);
	QCOMPARE(secret, QByteArray("secret of a"));

	// Another process starting with the new key reads everything
	CStoreFixture second(filePath);
	second.source->m_key = fixture.source->m_key;
	QCOMPARE(second.store->GetSecret("b", secret), Store::RR_FOUND);
	QCOMPARE(secret, QByteArray("secret of b"));

	// A store without a key cannot be rotated
	QTemporaryDir emptyDir;
	CStoreFixture empty(emptyDir.filePath("store.json"));
	QVERIFY(!empty.store->RotateMasterKey(newKeyId, errorMessage));
}


void CSecretStoreTest::testRotation_FailedCommitChangesNothing()
{
	QTemporaryDir dir;
	QVERIFY(dir.isValid());
	const QString filePath = dir.filePath("store.json");
	CStoreFixture fixture(filePath);
	QVERIFY(fixture.store->SetSecret("a", "secret of a"));

	QFile file(filePath);
	QVERIFY(file.open(QIODevice::ReadOnly));
	const QByteArray content = file.readAll();
	file.close();
	const QByteArray oldKey = fixture.source->m_key;

	fixture.source->m_isReplaceFailing = true;
	QByteArray newKeyId;
	QString errorMessage;
	QVERIFY(!fixture.store->RotateMasterKey(newKeyId, errorMessage));
	QCOMPARE(fixture.source->m_key, oldKey);
	QVERIFY(!QFile::exists(filePath + ".rotating"));
	QVERIFY(file.open(QIODevice::ReadOnly));
	QCOMPARE(file.readAll(), content);
	file.close();

	// The wrapper still uses the old key
	QByteArray secret;
	QCOMPARE(fixture.store->GetSecret("a", secret), Store::RR_FOUND);
	QVERIFY(fixture.store->SetSecret("b", "secret of b"));
}


void CSecretStoreTest::testRotation_InterruptedRotationIsFinished()
{
	QTemporaryDir dir;
	QVERIFY(dir.isValid());
	const QString filePath = dir.filePath("store.json");
	CStoreFixture fixture(filePath);
	QVERIFY(fixture.store->SetSecret("a", "secret of a"));

	QFile file(filePath);
	QVERIFY(file.open(QIODevice::ReadOnly));
	const QByteArray oldContent = file.readAll();
	file.close();

	QByteArray newKeyId;
	QString errorMessage;
	QVERIFY(fixture.store->RotateMasterKey(newKeyId, errorMessage));
	QVERIFY(file.open(QIODevice::ReadOnly));
	const QByteArray rotatedContent = file.readAll();
	file.close();

	// The state of a crash after the new key was kept but before the store was replaced
	QVERIFY(WriteFile(filePath, oldContent));
	QVERIFY(WriteFile(filePath + ".rotating", rotatedContent));

	CStoreFixture restarted(filePath);
	restarted.source->m_key = fixture.source->m_key;
	QByteArray secret;
	QCOMPARE(restarted.store->GetSecret("a", secret), Store::RR_FOUND);
	QCOMPARE(secret, QByteArray("secret of a"));
	QVERIFY(!QFile::exists(filePath + ".rotating"));
	QCOMPARE(ReadStore(filePath).value("secrets").toObject().value("a").toObject().value("keyId").toString().toLatin1(), newKeyId);
}


void CSecretStoreTest::testRotation_UncommittedJournalIsDropped()
{
	QTemporaryDir dir;
	QVERIFY(dir.isValid());
	const QString filePath = dir.filePath("store.json");
	CStoreFixture fixture(filePath);
	QVERIFY(fixture.store->SetSecret("a", "secret of a"));

	// A journal of a key that was never kept (crash before the commit)
	QJsonObject journal = ReadStore(filePath);
	QJsonObject secrets = journal.value("secrets").toObject();
	QJsonObject entry = secrets.value("a").toObject();
	entry.insert("keyId", "ffffffffffffffff");
	secrets.insert("a", entry);
	journal.insert("secrets", secrets);
	QVERIFY(WriteStore(filePath + ".rotating", journal));

	QByteArray secret;
	QCOMPARE(fixture.store->GetSecret("a", secret), Store::RR_FOUND);
	QVERIFY(!QFile::exists(filePath + ".rotating"));

	// A damaged journal is left for the administrator and changes nothing
	QVERIFY(WriteFile(filePath + ".rotating", "{ damaged"));
	QCOMPARE(fixture.store->GetSecret("a", secret), Store::RR_FOUND);
	QVERIFY(QFile::exists(filePath + ".rotating"));
}


void CSecretStoreTest::testRotation_StoppedCommitKeepsJournal()
{
	QTemporaryDir dir;
	QVERIFY(dir.isValid());
	const QString filePath = dir.filePath("store.json");

	icomp::TSimSharedComponentPtr<CTokenKeyWrapperComp> wrapper;
	wrapper->InitComponent();
	icomp::TSimSharedComponentPtr<imtcrypt::CFileSecretStoreComp> store;
	store->SetRef("KeyWrapper", wrapper);
	store->SetStringAttr("FilePath", filePath);
	store->InitComponent();
	QVERIFY(store->SetSecret("a", "secret of a"));
	const QByteArray oldKeyId = wrapper->GetKeyId();

	// The commit stops after the old key was relabeled and the token goes away: which key is current is unknown,
	// so the journal stays. The next session makes the new key current and the journal finishes the rotation
	wrapper->m_commitStepCount = 1;
	wrapper->m_isLostInCommit = true;
	QByteArray newKeyId;
	QString errorMessage;
	QVERIFY(!store->RotateMasterKey(newKeyId, errorMessage));
	QVERIFY(QFile::exists(filePath + ".rotating"));
	QByteArray secret;
	QCOMPARE(store->GetSecret("a", secret), Store::RR_UNAVAILABLE);
	QVERIFY(QFile::exists(filePath + ".rotating"));

	wrapper->m_isAway = false;
	QCOMPARE(store->GetSecret("a", secret), Store::RR_FOUND);
	QCOMPARE(secret, QByteArray("secret of a"));
	QVERIFY(!QFile::exists(filePath + ".rotating"));
	QVERIFY(wrapper->GetKeyId() != oldKeyId);
	QCOMPARE(ReadStore(filePath).value("secrets").toObject().value("a").toObject().value("keyId").toString().toLatin1(), wrapper->GetKeyId());

	// The commit stops at the same place but the token stays: the new key is current at once, the rotation is done
	wrapper->m_isLostInCommit = false;
	const QByteArray keyIdBefore = wrapper->GetKeyId();
	QVERIFY2(store->RotateMasterKey(newKeyId, errorMessage), qPrintable(errorMessage));
	QVERIFY(newKeyId != keyIdBefore);
	QCOMPARE(wrapper->GetKeyId(), newKeyId);
	QVERIFY(!QFile::exists(filePath + ".rotating"));
	QCOMPARE(store->GetSecret("a", secret), Store::RR_FOUND);

	// The commit fails before any change: the old key stays, the new one and the journal are dropped
	wrapper->m_commitStepCount = 0;
	const QByteArray currentKeyId = wrapper->GetKeyId();
	QVERIFY(!store->RotateMasterKey(newKeyId, errorMessage));
	QCOMPARE(wrapper->GetKeyId(), currentKeyId);
	QVERIFY(!wrapper->m_keys.contains("pending"));
	QVERIFY(!QFile::exists(filePath + ".rotating"));
	QCOMPARE(store->GetSecret("a", secret), Store::RR_FOUND);
}


void CSecretStoreTest::testWrapper_ContextIsBound()
{
	icomp::TSimSharedComponentPtr<CTestMasterKeySourceComp> source;
	source->InitComponent();
	icomp::TSimSharedComponentPtr<imtcrypt::CMasterKeyWrapperComp> wrapper;
	wrapper->SetRef("MasterKeySource", source);
	wrapper->InitComponent();

	QCOMPARE(wrapper->GetKeyState(), imtcrypt::IKeyWrapper::KS_MISSING);
	QVERIFY(wrapper->GetKeyId().isEmpty());
	QByteArray wrapped;
	QVERIFY(!wrapper->WrapKey("data key", "a", wrapped));

	QString errorMessage;
	QVERIFY(wrapper->CreateKey(errorMessage));
	QVERIFY(!wrapper->CreateKey(errorMessage));
	QCOMPARE(wrapper->GetKeyState(), imtcrypt::IKeyWrapper::KS_AVAILABLE);
	QCOMPARE(wrapper->GetKeyId().size(), 16);

	QVERIFY(wrapper->WrapKey("data key", "a", wrapped));
	QByteArray key;
	QVERIFY(wrapper->UnwrapKey(wrapped, "a", key));
	QCOMPARE(key, QByteArray("data key"));
	QVERIFY(!wrapper->UnwrapKey(wrapped, "b", key));

	// The key ID depends on the key only
	QCOMPARE(imtcrypt::CMasterKeyWrapperComp::CalculateKeyId(QByteArray(32, 'x')), imtcrypt::CMasterKeyWrapperComp::CalculateKeyId(QByteArray(32, 'x')));
	QVERIFY(imtcrypt::CMasterKeyWrapperComp::CalculateKeyId(QByteArray(32, 'x')) != imtcrypt::CMasterKeyWrapperComp::CalculateKeyId(QByteArray(32, 'y')));
}


void CSecretStoreTest::testPlatformSource_KeyFile()
{
	QTemporaryDir dir;
	QVERIFY(dir.isValid());
	const QString filePath = dir.filePath("Keys/master.key");

	// The file functions as used on Linux; on Windows the key file is DPAPI-protected
	QByteArray key;
	QString errorMessage;
	QCOMPARE(imtcrypt::CPlatformMasterKeySourceComp::LoadKeyFile(filePath, false, key, errorMessage), Source::KS_MISSING);
	QVERIFY(imtcrypt::CPlatformMasterKeySourceComp::CreateKeyFile(filePath, false, false, key, errorMessage));
	QCOMPARE(key.size(), int(Source::KEY_SIZE));
	QByteArray loaded;
	QCOMPARE(imtcrypt::CPlatformMasterKeySourceComp::LoadKeyFile(filePath, false, loaded, errorMessage), Source::KS_AVAILABLE);
	QCOMPARE(loaded, key);
	QVERIFY(!QFile::exists(filePath + ".lock"));

	// An existing key is never replaced
	QByteArray other;
	QVERIFY(!imtcrypt::CPlatformMasterKeySourceComp::CreateKeyFile(filePath, false, false, other, errorMessage));
	QCOMPARE(imtcrypt::CPlatformMasterKeySourceComp::LoadKeyFile(filePath, false, loaded, errorMessage), Source::KS_AVAILABLE);
	QCOMPARE(loaded, key);

#ifndef Q_OS_WIN
	QCOMPARE(QFile::permissions(filePath) & (QFileDevice::ReadGroup | QFileDevice::ReadOther | QFileDevice::WriteGroup | QFileDevice::WriteOther), QFileDevice::Permissions());
#endif

	// A damaged key file is an error, not a missing key
	QVERIFY(WriteFile(filePath, "short"));
	QCOMPARE(imtcrypt::CPlatformMasterKeySourceComp::LoadKeyFile(filePath, false, loaded, errorMessage), Source::KS_FAILED);
	QVERIFY(!imtcrypt::CPlatformMasterKeySourceComp::CreateKeyFile(filePath, false, false, other, errorMessage));

#if defined(Q_OS_LINUX)
	// The component without a systemd credential: the key file
	icomp::TSimSharedComponentPtr<CTestPlatformSourceComp> source;
	source->SetIdAttr("KeyName", "imtcore-master-key");
	source->SetStringAttr("KeychainService", "ImtCore");
	source->SetStringAttr("KeyFilePath", dir.filePath("component.key"));
	source->SetBoolAttr("MachineScope", false);
	source->SetBoolAttr("AllowPlainKeyFile", true);
	source->InitComponent();

	QCOMPARE(source->LoadMasterKey(loaded, errorMessage), Source::KS_MISSING);
	QVERIFY(source->CreateMasterKey(key, errorMessage));
	QCOMPARE(source->LoadMasterKey(loaded, errorMessage), Source::KS_AVAILABLE);
	QCOMPARE(loaded, key);
	QCOMPARE(source->GetProtectionName(), QStringLiteral("Key file"));

	// Without the fallback a missing credential is an error
	icomp::TSimSharedComponentPtr<CTestPlatformSourceComp> strict;
	strict->SetIdAttr("KeyName", "imtcore-master-key");
	strict->SetStringAttr("KeychainService", "ImtCore");
	strict->SetStringAttr("KeyFilePath", dir.filePath("component.key"));
	strict->SetBoolAttr("MachineScope", false);
	strict->SetBoolAttr("AllowPlainKeyFile", false);
	strict->InitComponent();
	QCOMPARE(strict->LoadMasterKey(loaded, errorMessage), Source::KS_FAILED);
	QVERIFY(!strict->CreateMasterKey(other, errorMessage));
#endif
}


void CSecretStoreTest::testPlatformSource_SystemdCredential()
{
#if defined(Q_OS_LINUX)
	QTemporaryDir dir;
	QVERIFY(dir.isValid());
	const QString credentialsDirectory = dir.filePath("credentials");
	QVERIFY(QDir().mkpath(credentialsDirectory));

	icomp::TSimSharedComponentPtr<CTestPlatformSourceComp> source;
	source->SetIdAttr("KeyName", "imtcore-master-key");
	source->SetStringAttr("KeychainService", "ImtCore");
	source->SetStringAttr("KeyFilePath", dir.filePath("fallback.key"));
	source->SetBoolAttr("MachineScope", false);
	source->SetBoolAttr("AllowPlainKeyFile", false);
	source->InitComponent();
	source->m_credentialsDirectory = credentialsDirectory;

	// The service has other credentials but not this one
	QVERIFY(WriteFile(credentialsDirectory + "/other", "x"));
	QByteArray key;
	QString errorMessage;
	QCOMPARE(source->LoadMasterKey(key, errorMessage), Source::KS_FAILED);

	const QByteArray credential(Source::KEY_SIZE, 'C');
	QVERIFY(WriteFile(credentialsDirectory + "/imtcore-master-key", credential));
	QCOMPARE(source->LoadMasterKey(key, errorMessage), Source::KS_AVAILABLE);
	QCOMPARE(key, credential);
	QCOMPARE(source->GetProtectionName(), QStringLiteral("systemd credential"));

	// The application never creates or replaces a credential
	QByteArray other;
	QVERIFY(!source->CreateMasterKey(other, errorMessage));
	QVERIFY(!QFile::exists(dir.filePath("fallback.key")));

	// A credential that is no key: an error, never a fallback to the key file
	QVERIFY(WriteFile(credentialsDirectory + "/imtcore-master-key", "not a key"));
	QCOMPARE(source->LoadMasterKey(key, errorMessage), Source::KS_FAILED);
#else
	QSKIP("systemd credentials exist on Linux only");
#endif
}


void CSecretStoreTest::testPlatformSource_StoreAndReplace()
{
#if defined(Q_OS_LINUX)
	QTemporaryDir dir;
	QVERIFY(dir.isValid());

	icomp::TSimSharedComponentPtr<CTestPlatformSourceComp> source;
	source->SetIdAttr("KeyName", "imtcore-master-key");
	source->SetStringAttr("KeychainService", "ImtCore");
	source->SetStringAttr("KeyFilePath", dir.filePath("master.key"));
	source->SetBoolAttr("MachineScope", false);
	source->SetBoolAttr("AllowPlainKeyFile", true);
	source->InitComponent();

	const QByteArray first(Source::KEY_SIZE, '1');
	const QByteArray second(Source::KEY_SIZE, '2');
	QString errorMessage;
	QVERIFY(!source->ReplaceMasterKey(second, errorMessage));
	QVERIFY(!source->StoreMasterKey(QByteArray(16, '1'), errorMessage));
	QVERIFY(source->StoreMasterKey(first, errorMessage));
	QVERIFY(!source->StoreMasterKey(second, errorMessage));

	QByteArray key;
	QCOMPARE(source->LoadMasterKey(key, errorMessage), Source::KS_AVAILABLE);
	QCOMPARE(key, first);

	QVERIFY(source->ReplaceMasterKey(second, errorMessage));
	QCOMPARE(source->LoadMasterKey(key, errorMessage), Source::KS_AVAILABLE);
	QCOMPARE(key, second);
	QVERIFY(!QFile::exists(dir.filePath("master.key.lock")));
	QCOMPARE(QFile::permissions(dir.filePath("master.key")) & (QFileDevice::ReadGroup | QFileDevice::ReadOther | QFileDevice::WriteGroup | QFileDevice::WriteOther), QFileDevice::Permissions());

	// A systemd credential is never written by the application
	const QString credentialsDirectory = dir.filePath("credentials");
	QVERIFY(QDir().mkpath(credentialsDirectory));
	QVERIFY(WriteFile(credentialsDirectory + "/imtcore-master-key", first));
	source->m_credentialsDirectory = credentialsDirectory;
	QVERIFY(!source->ReplaceMasterKey(second, errorMessage));
	QVERIFY(!source->StoreMasterKey(second, errorMessage));
	QCOMPARE(source->LoadMasterKey(key, errorMessage), Source::KS_AVAILABLE);
	QCOMPARE(key, first);
#else
	QSKIP("The key file is the master key source on Linux only");
#endif
}


void CSecretStoreTest::testTpm_BoundKey()
{
	// The part of the TPM wrapper that runs everywhere: the context is bound to the key
	const QByteArray key(32, 'k');
	const QByteArray bound = imtcrypt::CTpmKeyWrapperComp::CreateBoundKey(key, "a");
	QCOMPARE(bound.size(), 48);
	QByteArray opened;
	QVERIFY(imtcrypt::CTpmKeyWrapperComp::OpenBoundKey(bound, "a", opened));
	QCOMPARE(opened, key);
	QVERIFY(!imtcrypt::CTpmKeyWrapperComp::OpenBoundKey(bound, "b", opened));
	QVERIFY(!imtcrypt::CTpmKeyWrapperComp::OpenBoundKey(bound.left(16), "a", opened));

#if !defined(Q_OS_WIN)
	icomp::TSimSharedComponentPtr<imtcrypt::CTpmKeyWrapperComp> wrapper;
	wrapper->SetStringAttr("KeyName", "ImtCore test key");
	wrapper->SetBoolAttr("MachineKey", false);
	wrapper->InitComponent();
	QCOMPARE(wrapper->GetKeyState(), imtcrypt::IKeyWrapper::KS_FAILED);
	QString errorMessage;
	QVERIFY(!wrapper->CreateKey(errorMessage));
#endif
}


void CSecretStoreTest::testTpm_KeyInTpm()
{
#if defined(Q_OS_WIN)
	// A key of its own in the TPM of this machine, deleted at the end
	const QString keyName = QStringLiteral("ImtCore test key %1").arg(QUuid::createUuid().toString(QUuid::WithoutBraces));
	icomp::TSimSharedComponentPtr<imtcrypt::CTpmKeyWrapperComp> wrapper;
	wrapper->SetStringAttr("KeyName", keyName);
	wrapper->SetBoolAttr("MachineKey", false);
	wrapper->InitComponent();

	QString errorMessage;
	if (wrapper->GetKeyState(&errorMessage) == imtcrypt::IKeyWrapper::KS_FAILED){
		QSKIP(qPrintable(QStringLiteral("No TPM: %1").arg(errorMessage)));
	}

	const auto deleteKey = qScopeGuard([&keyName](){
		DeleteTpmTestKey(keyName);
	});

	QCOMPARE(wrapper->GetKeyState(), imtcrypt::IKeyWrapper::KS_MISSING);
	QVERIFY(wrapper->GetKeyId().isEmpty());
	QVERIFY2(wrapper->CreateKey(errorMessage), qPrintable(errorMessage));
	QVERIFY(!wrapper->CreateKey(errorMessage));
	QCOMPARE(wrapper->GetKeyState(), imtcrypt::IKeyWrapper::KS_AVAILABLE);
	const QByteArray keyId = wrapper->GetKeyId();
	QCOMPARE(keyId.size(), 16);

	// RSA-OAEP with SHA-256 in the TPM; the context is bound, a changed byte is refused
	const QByteArray dataKey(32, 'd');
	QByteArray wrapped;
	QVERIFY(wrapper->WrapKey(dataKey, "a", wrapped));
	QVERIFY(!wrapped.contains(dataKey));
	QByteArray unwrapped;
	QVERIFY(wrapper->UnwrapKey(wrapped, "a", unwrapped));
	QCOMPARE(unwrapped, dataKey);
	QVERIFY(!wrapper->UnwrapKey(wrapped, "b", unwrapped));
	QByteArray changed = wrapped;
	changed[changed.size() - 1] = char(changed[changed.size() - 1] ^ 1);
	QVERIFY(!wrapper->UnwrapKey(changed, "a", unwrapped));

	// The key never leaves the TPM and is not rotated
	QByteArray exported;
	QVERIFY(!wrapper->ExportKey(exported, errorMessage));
	QByteArray pendingKeyId;
	QVERIFY(!wrapper->CreatePendingKey(pendingKeyId, errorMessage));

	// A store with the key
	QTemporaryDir dir;
	QVERIFY(dir.isValid());
	icomp::TSimSharedComponentPtr<imtcrypt::CFileSecretStoreComp> store;
	store->SetRef("KeyWrapper", wrapper);
	store->SetStringAttr("FilePath", dir.filePath("store.json"));
	store->InitComponent();
	QVERIFY(store->SetSecret("db/password", "tpm protected"));
	QByteArray secret;
	QCOMPARE(store->GetSecret("db/password", secret), Store::RR_FOUND);
	QCOMPARE(secret, QByteArray("tpm protected"));
	QCOMPARE(wrapper->GetKeyId(), keyId);
#else
	QSKIP("The TPM key wrapper exists on Windows only");
#endif
}


void CSecretStoreTest::testPkcs11_KeyInToken()
{
	QTemporaryDir dir;
	QVERIFY(dir.isValid());
	CSoftHsmToken token(dir.path());
	if (!token.m_isReady){
		QSKIP("SoftHSM is not installed");
	}

	// A wrong PIN is an error, not a missing key
	QVERIFY(WriteFile(dir.filePath("wrong-pin"), "0000"));
	{
		auto wrongPin = token.CreateWrapper(dir.filePath("wrong-pin"));
		QString errorMessage;
		QCOMPARE(wrongPin->GetKeyState(&errorMessage), imtcrypt::IKeyWrapper::KS_FAILED);
		QVERIFY(!errorMessage.isEmpty());
		QVERIFY(!wrongPin->CreateKey(errorMessage));
	}

	auto wrapper = token.CreateWrapper();
	QCOMPARE(wrapper->GetKeyState(), imtcrypt::IKeyWrapper::KS_MISSING);
	QVERIFY(wrapper->GetKeyId().isEmpty());
	QByteArray wrapped;
	QVERIFY(!wrapper->WrapKey("data key", "a", wrapped));

	QString errorMessage;
	QVERIFY2(wrapper->CreateKey(errorMessage), qPrintable(errorMessage));
	QVERIFY(!wrapper->CreateKey(errorMessage));
	QCOMPARE(wrapper->GetKeyState(), imtcrypt::IKeyWrapper::KS_AVAILABLE);
	const QByteArray keyId = wrapper->GetKeyId();
	QCOMPARE(keyId.size(), 16);

	const QByteArray dataKey(32, 'd');
	QVERIFY(wrapper->WrapKey(dataKey, "a", wrapped));
	QVERIFY(!wrapped.contains(dataKey));
	QByteArray unwrapped;
	QVERIFY(wrapper->UnwrapKey(wrapped, "a", unwrapped));
	QCOMPARE(unwrapped, dataKey);
	QVERIFY(!wrapper->UnwrapKey(wrapped, "b", unwrapped));
	QByteArray changed = wrapped;
	changed[changed.size() - 1] = char(changed[changed.size() - 1] ^ 1);
	QVERIFY(!wrapper->UnwrapKey(changed, "a", unwrapped));

	// The key never leaves the token
	QByteArray exported;
	QVERIFY(!wrapper->ExportKey(exported, errorMessage));
	QVERIFY(!wrapper->ImportKey(QByteArray(32, 'x'), errorMessage));
	QProcess process;
	process.start("pkcs11-tool", {"--module", token.m_modulePath, "--token-label", "imt-test", "--login", "--pin", "1234", "--read-object", "--type", "secrkey", "--label", "imtcore-master-key"});
	if (process.waitForFinished(30000)){
		QVERIFY(process.exitCode() != 0 || process.readAllStandardOutput().isEmpty());
	}

	// A second instance (another process) sees the same key
	auto second = token.CreateWrapper();
	QCOMPARE(second->GetKeyId(), keyId);
	QVERIFY(second->UnwrapKey(wrapped, "a", unwrapped));
	QCOMPARE(unwrapped, dataKey);
}


void CSecretStoreTest::testPkcs11_InterruptedCommit()
{
	// A rotation stopped between the two label changes of CommitPendingKey() leaves only "<KeyLabel>.pending"
	QTemporaryDir dir;
	QVERIFY(dir.isValid());
	CSoftHsmToken token(dir.path());
	if (!token.m_isReady){
		QSKIP("SoftHSM is not installed");
	}

	QString errorMessage;
	QByteArray wrapped;
	QByteArray pendingKeyId;
	{
		auto pendingOnly = token.CreateWrapper(QString(), "imtcore-master-key.pending");
		QVERIFY2(pendingOnly->CreateKey(errorMessage), qPrintable(errorMessage));
		QVERIFY(pendingOnly->WrapKey("data key", "a", wrapped));
		pendingKeyId = pendingOnly->GetKeyId();
	}

	// The next session finishes the rotation: the new key is the current one
	auto wrapper = token.CreateWrapper();
	QCOMPARE(wrapper->GetKeyState(), imtcrypt::IKeyWrapper::KS_AVAILABLE);
	QByteArray key;
	QVERIFY(wrapper->UnwrapKey(wrapped, "a", key));
	QCOMPARE(key, QByteArray("data key"));
	QCOMPARE(wrapper->GetKeyId(), pendingKeyId);

	QProcess process;
	process.start("pkcs11-tool", {"--module", token.m_modulePath, "--token-label", "imt-test", "--login", "--pin", "1234", "--list-objects", "--type", "secrkey"});
	QVERIFY(process.waitForFinished(30000));
	const QByteArray objects = process.readAllStandardOutput();
	QVERIFY2(!objects.contains("imtcore-master-key.pending"), objects.constData());
}


void CSecretStoreTest::testPkcs11_StoreAndRotation()
{
	QTemporaryDir dir;
	QVERIFY(dir.isValid());
	CSoftHsmToken token(dir.path());
	if (!token.m_isReady){
		QSKIP("SoftHSM is not installed");
	}

	auto wrapper = token.CreateWrapper();
	const QString filePath = dir.filePath("store.json");
	icomp::TSimSharedComponentPtr<imtcrypt::CFileSecretStoreComp> store;
	store->SetRef("KeyWrapper", wrapper);
	store->SetStringAttr("FilePath", filePath);
	store->InitComponent();

	// The first secret creates the key in the token
	QVERIFY(store->SetSecret("db/password", "hsm protected"));
	QVERIFY(store->SetSecret("smtp/password", "mail"));
	QByteArray secret;
	QCOMPARE(store->GetSecret("db/password", secret), Store::RR_FOUND);
	QCOMPARE(secret, QByteArray("hsm protected"));
	const QByteArray oldKeyId = wrapper->GetKeyId();
	QVERIFY(store->GetStatus().problem.isEmpty());
	QCOMPARE(store->GetStatus().keyProtection, QStringLiteral("PKCS#11 token 'imt-test'"));

	// Recovery files are for keys that can leave the machine
	QByteArray document;
	QString errorMessage;
	QVERIFY(!store->ExportRecovery("long enough passphrase", document, errorMessage));

	QByteArray newKeyId;
	QVERIFY2(store->RotateMasterKey(newKeyId, errorMessage), qPrintable(errorMessage));
	QVERIFY(newKeyId != oldKeyId);
	QCOMPARE(wrapper->GetKeyId(), newKeyId);
	QCOMPARE(store->GetSecret("db/password", secret), Store::RR_FOUND);
	QCOMPARE(secret, QByteArray("hsm protected"));
	QCOMPARE(store->GetSecret("smtp/password", secret), Store::RR_FOUND);

	// The old key stays in the token under its retired label; no pending key is left
	QProcess process;
	process.start("pkcs11-tool", {"--module", token.m_modulePath, "--token-label", "imt-test", "--login", "--pin", "1234", "--list-objects", "--type", "secrkey"});
	QVERIFY(process.waitForFinished(30000));
	const QByteArray objects = process.readAllStandardOutput();
	QVERIFY2(objects.contains("imtcore-master-key.retired." + oldKeyId), objects.constData());
	QVERIFY(!objects.contains("imtcore-master-key.pending"));

	// A rotation that is given up removes its pending key
	QByteArray pendingKeyId;
	QVERIFY(wrapper->CreatePendingKey(pendingKeyId, errorMessage));
	wrapper->DiscardPendingKey();
	process.start("pkcs11-tool", {"--module", token.m_modulePath, "--token-label", "imt-test", "--login", "--pin", "1234", "--list-objects", "--type", "secrkey"});
	QVERIFY(process.waitForFinished(30000));
	QVERIFY(!process.readAllStandardOutput().contains("imtcore-master-key.pending"));
	QCOMPARE(wrapper->GetKeyId(), newKeyId);
}


void CSecretStoreTest::testVault_TransitKey()
{
	QTemporaryDir dir;
	QVERIFY(dir.isValid());
	QVERIFY(WriteFile(dir.filePath("token"), "file-token\n"));
	auto vault = CreateVault(dir.filePath("token"));

	QCOMPARE(vault->GetKeyState(), imtcrypt::IKeyWrapper::KS_MISSING);
	QString errorMessage;
	QVERIFY2(vault->CreateKey(errorMessage), qPrintable(errorMessage));
	QVERIFY(vault->m_keys.value("imtcore-master-key").isDerived);
	QVERIFY(!vault->CreateKey(errorMessage));
	QCOMPARE(vault->GetKeyState(), imtcrypt::IKeyWrapper::KS_AVAILABLE);
	QCOMPARE(vault->GetKeyId().size(), 16);

	// The key is read once, not before every use
	const QString keyPath = "transit/keys/imtcore-master-key";
	const int keyReadCount = vault->m_paths.count(keyPath);
	QCOMPARE(vault->GetKeyState(), imtcrypt::IKeyWrapper::KS_AVAILABLE);
	QCOMPARE(vault->m_paths.count(keyPath), keyReadCount);

	QByteArray wrapped;
	QVERIFY(vault->WrapKey("data key", "a", wrapped));
	QVERIFY(wrapped.mid(1).startsWith("vault:v1:"));
	QByteArray key;
	QVERIFY(vault->UnwrapKey(wrapped, "a", key));
	QCOMPARE(key, QByteArray("data key"));
	QVERIFY(!vault->UnwrapKey(wrapped, "b", key));

	// Rotation adds a version; the old wrapped key still decrypts, the ID stays
	const QByteArray keyId = vault->GetKeyId();
	QByteArray pendingKeyId;
	QVERIFY(vault->CreatePendingKey(pendingKeyId, errorMessage));
	QCOMPARE(pendingKeyId, keyId);
	QByteArray rewrapped;
	QVERIFY(vault->WrapKeyWithPendingKey("data key", "a", rewrapped));
	QVERIFY(rewrapped.mid(1).startsWith("vault:v2:"));
	QVERIFY(vault->CommitPendingKey(errorMessage));
	QVERIFY(vault->UnwrapKey(wrapped, "a", key));
	QVERIFY(vault->UnwrapKey(rewrapped, "a", key));

	// A key that is not derived cannot bind the context: refused. A request Vault refuses makes the key be read again
	vault->m_keys["imtcore-master-key"].isDerived = false;
	QVERIFY(!vault->UnwrapKey(wrapped, "b", key));
	QCOMPARE(vault->GetKeyState(&errorMessage), imtcrypt::IKeyWrapper::KS_FAILED);
	QCOMPARE(vault->m_paths.count(keyPath), keyReadCount + 1);
	QVERIFY(errorMessage.contains("derived"));

	// A refused token is an error, never a missing key
	auto refused = CreateVault(dir.filePath("token"));
	refused->m_validTokens.clear();
	QCOMPARE(refused->GetKeyState(), imtcrypt::IKeyWrapper::KS_FAILED);
	auto noToken = CreateVault(dir.filePath("missing-token"));
	QCOMPARE(noToken->GetKeyState(), imtcrypt::IKeyWrapper::KS_FAILED);
	QVERIFY(noToken->m_paths.isEmpty());

	QByteArray exported;
	QVERIFY(!vault->ExportKey(exported, errorMessage));
	QVERIFY(!vault->ImportKey(QByteArray(32, 'x'), errorMessage));
}


void CSecretStoreTest::testVault_AppRoleAndStore()
{
	QTemporaryDir dir;
	QVERIFY(dir.isValid());
	QVERIFY(WriteFile(dir.filePath("role-id"), "role"));
	QVERIFY(WriteFile(dir.filePath("secret-id"), "secret\n"));
	auto vault = CreateVault(QString(), dir.filePath("role-id"), dir.filePath("secret-id"));

	icomp::TSimSharedComponentPtr<imtcrypt::CFileSecretStoreComp> store;
	store->SetRef("KeyWrapper", vault);
	store->SetStringAttr("FilePath", dir.filePath("store.json"));
	store->InitComponent();

	QVERIFY(store->SetSecret("db/password", "vault protected"));
	QCOMPARE(vault->m_loginCount, 1);
	QByteArray secret;
	QCOMPARE(store->GetSecret("db/password", secret), Store::RR_FOUND);
	QCOMPARE(secret, QByteArray("vault protected"));

	// The token expires: one new login, the read goes on
	vault->m_validTokens.clear();
	QCOMPARE(store->GetSecret("db/password", secret), Store::RR_FOUND);
	QCOMPARE(vault->m_loginCount, 2);

	// A right missing in the policy is no refused token: no new login, which would use up a limited secret ID
	vault->m_deniedPaths.insert("transit/decrypt/imtcore-master-key");
	QCOMPARE(store->GetSecret("db/password", secret), Store::RR_UNAVAILABLE);
	QCOMPARE(vault->m_loginCount, 2);
	vault->m_deniedPaths.clear();
	QCOMPARE(store->GetSecret("db/password", secret), Store::RR_FOUND);

	// A wrong secret ID: the store reports it and writes nothing
	vault->m_validTokens.clear();
	vault->m_secretId = "rotated";
	QCOMPARE(store->GetSecret("db/password", secret), Store::RR_UNAVAILABLE);
	QVERIFY(!store->SetSecret("smtp/password", "mail"));
	vault->m_secretId = "secret";

	QByteArray newKeyId;
	QString errorMessage;
	QVERIFY2(store->RotateMasterKey(newKeyId, errorMessage), qPrintable(errorMessage));
	QCOMPARE(vault->m_keys.value("imtcore-master-key").versions.size(), 2);
	QCOMPARE(store->GetSecret("db/password", secret), Store::RR_FOUND);
	QCOMPARE(secret, QByteArray("vault protected"));
}



void CSecretStoreTest::testVault_HttpRequest()
{
	// The real request path against a local HTTP server: method, path, headers and body as Vault expects them.
	// The server runs in a thread of its own: the wrapper runs no events of the calling thread while it waits.
	CHttpTestServer server("{\"data\":{\"ciphertext\":\"vault:v1:abc\"}}");
	QVERIFY(server.GetPort() != 0);

	QTemporaryDir dir;
	QVERIFY(dir.isValid());
	QVERIFY(WriteFile(dir.filePath("token"), "s.token\n"));
	icomp::TSimSharedComponentPtr<imtcom::CVaultTransitKeyWrapperComp> vault;
	vault->SetStringAttr("Address", QStringLiteral("http://127.0.0.1:%1").arg(server.GetPort()));
	vault->SetStringAttr("Namespace", "team");
	vault->SetStringAttr("Mount", "transit");
	vault->SetStringAttr("KeyName", "imtcore-master-key");
	vault->SetStringAttr("TokenFilePath", dir.filePath("token"));
	vault->SetStringAttr("AppRoleMount", "approle");
	vault->SetStringAttr("RoleIdFilePath", "");
	vault->SetStringAttr("SecretIdFilePath", "");
	vault->SetStringAttr("CaCertificatePath", "");
	vault->SetIntAttr("Timeout", 5000);
	vault->InitComponent();

	// An event of the calling thread must not run during the request: it could enter the locked secret store again
	QObject eventContext;
	bool isEventRun = false;
	QTimer::singleShot(0, &eventContext, [&isEventRun](){
		isEventRun = true;
	});

	QByteArray wrapped;
	QVERIFY(vault->WrapKey("data key", "a", wrapped));
	QCOMPARE(wrapped.mid(1), QByteArray("vault:v1:abc"));
	QVERIFY(!isEventRun);

	const QByteArray request = server.GetRequest();
	QVERIFY2(request.startsWith("POST /v1/transit/encrypt/imtcore-master-key HTTP/1.1\r\n"), request.constData());
	// Header names are case-insensitive; Qt 6.8 sends them in lower case
	const QByteArray lowerRequest = request.toLower();
	QVERIFY2(lowerRequest.contains("\r\nx-vault-token: s.token\r\n"), request.constData());
	QVERIFY2(lowerRequest.contains("\r\nx-vault-namespace: team\r\n"), request.constData());
	const QJsonObject body = QJsonDocument::fromJson(request.mid(request.indexOf("\r\n\r\n") + 4)).object();
	QCOMPARE(QByteArray::fromBase64(body.value("plaintext").toString().toLatin1()), QByteArray("data key"));
	QCOMPARE(QByteArray::fromBase64(body.value("context").toString().toLatin1()), QByteArray("imtcore-wrap/v1/a"));

	// No server: an error after the timeout, never a hang
	server.Close();
	QVERIFY(!vault->WrapKey("data key", "a", wrapped));
}


void CSecretStoreTest::testSystemProtector_NoClearText()
{
	icomp::TSimSharedComponentPtr<imtcrypt::CSystemSecretProtectorComp> protector;
	protector->InitComponent();

	const QByteArray secret("sk-secret-123");
	QByteArray protectedSecret;
	QByteArray unprotectedSecret;

#ifdef Q_OS_WIN
	QVERIFY(protector->Protect(secret, protectedSecret));
	QVERIFY(!protectedSecret.contains(secret));
	QVERIFY(protector->Unprotect(protectedSecret, unprotectedSecret));
	QCOMPARE(unprotectedSecret, secret);
#else
	// No protection service of the operating system: refused, never kept as clear text
	QVERIFY(!protector->Protect(secret, protectedSecret));
	QVERIFY(!protectedSecret.contains(secret));

	// A value stored in clear text by earlier versions is refused as well
	QVERIFY(!protector->Unprotect(secret, unprotectedSecret));
	QVERIFY(unprotectedSecret.isEmpty());
#endif
}


void CSecretStoreTest::testAesProtector_KeyFromTheStore()
{
	QTemporaryDir dir;
	QVERIFY(dir.isValid());
	CStoreFixture fixture(dir.filePath("store.json"));

	const auto createProtector = [&fixture](const QByteArray& key, icomp::TSimSharedComponentPtr<imtcrypt::CAesGcmSecretProtectorComp>& protector){
		protector->SetIdAttr("Key", key);
		protector->SetIdAttr("KeyEnvironmentVariable", QByteArray("IMT_TEST_UNSET_KEY"));
		protector->SetRef("SecretStore", fixture.store);
		protector->InitComponent();
	};

	const QByteArray secret("sk-secret-123");
	QByteArray protectedSecret;
	QByteArray unprotectedSecret;
	QByteArray storedKey;

	// Reading creates no key
	icomp::TSimSharedComponentPtr<imtcrypt::CAesGcmSecretProtectorComp> first;
	createProtector(QByteArray(), first);
	QVERIFY(!first->Unprotect(QByteArray(40, 'x'), unprotectedSecret));
	QCOMPARE(fixture.store->GetSecret("protector/key", storedKey), Store::RR_NOT_FOUND);

	// The first protected secret does
	QVERIFY(first->Protect(secret, protectedSecret));
	QVERIFY(!protectedSecret.contains(secret));
	QCOMPARE(fixture.store->GetSecret("protector/key", storedKey), Store::RR_FOUND);
	QCOMPARE(QByteArray::fromBase64(storedKey).size(), 32);

	// A later start reads the same key
	icomp::TSimSharedComponentPtr<imtcrypt::CAesGcmSecretProtectorComp> second;
	createProtector(QByteArray(), second);
	QVERIFY(second->Unprotect(protectedSecret, unprotectedSecret));
	QCOMPARE(unprotectedSecret, secret);

	// A configured key has precedence, and a damaged one is not replaced silently
	icomp::TSimSharedComponentPtr<imtcrypt::CAesGcmSecretProtectorComp> configured;
	createProtector(QByteArray(32, 'k').toBase64(), configured);
	QVERIFY(!configured->Unprotect(protectedSecret, unprotectedSecret));
	icomp::TSimSharedComponentPtr<imtcrypt::CAesGcmSecretProtectorComp> damaged;
	createProtector("too short", damaged);
	QVERIFY(!damaged->Protect(secret, protectedSecret));

	// Without the master key nothing is stored and no second key is made
	CStoreFixture broken(dir.filePath("store.json"));
	icomp::TSimSharedComponentPtr<imtcrypt::CAesGcmSecretProtectorComp> unavailable;
	unavailable->SetIdAttr("KeyEnvironmentVariable", QByteArray("IMT_TEST_UNSET_KEY"));
	unavailable->SetRef("SecretStore", broken.store);
	unavailable->InitComponent();
	QVERIFY(!unavailable->Protect(secret, protectedSecret));
	QByteArray keptKey;
	QCOMPARE(fixture.store->GetSecret("protector/key", keptKey), Store::RR_FOUND);
	QCOMPARE(keptKey, storedKey);
}


I_ADD_TEST(CSecretStoreTest);

