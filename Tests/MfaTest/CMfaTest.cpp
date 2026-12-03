// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "CMfaTest.h"


// Qt includes
#include <QtCore/QMap>
#include <QtCore/QUrlQuery>

// ACF includes
#include <icomp/TMakeComponentWrap.h>
#include <icomp/TSimComponentWrap.h>
#include <icomp/TSimComponentsFactory.h>
#include <iprm/CEnableableParamComp.h>
#include <iser/CMemoryReadArchive.h>
#include <iser/CMemoryWriteArchive.h>
#include <ilog/CMessage.h>
#include <itest/CStandardTestExecutor.h>

// ImtCore includes
#include <imtauth/CMfaCredential.h>
#include <imtauth/CMfaManagerComp.h>
#include <imtauth/IMfaCredentialPersistence.h>
#include <imtauth/CUserInfo.h>
#include <imtbase/CObjectCollectionBase.h>
#include <imtcrypt/CAuthenticatedEncryption.h>
#include <imtcrypt/CRecoveryCodes.h>
#include <imtcrypt/ISecretStore.h>
#include <imtcrypt/CTotp.h>


namespace
{


typedef imtauth::IMfaManager Mfa;


/**
	Second factors in memory, read and written like the database collection: under the given ID, updated only if
	the stored revision is the expected one.
*/
class CTestCredentialCollectionComp:
			public icomp::CComponentBase,
			public imtbase::CObjectCollectionBase,
			virtual public imtauth::IMfaCredentialPersistence
{
public:
	typedef icomp::CComponentBase BaseClass;

	I_BEGIN_COMPONENT(CTestCredentialCollectionComp);
		I_REGISTER_INTERFACE(imtbase::IObjectCollection);
		I_REGISTER_INTERFACE(imtauth::IMfaCredentialPersistence);
	I_END_COMPONENT;

	/// When set, every write fails, as a database that went away
	bool m_isWriteFailing = false;
	/// When set, every read fails like a failed SQL query: no object, an error in the log of GetElementIds
	bool m_isReadFailing = false;
	/// When set, the rows are listed but their data cannot be read, as a row that cannot be decoded
	bool m_isDataUnreadable = false;
	/// When set, the next update finds the row changed by another request
	bool m_isNextUpdateConflicting = false;

	virtual bool GetObjectData(const Id& objectId, DataPtr& dataPtr, const iprm::IParamsSet* dataConfigurationPtr = nullptr) const override
	{
		if (m_isReadFailing || m_isDataUnreadable){
			return false;
		}

		return imtbase::CObjectCollectionBase::GetObjectData(objectId, dataPtr, dataConfigurationPtr);
	}

	virtual Ids GetElementIds(
				int offset = 0,
				int count = -1,
				const iprm::IParamsSet* selectionParamsPtr = nullptr,
				ilog::IMessageConsumer* logPtr = nullptr) const override
	{
		if (m_isReadFailing){
			if (logPtr != nullptr){
				logPtr->AddMessage(ilog::IMessageConsumer::MessagePtr(new ilog::CMessage(istd::IInformationProvider::IC_ERROR, 0, QStringLiteral("connection lost"), "CTestCredentialCollectionComp")));
			}

			return Ids();
		}

		return imtbase::CObjectCollectionBase::GetElementIds(offset, count, selectionParamsPtr, logPtr);
	}

	virtual bool SetObjectData(
				const Id& objectId,
				const istd::IChangeable& object,
				CompatibilityMode mode = CM_WITHOUT_REFS,
				const imtbase::IOperationContext* operationContextPtr = nullptr) override
	{
		if (m_isWriteFailing){
			return false;
		}

		return imtbase::CObjectCollectionBase::SetObjectData(objectId, object, mode, operationContextPtr);
	}

	// reimplemented (imtauth::IMfaCredentialPersistence)
	virtual UpdateResult UpdateCredential(const QByteArray& userObjectId, qint64 expectedRevision, const imtauth::IMfaCredential& credential) override
	{
		if (m_isWriteFailing){
			return UR_FAILED;
		}

		if (m_isNextUpdateConflicting){
			m_isNextUpdateConflicting = false;

			return UR_CONFLICT;
		}

		DataPtr dataPtr;
		if (!imtbase::CObjectCollectionBase::GetObjectData(userObjectId, dataPtr) || !dataPtr.IsValid()){
			return UR_CONFLICT;
		}

		const imtauth::IMfaCredential* storedPtr = dynamic_cast<const imtauth::IMfaCredential*>(dataPtr.GetPtr());
		if (storedPtr == nullptr || storedPtr->GetRevision() != expectedRevision){
			return UR_CONFLICT;
		}

		return imtbase::CObjectCollectionBase::SetObjectData(userObjectId, credential) ? UR_UPDATED : UR_FAILED;
	}

protected:
	virtual istd::IChangeableUniquePtr CreateObjectInstance(const QByteArray& /*typeId*/) const override
	{
		return new imtauth::CIdentifiableMfaCredential;
	}
};


/**
	Secret store in memory; it can be made unreadable.
*/
class CTestSecretStoreComp:
			public icomp::CComponentBase,
			virtual public imtcrypt::ISecretStore
{
public:
	typedef icomp::CComponentBase BaseClass;

	I_BEGIN_COMPONENT(CTestSecretStoreComp);
		I_REGISTER_INTERFACE(imtcrypt::ISecretStore);
	I_END_COMPONENT;

	virtual ReadResult GetSecret(const QByteArray& name, QByteArray& secret) const override
	{
		if (!m_isAvailable){
			return RR_UNAVAILABLE;
		}

		if (!m_secrets.contains(name)){
			return RR_NOT_FOUND;
		}

		secret = m_secrets.value(name);

		return RR_FOUND;
	}

	virtual bool SetSecret(const QByteArray& name, const QByteArray& secret) override
	{
		if (!m_isAvailable){
			return false;
		}

		m_secrets.insert(name, secret);

		return true;
	}

	virtual bool AddSecret(const QByteArray& name, const QByteArray& secret) override
	{
		if (!m_isAvailable || m_secrets.contains(name)){
			return false;
		}

		m_secrets.insert(name, secret);

		return true;
	}

	virtual bool RemoveSecret(const QByteArray& name) override
	{
		m_secrets.remove(name);

		return m_isAvailable;
	}

	virtual QByteArrayList GetSecretNames(bool* isReadPtr = nullptr) const override
	{
		if (isReadPtr != nullptr){
			*isReadPtr = m_isAvailable;
		}

		return m_isAvailable ? m_secrets.keys() : QByteArrayList();
	}

	QMap<QByteArray, QByteArray> m_secrets;
	bool m_isAvailable = true;
};


typedef icomp::TMakeComponentWrap<imtauth::CIdentifiableMfaCredential, imtauth::IMfaCredential> CCredentialComp;


/**
	Manager with a clock of the test.
*/
class CTestMfaManagerComp: public imtauth::CMfaManagerComp
{
public:
	typedef imtauth::CMfaManagerComp BaseClass;

