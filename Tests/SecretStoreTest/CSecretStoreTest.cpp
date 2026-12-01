// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "CSecretStoreTest.h"


// STL includes
#include <limits>

// Qt includes
#include <QtCore/QFile>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QTemporaryDir>

// ACF includes
#include <icomp/CComponentBase.h>
#include <icomp/TSimComponentWrap.h>
#include <itest/CStandardTestExecutor.h>

// ImtCore includes
#include <imtcrypt/CFileSecretStoreComp.h>
#include <imtcrypt/CMasterKeyWrapperComp.h>
#include <imtcrypt/CPlatformMasterKeySourceComp.h>


namespace
{


typedef imtcrypt::ISecretStore Store;
typedef imtcrypt::IMasterKeySource Source;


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

		++m_createCount;
		m_key = QByteArray(KEY_SIZE, char(0x40 + m_createCount));
		key = m_key;

		return true;
	}

	virtual QString GetProtectionName() const override
	{
		return QStringLiteral("Test");
	}

	QByteArray m_key;
	bool m_isFailing = false;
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


I_ADD_TEST(CSecretStoreTest);


