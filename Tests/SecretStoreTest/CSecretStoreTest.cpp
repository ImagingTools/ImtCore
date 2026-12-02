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
#include <iprm/CNameParam.h>
#include <iprm/CTextParam.h>
#include <iser/CMemoryReadArchive.h>
#include <iser/CMemoryWriteArchive.h>
#include <icomp/TSimComponentWrap.h>
#include <itest/CStandardTestExecutor.h>

// ImtCore includes
#include <imtcrypt/CFileSecretStoreComp.h>
#include <imtcrypt/CMasterKeyRecovery.h>
#include <imtcrypt/CMasterKeyWrapperComp.h>
#include <imtcrypt/CPlatformMasterKeySourceComp.h>
#include <imtcrypt/CSecretParamComp.h>
#include <imtdb/CDatabaseAccessSettingsComp.h>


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
	settings->SetIdAttr("Pasword", "password from the composition");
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


I_ADD_TEST(CSecretStoreTest);