	I_BEGIN_COMPONENT(CTestMfaManagerComp);
	I_END_COMPONENT;

	virtual qint64 GetCurrentSecsSinceEpoch() const override
	{
		return m_now;
	}

	qint64 m_now = 1700000000;
};


struct CFixture
{
	CFixture()
	{
		collection->InitComponent();
		secretStore->InitComponent();

		InitManager(manager, secretStore);
	}

	/// A manager on the collection of the fixture, e.g. another server sharing the database
	void InitManager(icomp::TSimSharedComponentPtr<CTestMfaManagerComp>& target, icomp::TSimSharedComponentPtr<CTestSecretStoreComp>& store)
	{
		target->SetRef("MfaCredentialCollection", collection);
		target->SetRef("MfaCredentialPersistence", collection);
		target->SetFactory("MfaCredentialFactory", &credentialFactory);
		target->SetRef("SecretStore", store);
		target->SetIdAttr("KeyName", "mfa/key");
		target->SetStringAttr("Issuer", "Puma");
		target->SetIdAttr("CredentialTypeId", "MfaCredential");
		target->SetBoolAttr("RequiredForAdministrators", true);
		target->SetBoolAttr("RequiredForAll", false);
		target->SetIdAttr("SuperuserId", "su");
		target->SetIntAttr("TimeWindow", 1);
		target->InitComponent();
	}

	CTestMfaManagerComp& Manager()
	{
		return manager.GetImpl();
	}

	QByteArray CodeAt(const QByteArray& secretBase32, qint64 time)
	{
		QByteArray secret;
		imtcrypt::CTotp::DecodeBase32(secretBase32, secret);

		return imtcrypt::CTotp::ComputeCode(secret, quint64(imtcrypt::CTotp::GetTimeStep(time)));
	}

	/// Enrolls the user and returns his recovery codes
	QByteArrayList Enroll(const QByteArray& userObjectId, QByteArray& secretBase32)
	{
		QString uri;
		QString errorMessage;
		if (!Manager().BeginEnrollment(userObjectId, "alice", secretBase32, uri, errorMessage)){
			return QByteArrayList();
		}

		QByteArrayList recoveryCodes;
		Manager().CompleteEnrollment(userObjectId, CodeAt(secretBase32, Manager().m_now), recoveryCodes, errorMessage);

		return recoveryCodes;
	}

	icomp::TSimSharedComponentPtr<CTestCredentialCollectionComp> collection;
	icomp::TSimSharedComponentPtr<CTestSecretStoreComp> secretStore;
	icomp::TSimComponentsFactory<CCredentialComp> credentialFactory;
	icomp::TSimSharedComponentPtr<CTestMfaManagerComp> manager;
};


} // anonymous namespace


void CMfaTest::testTotp_Rfc6238Vectors()
{
	// RFC 6238, Appendix B, SHA1 with the 20-byte secret "12345678901234567890"; 6 digits are the last 6 of the 8-digit values
	const QByteArray secret("12345678901234567890");
	QCOMPARE(imtcrypt::CTotp::ComputeCode(secret, quint64(imtcrypt::CTotp::GetTimeStep(59))), QByteArray("287082"));
	QCOMPARE(imtcrypt::CTotp::ComputeCode(secret, quint64(imtcrypt::CTotp::GetTimeStep(1111111109))), QByteArray("081804"));
	QCOMPARE(imtcrypt::CTotp::ComputeCode(secret, quint64(imtcrypt::CTotp::GetTimeStep(1111111111))), QByteArray("050471"));
	QCOMPARE(imtcrypt::CTotp::ComputeCode(secret, quint64(imtcrypt::CTotp::GetTimeStep(1234567890))), QByteArray("005924"));
	QCOMPARE(imtcrypt::CTotp::ComputeCode(secret, quint64(imtcrypt::CTotp::GetTimeStep(2000000000))), QByteArray("279037"));
	QCOMPARE(imtcrypt::CTotp::ComputeCode(secret, quint64(imtcrypt::CTotp::GetTimeStep(20000000000LL))), QByteArray("353130"));

	// RFC 4226, Appendix D (HOTP)
	QCOMPARE(imtcrypt::CTotp::ComputeCode(secret, 0), QByteArray("755224"));
	QCOMPARE(imtcrypt::CTotp::ComputeCode(secret, 9), QByteArray("520489"));
	QVERIFY(imtcrypt::CTotp::ComputeCode(QByteArray(), 0).isEmpty());
}


void CMfaTest::testTotp_VerifyWindowAndReplay()
{
	const QByteArray secret("12345678901234567890");
	const qint64 time = 1111111111;
	const qint64 step = imtcrypt::CTotp::GetTimeStep(time);
	qint64 matchedStep = -1;

	QVERIFY(imtcrypt::CTotp::VerifyCode(secret, "050471", time, 1, -1, matchedStep));
	QCOMPARE(matchedStep, step);
	QVERIFY(imtcrypt::CTotp::VerifyCode(secret, "050 471", time, 1, -1, matchedStep));

	// The previous and the next step are accepted, two steps away is not
	const QByteArray previousCode = imtcrypt::CTotp::ComputeCode(secret, quint64(step - 1));
	const QByteArray nextCode = imtcrypt::CTotp::ComputeCode(secret, quint64(step + 1));
	const QByteArray farCode = imtcrypt::CTotp::ComputeCode(secret, quint64(step + 2));
	QVERIFY(imtcrypt::CTotp::VerifyCode(secret, previousCode, time, 1, -1, matchedStep));
	QCOMPARE(matchedStep, step - 1);
	QVERIFY(imtcrypt::CTotp::VerifyCode(secret, nextCode, time, 1, -1, matchedStep));
	QVERIFY(!imtcrypt::CTotp::VerifyCode(secret, farCode, time, 1, -1, matchedStep));
	QVERIFY(!imtcrypt::CTotp::VerifyCode(secret, previousCode, time, 0, -1, matchedStep));

	// A used step and older ones do not match again
	QVERIFY(!imtcrypt::CTotp::VerifyCode(secret, "050471", time, 1, step, matchedStep));
	QVERIFY(!imtcrypt::CTotp::VerifyCode(secret, previousCode, time, 1, step - 1, matchedStep));
	QVERIFY(imtcrypt::CTotp::VerifyCode(secret, nextCode, time, 1, step, matchedStep));

	// Malformed codes
	QVERIFY(!imtcrypt::CTotp::VerifyCode(secret, "05047", time, 1, -1, matchedStep));
	QVERIFY(!imtcrypt::CTotp::VerifyCode(secret, "0504711", time, 1, -1, matchedStep));
	QVERIFY(!imtcrypt::CTotp::VerifyCode(secret, "05047a", time, 1, -1, matchedStep));
	QVERIFY(!imtcrypt::CTotp::VerifyCode(QByteArray(), "050471", time, 1, -1, matchedStep));
}


void CMfaTest::testBase32_RoundTrip()
{
	// RFC 4648, section 10
	QCOMPARE(imtcrypt::CTotp::EncodeBase32("foobar"), QByteArray("MZXW6YTBOI"));
	QCOMPARE(imtcrypt::CTotp::EncodeBase32("f"), QByteArray("MY"));

	QByteArray decoded;
	QVERIFY(imtcrypt::CTotp::DecodeBase32("mzxw 6ytb oi======", decoded));
	QCOMPARE(decoded, QByteArray("foobar"));
	QVERIFY(!imtcrypt::CTotp::DecodeBase32("MZXW1", decoded));

	const QByteArray secret = imtcrypt::CTotp::GenerateSecret();
	QCOMPARE(secret.size(), int(imtcrypt::CTotp::SECRET_SIZE));
	QVERIFY(imtcrypt::CTotp::DecodeBase32(imtcrypt::CTotp::EncodeBase32(secret), decoded));
	QCOMPARE(decoded, secret);

	const QString uri = imtcrypt::CTotp::CreateOtpAuthUri("Puma", "alice@example.com", "foobar");
	QVERIFY(uri.startsWith("otpauth://totp/Puma:alice%40example.com?"));
	const QUrlQuery query(QUrl(uri).query());
	QCOMPARE(query.queryItemValue("secret"), QString("MZXW6YTBOI"));
	QCOMPARE(query.queryItemValue("digits"), QString("6"));
	QCOMPARE(query.queryItemValue("period"), QString("30"));
}


void CMfaTest::testEncryption_RoundTripAndTampering()
{
	const QByteArray key(32, 'k');
	const QByteArray encrypted = imtcrypt::CAuthenticatedEncryption::Encrypt(key, "secret value", "user-1");
	QVERIFY(!encrypted.isEmpty());
	QVERIFY(!encrypted.contains("secret value"));
	QVERIFY(encrypted != imtcrypt::CAuthenticatedEncryption::Encrypt(key, "secret value", "user-1"));

	QByteArray plainText;
	QVERIFY(imtcrypt::CAuthenticatedEncryption::Decrypt(key, encrypted, "user-1", plainText));
	QCOMPARE(plainText, QByteArray("secret value"));

	// Another owner, another key, a changed byte
	QVERIFY(!imtcrypt::CAuthenticatedEncryption::Decrypt(key, encrypted, "user-2", plainText));
	QVERIFY(plainText.isEmpty());
	QVERIFY(!imtcrypt::CAuthenticatedEncryption::Decrypt(QByteArray(32, 'x'), encrypted, "user-1", plainText));
	for (int index = 0; index < encrypted.size(); ++index){
		QByteArray changed = encrypted;
		changed[index] = char(changed[index] ^ 0x01);
		QVERIFY2(!imtcrypt::CAuthenticatedEncryption::Decrypt(key, changed, "user-1", plainText), qPrintable(QString::number(index)));
	}

	QVERIFY(!imtcrypt::CAuthenticatedEncryption::Decrypt(key, encrypted.left(20), "user-1", plainText));
	QVERIFY(imtcrypt::CAuthenticatedEncryption::Encrypt(QByteArray(16, 'k'), "x", "y").isEmpty());
}


void CMfaTest::testKey_CreatedOnceAndShared()
{
	CFixture fixture;
	CTestMfaManagerComp& manager = fixture.Manager();

	// No key before the first enrollment: a sign-in check does not create one
	QCOMPARE(manager.VerifyCode("user-1", "123456"), Mfa::VR_NOT_ENROLLED);
	QVERIFY(!fixture.secretStore->m_secrets.contains("mfa/key"));

	QByteArray secretBase32;
	QCOMPARE(fixture.Enroll("user-1", secretBase32).size(), int(imtcrypt::CRecoveryCodes::CODE_COUNT));
	const QByteArray storedKey = fixture.secretStore->m_secrets.value("mfa/key");
	const QByteArray::FromBase64Result decodedKey = QByteArray::fromBase64Encoding(storedKey, QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals);
	QVERIFY(decodedKey);
	QCOMPARE(decodedKey.decoded.size(), int(imtcrypt::CAuthenticatedEncryption::KEY_SIZE));

	// Another server sharing the store and the database reads the same key and keeps it
	icomp::TSimSharedComponentPtr<CTestMfaManagerComp> other;
	fixture.InitManager(other, fixture.secretStore);
	other.GetImpl().m_now = manager.m_now + 30;
	QCOMPARE(other.GetImpl().VerifyCode("user-1", fixture.CodeAt(secretBase32, other.GetImpl().m_now)), Mfa::VR_ACCEPTED);

	QByteArray otherSecret;
	QVERIFY(fixture.Enroll("user-2", otherSecret).size() > 0);
	QCOMPARE(fixture.secretStore->m_secrets.value("mfa/key"), storedKey);

	// A key put into the store before is used, not replaced
	CFixture prepared;
	const QByteArray presetKey = QByteArray(32, 'p').toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals);
	prepared.secretStore->m_secrets.insert("mfa/key", presetKey);
	QVERIFY(prepared.Enroll("user-1", secretBase32).size() > 0);
	QCOMPARE(prepared.secretStore->m_secrets.value("mfa/key"), presetKey);
}


void CMfaTest::testRecoveryCodes_HashAndVerify()
{
	const QByteArrayList codes = imtcrypt::CRecoveryCodes::GenerateCodes();
	QCOMPARE(codes.size(), int(imtcrypt::CRecoveryCodes::CODE_COUNT));
	QCOMPARE(QSet<QByteArray>(codes.cbegin(), codes.cend()).size(), codes.size());
	for (const QByteArray& code : codes){
		QCOMPARE(code.size(), 11);
		QCOMPARE(code.at(5), '-');
	}

	const QByteArray hash = imtcrypt::CRecoveryCodes::HashCode(codes[0]);
	QVERIFY(!hash.contains(codes[0]));
	QVERIFY(imtcrypt::CRecoveryCodes::VerifyCode(codes[0], hash));
	QVERIFY(imtcrypt::CRecoveryCodes::VerifyCode(codes[0].toLower().replace('-', ' '), hash));
	QVERIFY(!imtcrypt::CRecoveryCodes::VerifyCode(codes[1], hash));
	QVERIFY(hash != imtcrypt::CRecoveryCodes::HashCode(codes[0]));
	QVERIFY(!imtcrypt::CRecoveryCodes::VerifyCode(codes[0], "damaged"));
	QVERIFY(imtcrypt::CRecoveryCodes::HashCode("SHORT").isEmpty());
}


void CMfaTest::testManager_EnrollmentAndSignIn()
{
	CFixture fixture;
	CTestMfaManagerComp& manager = fixture.Manager();
	const QByteArray userId = "user-1";

	QVERIFY(!manager.IsEnrolled(userId));
	QCOMPARE(manager.VerifyCode(userId, "123456"), Mfa::VR_NOT_ENROLLED);

	QByteArray secretBase32;
	QString uri;
	QString errorMessage;
	QVERIFY(manager.BeginEnrollment(userId, "alice", secretBase32, uri, errorMessage));
	QVERIFY(uri.contains(QString::fromLatin1(secretBase32)));
	QVERIFY(uri.contains("issuer=Puma"));
	QVERIFY(!manager.IsEnrolled(userId));

	// A wrong code does not finish the enrollment
	QByteArrayList recoveryCodes;
	QVERIFY(manager.CompleteEnrollment(userId, "000000", recoveryCodes, errorMessage) == Mfa::ER_REJECTED || fixture.CodeAt(secretBase32, manager.m_now) == "000000");
	QCOMPARE(manager.CompleteEnrollment(userId, fixture.CodeAt(secretBase32, manager.m_now), recoveryCodes, errorMessage), Mfa::ER_COMPLETED);
	QCOMPARE(recoveryCodes.size(), 10);
	QVERIFY(manager.IsEnrolled(userId));

	// The secret is stored encrypted only
	imtbase::IObjectCollection::DataPtr dataPtr;
	QVERIFY(fixture.collection->GetObjectData(userId, dataPtr));
	const imtauth::IMfaCredential* storedPtr = dynamic_cast<const imtauth::IMfaCredential*>(dataPtr.GetPtr());
	QVERIFY(storedPtr != nullptr);
	QByteArray secret;
	imtcrypt::CTotp::DecodeBase32(secretBase32, secret);
	QVERIFY(!storedPtr->GetEncryptedSecret().contains(secret));
	QVERIFY(!storedPtr->GetRecoveryCodeHashes().join().contains(recoveryCodes[0]));

	// The code of the enrollment is used; the next step's code works once
	QCOMPARE(manager.VerifyCode(userId, fixture.CodeAt(secretBase32, manager.m_now)), Mfa::VR_REJECTED);
	manager.m_now += 30;
	const QByteArray code = fixture.CodeAt(secretBase32, manager.m_now);
	QCOMPARE(manager.VerifyCode(userId, code), Mfa::VR_ACCEPTED);
	QCOMPARE(manager.VerifyCode(userId, code), Mfa::VR_REJECTED);

	// Codes of another user's secret or far in time do not work
	manager.m_now += 30;
	QCOMPARE(manager.VerifyCode(userId, fixture.CodeAt(secretBase32, manager.m_now + 120)), Mfa::VR_REJECTED);

	// A storage that fails refuses the code, so it cannot be replayed later
	fixture.collection->m_isWriteFailing = true;
	QCOMPARE(manager.VerifyCode(userId, fixture.CodeAt(secretBase32, manager.m_now)), Mfa::VR_UNAVAILABLE);
	fixture.collection->m_isWriteFailing = false;

	const Mfa::Status status = manager.GetStatus(userId, imtauth::CUserInfo());
	QVERIFY(status.isEnrolled);
	QCOMPARE(status.recoveryCodesLeft, 10);

	QVERIFY(manager.RemoveEnrollment(userId, errorMessage));
	QVERIFY(!manager.IsEnrolled(userId));
	QCOMPARE(manager.VerifyCode(userId, fixture.CodeAt(secretBase32, manager.m_now)), Mfa::VR_NOT_ENROLLED);
}


void CMfaTest::testManager_FailedReadIsNotNotEnrolled()
{
	CFixture fixture;
	CTestMfaManagerComp& manager = fixture.Manager();
	const QByteArray userId = "user-1";

	// No row and a readable table: not set up
	bool isRead = false;
	QVERIFY(!manager.IsEnrolled(userId, &isRead));
	QVERIFY(isRead);

	QByteArray secretBase32;
	QString uri;
	QString errorMessage;
	QByteArrayList recoveryCodes;
	QVERIFY(manager.BeginEnrollment(userId, "alice", secretBase32, uri, errorMessage));
	QCOMPARE(manager.CompleteEnrollment(userId, fixture.CodeAt(secretBase32, manager.m_now), recoveryCodes, errorMessage), Mfa::ER_COMPLETED);
	manager.m_now += 30;

	// A table that cannot be read says so; the code is refused, not skipped
	fixture.collection->m_isReadFailing = true;
	QVERIFY(!manager.IsEnrolled(userId, &isRead));
	QVERIFY(!isRead);
	QCOMPARE(manager.VerifyCode(userId, fixture.CodeAt(secretBase32, manager.m_now)), Mfa::VR_UNAVAILABLE);
	QVERIFY(!manager.GetStatus(userId, imtauth::CUserInfo()).isRead);
	QVERIFY(!manager.BeginEnrollment("user-2", "bob", secretBase32, uri, errorMessage));
	QVERIFY(!manager.RegenerateRecoveryCodes(userId, recoveryCodes, errorMessage));
	fixture.collection->m_isReadFailing = false;

	QVERIFY(manager.IsEnrolled(userId, &isRead));
	QVERIFY(isRead);
	QCOMPARE(manager.VerifyCode(userId, fixture.CodeAt(secretBase32, manager.m_now)), Mfa::VR_ACCEPTED);

	// A stored row that cannot be read is no missing second factor
	manager.m_now += 30;
	fixture.collection->m_isDataUnreadable = true;
	QVERIFY(!manager.IsEnrolled(userId, &isRead));
	QVERIFY(!isRead);
	QCOMPARE(manager.VerifyCode(userId, fixture.CodeAt(secretBase32, manager.m_now)), Mfa::VR_UNAVAILABLE);
	QVERIFY(!manager.GetStatus(userId, imtauth::CUserInfo()).isRead);
	QVERIFY(!manager.IsEnrolled("user-2", &isRead));
	QVERIFY(isRead);
	fixture.collection->m_isDataUnreadable = false;
	QCOMPARE(manager.VerifyCode(userId, fixture.CodeAt(secretBase32, manager.m_now)), Mfa::VR_ACCEPTED);

	// An entry of another user under this ID (a collection that ignores the ID) proves nothing
	imtauth::CIdentifiableMfaCredential foreign;
	foreign.SetUserId("user-3");
	QVERIFY(fixture.collection->InsertNewObject("MfaCredential", QString(), QString(), &foreign, "user-3-row") == "user-3-row");
	imtbase::IObjectCollection::DataPtr dataPtr;
	QVERIFY(fixture.collection->GetObjectData("user-3-row", dataPtr));
	QVERIFY(!manager.IsEnrolled("user-3-row", &isRead));
	QVERIFY(!isRead);
	QCOMPARE(manager.VerifyCode("user-3-row", "123456"), Mfa::VR_UNAVAILABLE);

	// The administrator reset removes such an entry
	QVERIFY(manager.RemoveEnrollment("user-3-row", errorMessage));
	QVERIFY(!manager.IsEnrolled("user-3-row", &isRead));
	QVERIFY(isRead);
}


void CMfaTest::testManager_RecoveryCodeIsUsedOnce()
{
	CFixture fixture;
	CTestMfaManagerComp& manager = fixture.Manager();
	QByteArray secretBase32;
	const QByteArrayList recoveryCodes = fixture.Enroll("user-1", secretBase32);
	QCOMPARE(recoveryCodes.size(), 10);

	QCOMPARE(manager.VerifyCode("user-1", recoveryCodes[3].toLower()), Mfa::VR_RECOVERY_CODE_ACCEPTED);
	QCOMPARE(manager.VerifyCode("user-1", recoveryCodes[3]), Mfa::VR_REJECTED);
	QCOMPARE(manager.GetStatus("user-1", imtauth::CUserInfo()).recoveryCodesLeft, 9);

	// A recovery code of another user does not work
	QByteArray otherSecret;
	const QByteArrayList otherCodes = fixture.Enroll("user-2", otherSecret);
	QCOMPARE(manager.VerifyCode("user-1", otherCodes[0]), Mfa::VR_REJECTED);

	// Not removed from the storage: refused
	fixture.collection->m_isWriteFailing = true;
	QCOMPARE(manager.VerifyCode("user-1", recoveryCodes[4]), Mfa::VR_UNAVAILABLE);
	fixture.collection->m_isWriteFailing = false;

	QByteArrayList newCodes;
	QString errorMessage;
	QVERIFY(manager.RegenerateRecoveryCodes("user-1", newCodes, errorMessage));
	QCOMPARE(manager.VerifyCode("user-1", recoveryCodes[5]), Mfa::VR_REJECTED);
	QCOMPARE(manager.VerifyCode("user-1", newCodes[0]), Mfa::VR_RECOVERY_CODE_ACCEPTED);
}


void CMfaTest::testManager_RequiredForAdministrators()
{
	CFixture fixture;
	CTestMfaManagerComp& manager = fixture.Manager();

	imtauth::CUserInfo superuser;
	superuser.SetId("su");
	imtauth::CUserInfo user;
	user.SetId("alice");

	QVERIFY(manager.IsRequired(superuser));
	QVERIFY(!manager.IsRequired(user));

	icomp::TSimSharedComponentPtr<iprm::CEnableableParamComp> forAll;
	forAll->InitComponent();
	icomp::TSimSharedComponentPtr<iprm::CEnableableParamComp> forAdministrators;
	forAdministrators->InitComponent();

	icomp::TSimSharedComponentPtr<CTestMfaManagerComp> configured;
	configured->SetRef("MfaCredentialCollection", fixture.collection);
	configured->SetRef("MfaCredentialPersistence", fixture.collection);
	configured->SetFactory("MfaCredentialFactory", &fixture.credentialFactory);
	configured->SetRef("SecretStore", fixture.secretStore);
	configured->SetIdAttr("KeyName", "mfa/key");
	configured->SetRef("RequiredForAllParam", forAll);
	configured->SetRef("RequiredForAdministratorsParam", forAdministrators);
	configured->SetIdAttr("CredentialTypeId", "MfaCredential");
	configured->SetIdAttr("SuperuserId", "su");
	configured->SetIntAttr("TimeWindow", 1);
	configured->InitComponent();
	CTestMfaManagerComp& configuredManager = configured.GetImpl();

	static_cast<iprm::IEnableableParam&>(forAll.GetImpl()).SetEnabled(true);
	static_cast<iprm::IEnableableParam&>(forAdministrators.GetImpl()).SetEnabled(false);
	QVERIFY(configuredManager.IsRequired(user));

	static_cast<iprm::IEnableableParam&>(forAll.GetImpl()).SetEnabled(false);
	QVERIFY(!configuredManager.IsRequired(superuser));

	static_cast<iprm::IEnableableParam&>(forAdministrators.GetImpl()).SetEnabled(true);
	QVERIFY(configuredManager.IsRequired(superuser));
	QVERIFY(!configuredManager.IsRequired(user));
}


void CMfaTest::testManager_WithoutKeyFailsClosed()
{
	CFixture fixture;
	CTestMfaManagerComp& manager = fixture.Manager();
	QByteArray secretBase32;
	QVERIFY(fixture.Enroll("user-1", secretBase32).size() > 0);
	const qint64 now = manager.m_now + 30;

	// A store that cannot be read: no code is accepted, no enrollment is made
	icomp::TSimSharedComponentPtr<CTestSecretStoreComp> unavailableStore;
	unavailableStore->InitComponent();
	unavailableStore->m_isAvailable = false;
	icomp::TSimSharedComponentPtr<CTestMfaManagerComp> unavailable;
	fixture.InitManager(unavailable, unavailableStore);
	unavailable.GetImpl().m_now = now;
	QCOMPARE(unavailable.GetImpl().VerifyCode("user-1", fixture.CodeAt(secretBase32, now)), Mfa::VR_UNAVAILABLE);

	QString uri;
	QString errorMessage;
	QByteArray otherSecret;
	QVERIFY(!unavailable.GetImpl().BeginEnrollment("user-2", "bob", otherSecret, uri, errorMessage));

	// A store without the key (lost or another store) does not get a new one at a sign-in check
	icomp::TSimSharedComponentPtr<CTestSecretStoreComp> emptyStore;
	emptyStore->InitComponent();
	icomp::TSimSharedComponentPtr<CTestMfaManagerComp> withoutKey;
	fixture.InitManager(withoutKey, emptyStore);
	withoutKey.GetImpl().m_now = now;
	QCOMPARE(withoutKey.GetImpl().VerifyCode("user-1", fixture.CodeAt(secretBase32, now)), Mfa::VR_UNAVAILABLE);
	QVERIFY(!emptyStore->m_secrets.contains("mfa/key"));

	// Another key cannot decrypt the secret
	icomp::TSimSharedComponentPtr<CTestSecretStoreComp> otherKeyStore;
	otherKeyStore->InitComponent();
	otherKeyStore->m_secrets.insert("mfa/key", QByteArray(32, 'x').toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals));
	icomp::TSimSharedComponentPtr<CTestMfaManagerComp> otherKey;
	fixture.InitManager(otherKey, otherKeyStore);
	otherKey.GetImpl().m_now = now;
	QCOMPARE(otherKey.GetImpl().VerifyCode("user-1", fixture.CodeAt(secretBase32, now)), Mfa::VR_UNAVAILABLE);

	// A damaged key is no key
	icomp::TSimSharedComponentPtr<CTestSecretStoreComp> damagedStore;
	damagedStore->InitComponent();
	damagedStore->m_secrets.insert("mfa/key", "short");
	icomp::TSimSharedComponentPtr<CTestMfaManagerComp> damaged;
	fixture.InitManager(damaged, damagedStore);
	damaged.GetImpl().m_now = now;
	QCOMPARE(damaged.GetImpl().VerifyCode("user-1", fixture.CodeAt(secretBase32, now)), Mfa::VR_UNAVAILABLE);
	QVERIFY(!damaged.GetImpl().BeginEnrollment("user-2", "bob", otherSecret, uri, errorMessage));
	QCOMPARE(damagedStore->m_secrets.value("mfa/key"), QByteArray("short"));

	// The store of the fixture still works
	QCOMPARE(manager.VerifyCode("user-1", fixture.CodeAt(secretBase32, now)), Mfa::VR_ACCEPTED);
}


void CMfaTest::testManager_EnrollmentExpiresAndNeedsRemovalForSecondApp()
{
	CFixture fixture;
	CTestMfaManagerComp& manager = fixture.Manager();

	QByteArray secretBase32;
	QString uri;
	QString errorMessage;
	QVERIFY(manager.BeginEnrollment("user-1", "alice", secretBase32, uri, errorMessage));
	manager.m_now += imtauth::CMfaManagerComp::ENROLLMENT_TIMEOUT + 1;

	QByteArrayList recoveryCodes;
	QCOMPARE(manager.CompleteEnrollment("user-1", fixture.CodeAt(secretBase32, manager.m_now), recoveryCodes, errorMessage), Mfa::ER_FAILED);
	QVERIFY(!manager.IsEnrolled("user-1"));

	// Without a waiting enrollment
	QCOMPARE(manager.CompleteEnrollment("user-3", "123456", recoveryCodes, errorMessage), Mfa::ER_FAILED);

	fixture.Enroll("user-1", secretBase32);
	QVERIFY(manager.IsEnrolled("user-1"));
	QByteArray secondSecret;
	QVERIFY(!manager.BeginEnrollment("user-1", "alice", secondSecret, uri, errorMessage));
	QVERIFY(errorMessage.contains("already"));
}


void CMfaTest::testManager_StaleEnrollmentKeepsFactor()
{
	CFixture fixture;
	CTestMfaManagerComp& manager = fixture.Manager();

	QByteArray firstSecret;
	QByteArray secondSecret;
	QString uri;
	QString errorMessage;
	QVERIFY(manager.BeginEnrollment("user-1", "alice", firstSecret, uri, errorMessage));

	QByteArrayList recoveryCodes;
	QCOMPARE(manager.CompleteEnrollment("user-1", fixture.CodeAt(firstSecret, manager.m_now), recoveryCodes, errorMessage), Mfa::ER_COMPLETED);

	imtbase::IObjectCollection::DataPtr dataPtr;
	QVERIFY(fixture.collection->GetObjectData("user-1", dataPtr));
	const imtauth::IMfaCredential* storedPtr = dynamic_cast<const imtauth::IMfaCredential*>(dataPtr.GetPtr());
	QVERIFY(storedPtr != nullptr);
	const QByteArray storedSecret = storedPtr->GetEncryptedSecret();

	// A pending enrollment does not replace the second factor that was set up meanwhile (another tab, another server)
	QVERIFY(!manager.BeginEnrollment("user-1", "alice", secondSecret, uri, errorMessage));
	QVERIFY(manager.RemoveEnrollment("user-1", errorMessage));
	QVERIFY(manager.BeginEnrollment("user-1", "alice", secondSecret, uri, errorMessage));
	imtauth::CIdentifiableMfaCredential concurrent;
	concurrent.SetUserId("user-1");
	concurrent.SetEncryptedSecret(storedSecret);
	QVERIFY(fixture.collection->InsertNewObject("MfaCredential", QString(), QString(), &concurrent, "user-1") == "user-1");

	QByteArrayList secondCodes;
	QCOMPARE(manager.CompleteEnrollment("user-1", fixture.CodeAt(secondSecret, manager.m_now), secondCodes, errorMessage), Mfa::ER_FAILED);
	QVERIFY(errorMessage.contains("already"));
	QVERIFY(secondCodes.isEmpty());

	QVERIFY(fixture.collection->GetObjectData("user-1", dataPtr));
	storedPtr = dynamic_cast<const imtauth::IMfaCredential*>(dataPtr.GetPtr());
	QVERIFY(storedPtr != nullptr);
	QCOMPARE(storedPtr->GetEncryptedSecret(), storedSecret);

	// The pending enrollment is gone
	QCOMPARE(manager.CompleteEnrollment("user-1", fixture.CodeAt(secondSecret, manager.m_now), secondCodes, errorMessage), Mfa::ER_FAILED);
}


void CMfaTest::testManager_ConcurrentUseIsRejected()
{
	CFixture fixture;
	CTestMfaManagerComp& manager = fixture.Manager();
	QByteArray secretBase32;
	const QByteArrayList recoveryCodes = fixture.Enroll("user-1", secretBase32);
	QCOMPARE(recoveryCodes.size(), 10);

	// Another request used the second factor between the read and the write: this one loses
	manager.m_now += 30;
	fixture.collection->m_isNextUpdateConflicting = true;
	QCOMPARE(manager.VerifyCode("user-1", fixture.CodeAt(secretBase32, manager.m_now)), Mfa::VR_REJECTED);
	fixture.collection->m_isNextUpdateConflicting = true;
	QCOMPARE(manager.VerifyCode("user-1", recoveryCodes[0]), Mfa::VR_REJECTED);
	QCOMPARE(manager.GetStatus("user-1", imtauth::CUserInfo()).recoveryCodesLeft, 10);

	// Every accepted use advances the stored revision
	imtbase::IObjectCollection::DataPtr dataPtr;
	QVERIFY(fixture.collection->GetObjectData("user-1", dataPtr));
	const qint64 revision = dynamic_cast<const imtauth::IMfaCredential*>(dataPtr.GetPtr())->GetRevision();
	QCOMPARE(manager.VerifyCode("user-1", recoveryCodes[0]), Mfa::VR_RECOVERY_CODE_ACCEPTED);
	QVERIFY(fixture.collection->GetObjectData("user-1", dataPtr));
	QCOMPARE(dynamic_cast<const imtauth::IMfaCredential*>(dataPtr.GetPtr())->GetRevision(), revision + 1);

	// A credential read before that use is out of date
	imtauth::CIdentifiableMfaCredential stale;
	stale.SetUserId("user-1");
	QCOMPARE(fixture.collection->UpdateCredential("user-1", revision, stale), imtauth::IMfaCredentialPersistence::UR_CONFLICT);
	QCOMPARE(manager.VerifyCode("user-1", recoveryCodes[0]), Mfa::VR_REJECTED);
}


void CMfaTest::testCredential_Serialization()
{
	imtauth::CMfaCredential credential;
	credential.SetUserId("user-1");
	credential.SetEncryptedSecret(QByteArray("\x01\x02\x00\xff", 4));
	credential.SetEnrolledAt(QDateTime(QDate(2026, 12, 1), QTime(8, 0), Qt::UTC));
	credential.SetLastUsedStep(56666666);
	credential.SetRecoveryCodeHashes(QByteArrayList() << "a$b" << "c$d");
	credential.SetRevision(7);

	iser::CMemoryWriteArchive writeArchive(nullptr, true);
	QVERIFY(credential.Serialize(writeArchive));

	iser::CMemoryReadArchive readArchive(writeArchive);
	imtauth::CMfaCredential restored;
	QVERIFY(restored.Serialize(readArchive));
	QVERIFY(restored.IsEqual(credential));
	QCOMPARE(restored.GetEncryptedSecret(), credential.GetEncryptedSecret());
	QCOMPARE(restored.GetLastUsedStep(), qint64(56666666));
	QCOMPARE(restored.GetRevision(), qint64(7));

	istd::IChangeableUniquePtr clonePtr = credential.CloneMe();
	QVERIFY(clonePtr.IsValid() && clonePtr->IsEqual(credential));
	QVERIFY(restored.ResetData());
	QCOMPARE(restored.GetLastUsedStep(), qint64(-1));
	QCOMPARE(restored.GetRevision(), qint64(0));
}


I_ADD_TEST(CMfaTest);


