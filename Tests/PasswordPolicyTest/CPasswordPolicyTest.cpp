// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "CPasswordPolicyTest.h"


// Qt includes
#include <QtCore/QDateTime>

// ACF includes
#include <iser/CMemoryReadArchive.h>
#include <iser/CMemoryWriteArchive.h>
#include <itest/CStandardTestExecutor.h>

// ImtCore includes
#include <imtauth/CPasswordPolicyControllerComp.h>
#include <imtauth/CUserInfo.h>
#include <imtauth/CommonPasswords.h>
#include <imtauth/PasswordHashUtils.h>
#include <imtauth/PasswordPolicyUtils.h>
#include <imtcore/Version.h>
#include <imtcrypt/CMD5HashCalculator.h>
#include <imtcrypt/CPasswordHasher.h>


namespace
{


// Keep in sync with the version gate in CUserInfo::Serialize.
const quint32 s_passwordFieldsVersion = 23239;


class CFixedVersionInfo: virtual public iser::IVersionInfo
{
public:
	explicit CFixedVersionInfo(quint32 imtCoreVersion): m_imtCoreVersion(imtCoreVersion)
	{
	}

	// reimplemented (iser::IVersionInfo)
	virtual VersionIds GetVersionIds() const override
	{
		VersionIds retVal;
		retVal.insert(imtcore::VI_IMTCORE);

		return retVal;
	}

	virtual bool GetVersionNumber(int versionId, quint32& result) const override
	{
		if (versionId == imtcore::VI_IMTCORE){
			result = m_imtCoreVersion;

			return true;
		}

		return false;
	}

	virtual QString GetVersionIdDescription(int /*versionId*/) const override
	{
		return "ImtCore";
	}

	virtual QString GetEncodedVersionName(int /*versionId*/, quint32 versionNumber) const override
	{
		return QString::number(versionNumber);
	}

private:
	quint32 m_imtCoreVersion;
};


// Hash of the older format, as stored before salted hashes
QByteArray LegacyHash(const QByteArray& password)
{
	return imtcrypt::CMD5HashCalculator().GenerateHash("user1" + password);
}


imtauth::CUserInfo MakeUserInfo(
			const QByteArray& passwordHash,
			const QByteArrayList& passwordHistory = QByteArrayList(),
			const QDateTime& passwordChangedAt = QDateTime(),
			bool mustChangePassword = false)
{
	imtauth::CUserInfo userInfo;
	userInfo.SetPasswordHash(passwordHash);
	userInfo.SetPasswordHistory(passwordHistory);
	userInfo.SetPasswordChangedAt(passwordChangedAt);
	userInfo.SetMustChangePassword(mustChangePassword);
	return userInfo;
}


void SetSetting(imeas::INumericValue* settingPtr, int value)
{
	settingPtr->SetValues(imath::CVarVector(1, value));
}


// A setting without a value, as when it is not set
void ClearSetting(imeas::INumericValue* settingPtr)
{
	settingPtr->SetValues(imath::CVarVector());
}


} // anonymous namespace


void CPasswordPolicyTest::initTestCase()
{
	m_imtCorePath = qEnvironmentVariable("IMTCOREDIR");
	m_registryFile = m_imtCorePath + QString("/Tests/PasswordPolicyTest/Partitura/PasswordPolicyTest.acc");
	m_configFile = m_imtCorePath + "/Config/ImtCoreTest.awc";

	m_compositePtr.SetPtr(new ipackage::CComponentAccessor(m_registryFile, m_configFile));
	QVERIFY2(m_compositePtr.IsValid(), "Failed to create component accessor");

	m_passwordPolicyPtr = m_compositePtr->GetComponentInterface<imtauth::IPasswordPolicy>();
	QVERIFY2(m_passwordPolicyPtr != nullptr, "Failed to get PasswordPolicy component");

	m_unconfiguredPasswordPolicyPtr = m_compositePtr->GetComponentInterface<imtauth::IPasswordPolicy>("UnconfiguredPasswordPolicy");
	QVERIFY2(m_unconfiguredPasswordPolicyPtr != nullptr, "Failed to get UnconfiguredPasswordPolicy component");

	m_saltedPasswordPolicyPtr = m_compositePtr->GetComponentInterface<imtauth::IPasswordPolicy>("SaltedPasswordPolicy");
	QVERIFY2(m_saltedPasswordPolicyPtr != nullptr, "Failed to get SaltedPasswordPolicy component");

	m_policyWithoutHashingPtr = m_compositePtr->GetComponentInterface<imtauth::IPasswordPolicy>("PolicyWithoutHashing");
	QVERIFY2(m_policyWithoutHashingPtr != nullptr, "Failed to get PolicyWithoutHashing component");

	m_settingsPasswordPolicyPtr = m_compositePtr->GetComponentInterface<imtauth::IPasswordPolicy>("SettingsPasswordPolicy");
	m_shortMaximumPasswordPolicyPtr = m_compositePtr->GetComponentInterface<imtauth::IPasswordPolicy>("ShortMaximumPasswordPolicy");
	m_minPasswordLengthSettingPtr = m_compositePtr->GetComponentInterface<imeas::INumericValue>("MinPasswordLengthSetting");
	m_shortMaximumMinPasswordLengthSettingPtr = m_compositePtr->GetComponentInterface<imeas::INumericValue>("ShortMaximumMinPasswordLengthSetting");
	m_passwordHistoryDepthSettingPtr = m_compositePtr->GetComponentInterface<imeas::INumericValue>("PasswordHistoryDepthSetting");
	m_minPasswordAgeSettingPtr = m_compositePtr->GetComponentInterface<imeas::INumericValue>("MinPasswordAgeSetting");
	m_maxPasswordAgeSettingPtr = m_compositePtr->GetComponentInterface<imeas::INumericValue>("MaxPasswordAgeSetting");
	QVERIFY2(m_settingsPasswordPolicyPtr != nullptr, "Failed to get SettingsPasswordPolicy component");
	QVERIFY2(m_shortMaximumPasswordPolicyPtr != nullptr && m_shortMaximumMinPasswordLengthSettingPtr != nullptr, "Failed to get short maximum policy");
	QVERIFY2(m_minPasswordLengthSettingPtr != nullptr && m_passwordHistoryDepthSettingPtr != nullptr, "Failed to get the settings");
	QVERIFY2(m_minPasswordAgeSettingPtr != nullptr && m_maxPasswordAgeSettingPtr != nullptr, "Failed to get the settings");

	m_requireSpecialCharSettingPtr = m_compositePtr->GetComponentInterface<iprm::IEnableableParam>("RequireSpecialCharSetting");
	m_temporaryAssignedPasswordsSettingPtr = m_compositePtr->GetComponentInterface<iprm::IEnableableParam>("TemporaryAssignedPasswordsSetting");
	m_temporaryPasswordLifetimeSettingPtr = m_compositePtr->GetComponentInterface<imeas::INumericValue>("TemporaryPasswordLifetimeSetting");
	QVERIFY2(m_requireSpecialCharSettingPtr != nullptr && m_temporaryAssignedPasswordsSettingPtr != nullptr, "Failed to get the settings");
	QVERIFY2(m_temporaryPasswordLifetimeSettingPtr != nullptr, "Failed to get the settings");
	m_requireSpecialCharSettingPtr->SetEnabled(false);
	m_temporaryAssignedPasswordsSettingPtr->SetEnabled(false);
}


void CPasswordPolicyTest::cleanupTestCase()
{
	m_passwordPolicyPtr = nullptr;
	m_unconfiguredPasswordPolicyPtr = nullptr;
	m_saltedPasswordPolicyPtr = nullptr;
	m_policyWithoutHashingPtr = nullptr;
	m_settingsPasswordPolicyPtr = nullptr;
	m_shortMaximumPasswordPolicyPtr = nullptr;
	m_minPasswordLengthSettingPtr = nullptr;
	m_shortMaximumMinPasswordLengthSettingPtr = nullptr;
	m_passwordHistoryDepthSettingPtr = nullptr;
	m_minPasswordAgeSettingPtr = nullptr;
	m_maxPasswordAgeSettingPtr = nullptr;
	m_requireSpecialCharSettingPtr = nullptr;
	m_temporaryAssignedPasswordsSettingPtr = nullptr;
	m_temporaryPasswordLifetimeSettingPtr = nullptr;
	m_compositePtr.SetPtr(nullptr);
}


// Password strength
// Configured policy: MinPasswordLength = 8, RequireUppercase = true, RequireDigit = true,
// RejectLoginAsPassword = true, PasswordHistoryDepth = 3, MinPasswordAge = 1 day,
// MaxPasswordAge = 90 days, ExpirationWarningPeriod = 14 days.

void CPasswordPolicyTest::testPasswordStrength_AcceptedPassword()
{
	QStringList violatedRuleIds;
	QVERIFY(m_passwordPolicyPtr->ValidatePasswordStrength("user1", "Str0ngPassword", violatedRuleIds));
	QVERIFY(violatedRuleIds.isEmpty());
}


void CPasswordPolicyTest::testPasswordStrength_TooShort()
{
	QStringList violatedRuleIds;
	QVERIFY(!m_passwordPolicyPtr->ValidatePasswordStrength("user1", "Sh0rt", violatedRuleIds));
	QVERIFY(violatedRuleIds.contains("MinLength"));
}


void CPasswordPolicyTest::testPasswordStrength_MissingUppercase()
{
	QStringList violatedRuleIds;
	QVERIFY(!m_passwordPolicyPtr->ValidatePasswordStrength("user1", "l0ngpassword", violatedRuleIds));
	QVERIFY(violatedRuleIds.contains("UppercaseRequired"));
}


void CPasswordPolicyTest::testPasswordStrength_MissingDigit()
{
	QStringList violatedRuleIds;
	QVERIFY(!m_passwordPolicyPtr->ValidatePasswordStrength("user1", "LongPassword", violatedRuleIds));
	QVERIFY(violatedRuleIds.contains("DigitRequired"));

	// Only 0-9 count, as on the client: an Arabic-Indic digit is a special character
	QVERIFY(!m_passwordPolicyPtr->ValidatePasswordStrength("user1", QString("LongPassword") + QChar(0x0663), violatedRuleIds));
	QVERIFY(violatedRuleIds.contains("DigitRequired"));
}


void CPasswordPolicyTest::testPasswordStrength_LoginAsPassword()
{
	QStringList violatedRuleIds;
	QVERIFY(!m_passwordPolicyPtr->ValidatePasswordStrength("Maximilian1", "Maximilian1", violatedRuleIds));
	QVERIFY(violatedRuleIds.contains("LoginAsPassword"));
}


void CPasswordPolicyTest::testPasswordStrength_MultipleViolations()
{
	QStringList violatedRuleIds;
	QVERIFY(!m_passwordPolicyPtr->ValidatePasswordStrength("user1", "abc", violatedRuleIds));
	QVERIFY(violatedRuleIds.contains("MinLength"));
	QVERIFY(violatedRuleIds.contains("UppercaseRequired"));
	QVERIFY(violatedRuleIds.contains("DigitRequired"));
}


// Password history

void CPasswordPolicyTest::testPasswordReuse_CurrentPassword()
{
	imtauth::CUserInfo userInfo = MakeUserInfo(LegacyHash("Current_1"));

	QVERIFY(m_passwordPolicyPtr->IsPasswordReused(userInfo, "user1", "Current_1"));
	QVERIFY(!m_passwordPolicyPtr->IsPasswordReused(userInfo, "user1", "New_1"));

	// The older format includes the login: the same password of another login is a different hash
	QVERIFY(!m_passwordPolicyPtr->IsPasswordReused(userInfo, "user2", "Current_1"));
}


void CPasswordPolicyTest::testPasswordReuse_HistoryGenerations()
{
	QByteArrayList passwordHistory;
	passwordHistory << LegacyHash("Pass_1") << LegacyHash("Pass_2") << LegacyHash("Pass_3");
	imtauth::CUserInfo userInfo = MakeUserInfo(LegacyHash("Current_1"), passwordHistory);

	QVERIFY(m_passwordPolicyPtr->IsPasswordReused(userInfo, "user1", "Pass_1"));
	QVERIFY(m_passwordPolicyPtr->IsPasswordReused(userInfo, "user1", "Pass_2"));
	QVERIFY(m_passwordPolicyPtr->IsPasswordReused(userInfo, "user1", "Pass_3"));
	QVERIFY(!m_passwordPolicyPtr->IsPasswordReused(userInfo, "user1", "New_1"));
}


void CPasswordPolicyTest::testPasswordReuse_TrimmedHistory()
{
	// Only the configured number of generations (3) is checked,
	// older entries beyond the history depth are ignored.
	QByteArrayList passwordHistory;
	passwordHistory << LegacyHash("Pass_1") << LegacyHash("Pass_2") << LegacyHash("Pass_3") << LegacyHash("Pass_4");
	imtauth::CUserInfo userInfo = MakeUserInfo(LegacyHash("Current_1"), passwordHistory);

	QVERIFY(m_passwordPolicyPtr->IsPasswordReused(userInfo, "user1", "Pass_3"));
	QVERIFY(!m_passwordPolicyPtr->IsPasswordReused(userInfo, "user1", "Pass_4"));
}


void CPasswordPolicyTest::testPasswordReuse_SaltedHashes()
{
	// Salted hashes of the same password differ: the reuse is found by verifying the candidate against each of them
	imtcrypt::CPasswordHasher hasher;
	hasher.SetIterations(imtcrypt::CPasswordHasher::MIN_ITERATIONS);

	const QByteArray currentHash = hasher.HashPassword("Current_1");
	QVERIFY(currentHash != hasher.HashPassword("Current_1"));

	// A history from before the switch keeps hashes of the older format
	QByteArrayList passwordHistory;
	passwordHistory << hasher.HashPassword("Pass_1") << LegacyHash("Pass_2");
	imtauth::CUserInfo userInfo = MakeUserInfo(currentHash, passwordHistory);

	QVERIFY(m_saltedPasswordPolicyPtr->IsPasswordReused(userInfo, "user1", "Current_1"));
	QVERIFY(m_saltedPasswordPolicyPtr->IsPasswordReused(userInfo, "user1", "Pass_1"));
	QVERIFY(m_saltedPasswordPolicyPtr->IsPasswordReused(userInfo, "user1", "Pass_2"));
	QVERIFY(!m_saltedPasswordPolicyPtr->IsPasswordReused(userInfo, "user1", "New_1"));
}


void CPasswordPolicyTest::testPasswordReuse_WithoutHashingIsRefused()
{
	// Without a way to verify the hashes the rule cannot be checked: it refuses
	imtauth::CUserInfo userInfo = MakeUserInfo(LegacyHash("Current_1"));

	QVERIFY(m_policyWithoutHashingPtr->IsPasswordReused(userInfo, "user1", "New_1"));
}


void CPasswordPolicyTest::testPasswordReuse_UnverifiableHashIsRefused()
{
	// A remembered hash that cannot be verified here might be a hash of the candidate: the rule refuses
	imtcrypt::CPasswordHasher hasher;
	hasher.SetIterations(imtcrypt::CPasswordHasher::MIN_ITERATIONS);

	imtauth::CUserInfo userInfo = MakeUserInfo(LegacyHash("Current_1"), QByteArrayList() << hasher.HashPassword("Pass_1"));
	QVERIFY(m_passwordPolicyPtr->IsPasswordReused(userInfo, "user1", "New_1"));

	// A new user without any password is no reuse
	QVERIFY(!m_passwordPolicyPtr->IsPasswordReused(MakeUserInfo(QByteArray()), "user1", "New_1"));
}


void CPasswordPolicyTest::testOnPasswordChanged_UpdatesHistoryAndTimestamp()
{
	QCOMPARE(m_passwordPolicyPtr->GetPasswordHistoryDepth(), 3);

	imtauth::CUserInfo userInfo = MakeUserInfo("hash-new");
	userInfo.SetMustChangePassword(true);

	m_passwordPolicyPtr->OnPasswordChanged(userInfo, "hash-old");

	QCOMPARE(userInfo.GetPasswordHistory(), QByteArrayList() << "hash-old");
	QVERIFY(userInfo.GetPasswordChangedAt().isValid());
	QVERIFY(!userInfo.MustChangePassword());

	// History is trimmed to the configured number of generations
	m_passwordPolicyPtr->OnPasswordChanged(userInfo, "hash-2");
	m_passwordPolicyPtr->OnPasswordChanged(userInfo, "hash-3");
	m_passwordPolicyPtr->OnPasswordChanged(userInfo, "hash-4");

	QCOMPARE(userInfo.GetPasswordHistory(), QByteArrayList() << "hash-4" << "hash-3" << "hash-2");
}


// Password lifetime

void CPasswordPolicyTest::testPasswordChangeAllowed_MinimumAge()
{
	// Password was changed just now, minimum age is 1 day
	imtauth::CUserInfo userInfo = MakeUserInfo("hash", QByteArrayList(), QDateTime::currentDateTimeUtc());
	QVERIFY(!m_passwordPolicyPtr->IsPasswordChangeAllowed(userInfo));

	// Password is older than the minimum age
	userInfo.SetPasswordChangedAt(QDateTime::currentDateTimeUtc().addDays(-2));
	QVERIFY(m_passwordPolicyPtr->IsPasswordChangeAllowed(userInfo));

	// A required change is always allowed
	userInfo.SetPasswordChangedAt(QDateTime::currentDateTimeUtc());
	userInfo.SetMustChangePassword(true);
	QVERIFY(m_passwordPolicyPtr->IsPasswordChangeAllowed(userInfo));
}


void CPasswordPolicyTest::testLifetimeStatus_Ok()
{
	imtauth::CUserInfo userInfo = MakeUserInfo("hash", QByteArrayList(), QDateTime::currentDateTimeUtc().addDays(-10));

	int daysUntilExpiration = -1;
	QCOMPARE(m_passwordPolicyPtr->GetPasswordLifetimeStatus(userInfo, daysUntilExpiration), imtauth::IPasswordPolicy::LS_OK);
	QVERIFY(daysUntilExpiration > 14);
}


void CPasswordPolicyTest::testLifetimeStatus_ExpiresSoon()
{
	// 85 of 90 days passed, warning period is 14 days
	imtauth::CUserInfo userInfo = MakeUserInfo("hash", QByteArrayList(), QDateTime::currentDateTimeUtc().addDays(-85));

	int daysUntilExpiration = -1;
	QCOMPARE(m_passwordPolicyPtr->GetPasswordLifetimeStatus(userInfo, daysUntilExpiration), imtauth::IPasswordPolicy::LS_EXPIRES_SOON);
	QCOMPARE(daysUntilExpiration, 5);

	// A few hours before the expiration there is still 1 day left, not 0
	userInfo.SetPasswordChangedAt(QDateTime::currentDateTimeUtc().addDays(-90).addSecs(3 * 60 * 60));
	QCOMPARE(m_passwordPolicyPtr->GetPasswordLifetimeStatus(userInfo, daysUntilExpiration), imtauth::IPasswordPolicy::LS_EXPIRES_SOON);
	QCOMPARE(daysUntilExpiration, 1);
}


void CPasswordPolicyTest::testLifetimeStatus_Expired()
{
	imtauth::CUserInfo userInfo = MakeUserInfo("hash", QByteArrayList(), QDateTime::currentDateTimeUtc().addDays(-91));

	int daysUntilExpiration = -1;
	QCOMPARE(m_passwordPolicyPtr->GetPasswordLifetimeStatus(userInfo, daysUntilExpiration), imtauth::IPasswordPolicy::LS_EXPIRED);
}


void CPasswordPolicyTest::testLifetimeStatus_MustChangePassword()
{
	imtauth::CUserInfo userInfo = MakeUserInfo("hash", QByteArrayList(), QDateTime::currentDateTimeUtc(), true);

	int daysUntilExpiration = -1;
	QCOMPARE(m_passwordPolicyPtr->GetPasswordLifetimeStatus(userInfo, daysUntilExpiration), imtauth::IPasswordPolicy::LS_CHANGE_REQUIRED);
}


void CPasswordPolicyTest::testLifetimeStatus_LegacyUserWithoutTimestamp()
{
	// Users without a stored password change timestamp are not locked out
	imtauth::CUserInfo userInfo = MakeUserInfo("hash");

	int daysUntilExpiration = -1;
	QCOMPARE(m_passwordPolicyPtr->GetPasswordLifetimeStatus(userInfo, daysUntilExpiration), imtauth::IPasswordPolicy::LS_OK);
	QVERIFY(m_passwordPolicyPtr->IsPasswordChangeAllowed(userInfo));
}


// User info data model

void CPasswordPolicyTest::testUserInfo_CopyFromAndClone()
{
	imtauth::CUserInfo source = MakeUserInfo(
				"hash-current",
				QByteArrayList() << "hash-1" << "hash-2",
				QDateTime::currentDateTimeUtc().addDays(-5),
				true);

	imtauth::CUserInfo copy;
	QVERIFY(copy.CopyFrom(source));
	QCOMPARE(copy.GetPasswordHash(), source.GetPasswordHash());
	QCOMPARE(copy.GetPasswordHistory(), source.GetPasswordHistory());
	QCOMPARE(copy.GetPasswordChangedAt(), source.GetPasswordChangedAt());
	QCOMPARE(copy.MustChangePassword(), source.MustChangePassword());

	istd::IChangeableUniquePtr clonePtr = source.CloneMe();
	QVERIFY(clonePtr.IsValid());
	QVERIFY(clonePtr->IsEqual(source));
}


void CPasswordPolicyTest::testUserInfo_IsEqual()
{
	imtauth::CUserInfo first = MakeUserInfo("hash", QByteArrayList() << "hash-1", QDateTime::currentDateTimeUtc(), false);
	imtauth::CUserInfo second;
	QVERIFY(second.CopyFrom(first));
	QVERIFY(first.IsEqual(second));

	second.SetMustChangePassword(true);
	QVERIFY(!first.IsEqual(second));

	QVERIFY(second.CopyFrom(first));
	second.SetPasswordHistory(QByteArrayList() << "hash-other");
	QVERIFY(!first.IsEqual(second));
}


void CPasswordPolicyTest::testUserInfo_ResetDataDefaults()
{
	imtauth::CUserInfo userInfo = MakeUserInfo("hash", QByteArrayList() << "hash-1", QDateTime::currentDateTimeUtc(), true);

	QVERIFY(userInfo.ResetData());
	QVERIFY(userInfo.GetPasswordHash().isEmpty());
	QVERIFY(userInfo.GetPasswordHistory().isEmpty());
	QVERIFY(!userInfo.GetPasswordChangedAt().isValid());
	QVERIFY(!userInfo.MustChangePassword());
}


void CPasswordPolicyTest::testUserInfo_SerializationRoundTrip()
{
	// The archive version must be at or above the one the password fields were added at,
	// otherwise they are neither written nor read.
	CFixedVersionInfo versionInfo(s_passwordFieldsVersion);

	QDateTime passwordChangedAt(QDate(2026, 1, 2), QTime(3, 4, 5));
	passwordChangedAt.setTimeSpec(Qt::UTC);
	imtauth::CUserInfo source = MakeUserInfo("hash-current", QByteArrayList() << "hash-1" << "hash-2", passwordChangedAt, true);
	source.SetId("user1");

	iser::CMemoryWriteArchive writeArchive(&versionInfo);
	QVERIFY(source.Serialize(writeArchive));
	QVERIFY(writeArchive.GetBufferSize() > 0);

	iser::CMemoryReadArchive readArchive(writeArchive);
	imtauth::CUserInfo restored;
	QVERIFY(restored.Serialize(readArchive));

	QCOMPARE(restored.GetPasswordHash(), QByteArray("hash-current"));
	QCOMPARE(restored.GetPasswordHistory(), QByteArrayList() << "hash-1" << "hash-2");
	QCOMPARE(restored.GetPasswordChangedAt(), passwordChangedAt);
	QVERIFY(restored.MustChangePassword());
}


void CPasswordPolicyTest::testUserInfo_SerializationLegacyArchive()
{
	// An archive written before the password fields existed must still be readable,
	// and must not be interpreted as carrying them.
	CFixedVersionInfo versionInfo(s_passwordFieldsVersion - 1);

	imtauth::CUserInfo source = MakeUserInfo("hash-current", QByteArrayList() << "hash-1", QDateTime::currentDateTimeUtc(), true);
	source.SetId("user1");

	iser::CMemoryWriteArchive writeArchive(&versionInfo);
	QVERIFY(source.Serialize(writeArchive));

	iser::CMemoryReadArchive readArchive(writeArchive);
	imtauth::CUserInfo restored = MakeUserInfo("stale", QByteArrayList() << "stale-1", QDateTime::currentDateTimeUtc(), true);
	QVERIFY(restored.Serialize(readArchive));

	QCOMPARE(restored.GetPasswordHash(), QByteArray("hash-current"));
	QVERIFY(restored.GetPasswordHistory().isEmpty());
	QVERIFY(!restored.GetPasswordChangedAt().isValid());
	QVERIFY(!restored.MustChangePassword());
}


void CPasswordPolicyTest::testDefaults_UnsetAttributes()
{
	// ACF applies an I_ASSIGN default only to obligatory attributes, so a component
	// whose optional attributes are all unset must still report the documented defaults.
	imtauth::IPasswordPolicy::StrengthRules rules = m_unconfiguredPasswordPolicyPtr->GetStrengthRules();

	QCOMPARE(rules.minLength, imtauth::PasswordPolicyDefaults::MIN_PASSWORD_LENGTH);
	QCOMPARE(rules.maxLength, imtauth::PasswordPolicyDefaults::MAX_PASSWORD_LENGTH);
	QCOMPARE(rules.rejectLoginAsPassword, imtauth::PasswordPolicyDefaults::REJECT_LOGIN_AS_PASSWORD);
	QCOMPARE(m_unconfiguredPasswordPolicyPtr->GetPasswordHistoryDepth(), imtauth::PasswordPolicyDefaults::PASSWORD_HISTORY_DEPTH);
}


void CPasswordPolicyTest::testDefaults_HistoryIsKeptWhenUnconfigured()
{
	// A zero history depth would silently drop the previous hash instead of storing it.
	imtauth::CUserInfo userInfo = MakeUserInfo("hash-new");

	m_unconfiguredPasswordPolicyPtr->OnPasswordChanged(userInfo, LegacyHash("Old_1"));

	QCOMPARE(userInfo.GetPasswordHistory(), QByteArrayList() << LegacyHash("Old_1"));
	QVERIFY(m_unconfiguredPasswordPolicyPtr->IsPasswordReused(userInfo, "user1", "Old_1"));
}


// Helpers used on every path that sets a password

void CPasswordPolicyTest::testCheckNewPassword_StrengthAndReuse()
{
	imtauth::CUserInfo userInfo = MakeUserInfo(LegacyHash("Current_1"), QByteArrayList() << LegacyHash("Previous_1"));

	QStringList violatedRuleIds;
	QVERIFY(imtauth::CheckNewPassword(m_passwordPolicyPtr, userInfo, "user1", "Str0ngPassword", violatedRuleIds));
	QVERIFY(violatedRuleIds.isEmpty());

	QVERIFY(!imtauth::CheckNewPassword(m_passwordPolicyPtr, userInfo, "user1", "Sh0rt", violatedRuleIds));
	QVERIFY(violatedRuleIds.contains("MinLength"));

	// A strong password is still refused if it is one of the remembered ones
	violatedRuleIds.clear();
	QVERIFY(!imtauth::CheckNewPassword(m_passwordPolicyPtr, userInfo, "user1", "Previous_1", violatedRuleIds));
	QCOMPARE(violatedRuleIds, QStringList() << "PasswordReused");

	// Without a policy every password is accepted
	violatedRuleIds.clear();
	QVERIFY(imtauth::CheckNewPassword(nullptr, userInfo, "user1", "1", violatedRuleIds));
	QVERIFY(violatedRuleIds.isEmpty());
}


void CPasswordPolicyTest::testStoreNewPasswordHash_RecordsTheChange()
{
	imtauth::CUserInfo userInfo = MakeUserInfo("hash-current", QByteArrayList(), QDateTime::currentDateTimeUtc().addDays(-100), true);

	imtauth::StoreNewPasswordHash(userInfo, "hash-new", m_passwordPolicyPtr);

	QCOMPARE(userInfo.GetPasswordHash(), QByteArray("hash-new"));
	QCOMPARE(userInfo.GetPasswordHistory(), QByteArrayList() << "hash-current");
	QVERIFY(userInfo.GetPasswordChangedAt().secsTo(QDateTime::currentDateTimeUtc()) < 60);
	QVERIFY(!userInfo.MustChangePassword());

	// Without a policy the lifetime still starts now, but no history is kept
	imtauth::CUserInfo otherUserInfo = MakeUserInfo("hash-current", QByteArrayList(), QDateTime::currentDateTimeUtc().addDays(-100), true);

	imtauth::StoreNewPasswordHash(otherUserInfo, "hash-new", nullptr);

	QCOMPARE(otherUserInfo.GetPasswordHash(), QByteArray("hash-new"));
	QVERIFY(otherUserInfo.GetPasswordHistory().isEmpty());
	QVERIFY(otherUserInfo.GetPasswordChangedAt().secsTo(QDateTime::currentDateTimeUtc()) < 60);
	QVERIFY(!otherUserInfo.MustChangePassword());
}


void CPasswordPolicyTest::testReplacePasswordHashOfUser_ReplacesHashAndHistory()
{
	imtauth::CUserInfo userInfo = MakeUserInfo("hash-old", QByteArrayList() << "hash-other" << "hash-old");

	imtauth::ReplacePasswordHashOfUser(userInfo, "hash-old", "hash-new");

	QCOMPARE(userInfo.GetPasswordHash(), QByteArray("hash-new"));
	QCOMPARE(userInfo.GetPasswordHistory(), QByteArrayList() << "hash-other" << "hash-new");

	// Another hash is left as it is
	imtauth::ReplacePasswordHashOfUser(userInfo, "hash-unknown", "hash-next");
	QCOMPARE(userInfo.GetPasswordHash(), QByteArray("hash-new"));
	QCOMPARE(userInfo.GetPasswordHistory(), QByteArrayList() << "hash-other" << "hash-new");
}


void CPasswordPolicyTest::testPasswordHashWorkFactor()
{
	QCOMPARE(imtauth::GetPasswordHashWorkFactor(QByteArray()), qint64(-1));
	QCOMPARE(imtauth::GetPasswordHashWorkFactor("0123456789abcdef0123456789abcdef"), qint64(0));
	QCOMPARE(imtauth::GetPasswordHashWorkFactor("$pbkdf2-sha256$i=600000$c2FsdA$aGFzaA"), qint64(600000));
	QCOMPARE(imtauth::GetPasswordHashWorkFactor("$pbkdf2-sha256$i=x$c2FsdA$aGFzaA"), qint64(-1));
	QCOMPARE(imtauth::GetPasswordHashWorkFactor("$argon2id$v=19$m=65536,t=3,p=4$c2FsdA$aGFzaA"), qint64(-1));
}


// A copy loaded before the hash was renewed at sign-in must not write the MD5 verifier back
void CPasswordPolicyTest::testKeepNewerStoredCredential_RenewedHash()
{
	const QDateTime changedAt = QDateTime::currentDateTimeUtc().addDays(-10);
	const QByteArray legacyHash = "0123456789abcdef0123456789abcdef";
	const QByteArray renewedHash = "$pbkdf2-sha256$i=600000$c2FsdA$aGFzaA";

	imtauth::CUserInfo storedUserInfo = MakeUserInfo(renewedHash, QByteArrayList() << "hash-previous", changedAt);
	imtauth::CUserInfo staleUserInfo = MakeUserInfo(legacyHash, QByteArrayList() << "hash-previous" << legacyHash, changedAt);

	QVERIFY(imtauth::KeepNewerStoredCredential(staleUserInfo, storedUserInfo));
	QCOMPARE(staleUserInfo.GetPasswordHash(), renewedHash);
	QCOMPARE(staleUserInfo.GetPasswordHistory(), QByteArrayList() << "hash-previous");
	QCOMPARE(staleUserInfo.GetPasswordChangedAt(), changedAt);

	// A hash with fewer iterations is replaced by the stored one with more
	imtauth::CUserInfo weakUserInfo = MakeUserInfo("$pbkdf2-sha256$i=100000$c2FsdA$aGFzaA", QByteArrayList(), changedAt);
	QVERIFY(imtauth::KeepNewerStoredCredential(weakUserInfo, storedUserInfo));
	QCOMPARE(weakUserInfo.GetPasswordHash(), renewedHash);
}


// A copy loaded before a password change must not restore the old password
void CPasswordPolicyTest::testKeepNewerStoredCredential_NewerPasswordChange()
{
	const QDateTime loadedChangedAt = QDateTime::currentDateTimeUtc().addDays(-10);
	const QDateTime storedChangedAt = QDateTime::currentDateTimeUtc().addSecs(-60);

	imtauth::CUserInfo storedUserInfo = MakeUserInfo("hash-new", QByteArrayList() << "hash-old", storedChangedAt);
	imtauth::CUserInfo staleUserInfo = MakeUserInfo("hash-old", QByteArrayList(), loadedChangedAt);

	QVERIFY(imtauth::KeepNewerStoredCredential(staleUserInfo, storedUserInfo));
	QCOMPARE(staleUserInfo.GetPasswordHash(), QByteArray("hash-new"));
	QCOMPARE(staleUserInfo.GetPasswordHistory(), QByteArrayList() << "hash-old");
	QCOMPARE(staleUserInfo.GetPasswordChangedAt(), storedChangedAt);

	// A legacy user without a change time is a copy older than any change
	imtauth::CUserInfo legacyUserInfo = MakeUserInfo("hash-old");
	QVERIFY(imtauth::KeepNewerStoredCredential(legacyUserInfo, storedUserInfo));
	QCOMPARE(legacyUserInfo.GetPasswordHash(), QByteArray("hash-new"));
}


// What the copy changed itself is saved: a new password, a renewal by the editor, a hash under a new login
void CPasswordPolicyTest::testKeepNewerStoredCredential_OwnChangesAreKept()
{
	const QDateTime changedAt = QDateTime::currentDateTimeUtc().addDays(-10);
	const QByteArray legacyHash = "0123456789abcdef0123456789abcdef";
	const QByteArray saltedHash = "$pbkdf2-sha256$i=600000$c2FsdA$aGFzaA";

	// A new password set in the copy: its change time is later
	imtauth::CUserInfo storedUserInfo = MakeUserInfo(legacyHash, QByteArrayList(), changedAt);
	imtauth::CUserInfo changedUserInfo = MakeUserInfo("hash-new", QByteArrayList() << legacyHash, QDateTime::currentDateTimeUtc());
	QVERIFY(!imtauth::KeepNewerStoredCredential(changedUserInfo, storedUserInfo));
	QCOMPARE(changedUserInfo.GetPasswordHash(), QByteArray("hash-new"));

	// The same password renewed by the editor of a renamed user: the copy has the stronger hash
	imtauth::CUserInfo renewedUserInfo = MakeUserInfo(saltedHash, QByteArrayList(), changedAt);
	QVERIFY(!imtauth::KeepNewerStoredCredential(renewedUserInfo, storedUserInfo));
	QCOMPARE(renewedUserInfo.GetPasswordHash(), saltedHash);

	// An MD5 hash under a new login, without a password hasher: equally strong, the copy is kept
	imtauth::CUserInfo renamedUserInfo = MakeUserInfo("fedcba9876543210fedcba9876543210", QByteArrayList(), changedAt);
	QVERIFY(!imtauth::KeepNewerStoredCredential(renamedUserInfo, storedUserInfo));
	QCOMPARE(renamedUserInfo.GetPasswordHash(), QByteArray("fedcba9876543210fedcba9876543210"));

	// Nothing changed
	imtauth::CUserInfo sameUserInfo = MakeUserInfo(legacyHash, QByteArrayList(), changedAt);
	QVERIFY(!imtauth::KeepNewerStoredCredential(sameUserInfo, storedUserInfo));
}


// Frequently used passwords

void CPasswordPolicyTest::testCommonPasswords_AreRefusedByDefault()
{
	QVERIFY(imtauth::GetCommonPasswordCount() > 10000);
	QVERIFY(imtauth::IsCommonPassword("password1234"));
	QVERIFY(imtauth::IsCommonPassword("PassWord1234"));
	QVERIFY(imtauth::IsCommonPassword("Passwort2026"));
	QVERIFY(imtauth::IsCommonPassword("1q2w3e4r5t6y"));
	QVERIFY(imtauth::IsCommonPassword("123456789012"));
	QVERIFY(imtauth::IsCommonPassword("aaaaaaaaaaaa"));
	QVERIFY(!imtauth::IsCommonPassword("Str0ngPassword"));
	QVERIFY(!imtauth::IsCommonPassword(QString()));

	// Cyrillic entries, given as UTF-8 bytes so the check does not depend on the source encoding of the compiler:
	// "пароль123" and "ПАРОЛЬ123"
	QVERIFY(imtauth::IsCommonPassword(QString::fromUtf8("\xd0\xbf\xd0\xb0\xd1\x80\xd0\xbe\xd0\xbb\xd1\x8c" "123")));
	QVERIFY(imtauth::IsCommonPassword(QString::fromUtf8("\xd0\x9f\xd0\x90\xd0\xa0\xd0\x9e\xd0\x9b\xd0\xac" "123")));

	// The unconfigured policy uses the list; the configured one has it (and the strength rules) too
	QStringList violatedRuleIds;
	QVERIFY(!m_unconfiguredPasswordPolicyPtr->ValidatePasswordStrength("user1", "Password1234", violatedRuleIds));
	QCOMPARE(violatedRuleIds, QStringList() << "BlocklistedPassword");
	QVERIFY(m_unconfiguredPasswordPolicyPtr->GetStrengthRules().blocklistUsed);

	QVERIFY(m_unconfiguredPasswordPolicyPtr->ValidatePasswordStrength("user1", "Str0ngPassword", violatedRuleIds));
}


void CPasswordPolicyTest::testCommonPasswords_CanBeTurnedOff()
{
	QStringList violatedRuleIds;
	QVERIFY(m_settingsPasswordPolicyPtr->ValidatePasswordStrength("user1", "Password1234", violatedRuleIds));
	QVERIFY(!m_settingsPasswordPolicyPtr->GetStrengthRules().blocklistUsed);
}


// Settings of the server

void CPasswordPolicyTest::testSettings_OverrideTheAttributes()
{
	QStringList violatedRuleIds;

	SetSetting(m_minPasswordLengthSettingPtr, 12);
	QCOMPARE(m_settingsPasswordPolicyPtr->GetStrengthRules().minLength, 12);
	QVERIFY(!m_settingsPasswordPolicyPtr->ValidatePasswordStrength("user1", "Abcdefgh123", violatedRuleIds));
	QCOMPARE(violatedRuleIds, QStringList() << "MinLength");
	QVERIFY(m_settingsPasswordPolicyPtr->ValidatePasswordStrength("user1", "Abcdefgh1234", violatedRuleIds));

	// Read on every check: a changed setting applies without a restart
	SetSetting(m_minPasswordLengthSettingPtr, 16);
	QCOMPARE(m_settingsPasswordPolicyPtr->GetStrengthRules().minLength, 16);

	SetSetting(m_passwordHistoryDepthSettingPtr, 2);
	QCOMPARE(m_settingsPasswordPolicyPtr->GetPasswordHistoryDepth(), 2);

	imtauth::CUserInfo userInfo = MakeUserInfo("hash-new", QByteArrayList() << "hash-1" << "hash-2");
	m_settingsPasswordPolicyPtr->OnPasswordChanged(userInfo, "hash-current");
	QCOMPARE(userInfo.GetPasswordHistory(), QByteArrayList() << "hash-current" << "hash-1");

	ClearSetting(m_minPasswordLengthSettingPtr);
	ClearSetting(m_passwordHistoryDepthSettingPtr);
}


void CPasswordPolicyTest::testSettings_InvalidValuesFallBackOrAreBounded()
{
	// No value: the attribute (here the default)
	ClearSetting(m_minPasswordLengthSettingPtr);
	QCOMPARE(m_settingsPasswordPolicyPtr->GetStrengthRules().minLength, imtauth::PasswordPolicyDefaults::MIN_PASSWORD_LENGTH);
	ClearSetting(m_passwordHistoryDepthSettingPtr);
	QCOMPARE(m_settingsPasswordPolicyPtr->GetPasswordHistoryDepth(), imtauth::PasswordPolicyDefaults::PASSWORD_HISTORY_DEPTH);

	// A setting cannot weaken the minimum length below 8 or refuse every password
	SetSetting(m_minPasswordLengthSettingPtr, 4);
	QCOMPARE(m_settingsPasswordPolicyPtr->GetStrengthRules().minLength, 8);
	SetSetting(m_minPasswordLengthSettingPtr, 500);
	QCOMPARE(m_settingsPasswordPolicyPtr->GetStrengthRules().minLength, imtauth::PasswordPolicyDefaults::MAX_PASSWORD_LENGTH);

	SetSetting(m_passwordHistoryDepthSettingPtr, -3);
	QCOMPARE(m_settingsPasswordPolicyPtr->GetPasswordHistoryDepth(), 0);
	SetSetting(m_passwordHistoryDepthSettingPtr, 1000);
	QCOMPARE(m_settingsPasswordPolicyPtr->GetPasswordHistoryDepth(), imtauth::PasswordPolicyDefaults::MAX_PASSWORD_HISTORY_DEPTH_SETTING);

	ClearSetting(m_minPasswordLengthSettingPtr);
	ClearSetting(m_passwordHistoryDepthSettingPtr);
}


void CPasswordPolicyTest::testSettings_PasswordAges()
{
	int daysUntilExpiration = 0;
	imtauth::CUserInfo userInfo = MakeUserInfo("hash-current", QByteArrayList(), QDateTime::currentDateTimeUtc().addDays(-40));

	// The attribute gives 90 days
	QCOMPARE(m_settingsPasswordPolicyPtr->GetPasswordLifetimeStatus(userInfo, daysUntilExpiration), imtauth::IPasswordPolicy::LS_OK);

	SetSetting(m_maxPasswordAgeSettingPtr, 30);
	QCOMPARE(m_settingsPasswordPolicyPtr->GetPasswordLifetimeStatus(userInfo, daysUntilExpiration), imtauth::IPasswordPolicy::LS_EXPIRED);

	// 0 turns the expiry off
	SetSetting(m_maxPasswordAgeSettingPtr, 0);
	QCOMPARE(m_settingsPasswordPolicyPtr->GetPasswordLifetimeStatus(userInfo, daysUntilExpiration), imtauth::IPasswordPolicy::LS_OK);

	SetSetting(m_minPasswordAgeSettingPtr, 50);
	QVERIFY(!m_settingsPasswordPolicyPtr->IsPasswordChangeAllowed(userInfo));
	SetSetting(m_minPasswordAgeSettingPtr, 10);
	QVERIFY(m_settingsPasswordPolicyPtr->IsPasswordChangeAllowed(userInfo));

	ClearSetting(m_maxPasswordAgeSettingPtr);
	ClearSetting(m_minPasswordAgeSettingPtr);
}


void CPasswordPolicyTest::testSettings_ShortMaximumLength()
{
	SetSetting(m_shortMaximumMinPasswordLengthSettingPtr, 6);

	const imtauth::IPasswordPolicy::StrengthRules rules = m_shortMaximumPasswordPolicyPtr->GetStrengthRules();
	QCOMPARE(rules.minLength, 6);
	QCOMPARE(rules.maxLength, 6);

	QStringList violatedRuleIds;
	QVERIFY(m_shortMaximumPasswordPolicyPtr->ValidatePasswordStrength("user1", "abcdef", violatedRuleIds));
}


void CPasswordPolicyTest::testSettings_SpecialCharacter()
{
	QStringList violatedRuleIds;

	m_requireSpecialCharSettingPtr->SetEnabled(false);
	QVERIFY(!m_settingsPasswordPolicyPtr->GetStrengthRules().requireSpecialChar);
	QVERIFY(m_settingsPasswordPolicyPtr->ValidatePasswordStrength("user1", "Abcdefgh1234", violatedRuleIds));

	// Read on every check
	m_requireSpecialCharSettingPtr->SetEnabled(true);
	QVERIFY(m_settingsPasswordPolicyPtr->GetStrengthRules().requireSpecialChar);
	QVERIFY(!m_settingsPasswordPolicyPtr->ValidatePasswordStrength("user1", "Abcdefgh1234", violatedRuleIds));
	QCOMPARE(violatedRuleIds, QStringList() << "SpecialCharRequired");
	QVERIFY(!m_settingsPasswordPolicyPtr->ValidatePasswordStrength("user1", "Abcdefgh 1234", violatedRuleIds));
	QVERIFY(m_settingsPasswordPolicyPtr->ValidatePasswordStrength("user1", "Abcdefgh-1234", violatedRuleIds));

	m_requireSpecialCharSettingPtr->SetEnabled(false);
}


// Temporary passwords

void CPasswordPolicyTest::testTemporaryPassword_OnlyAnAssignedOneMustBeChanged()
{
	imtauth::CUserInfo userInfo = MakeUserInfo("hash-current");

	m_temporaryAssignedPasswordsSettingPtr->SetEnabled(false);
	imtauth::StoreAssignedPasswordHash(userInfo, "hash-1", m_settingsPasswordPolicyPtr);
	QVERIFY(!userInfo.MustChangePassword());

	m_temporaryAssignedPasswordsSettingPtr->SetEnabled(true);
	imtauth::StoreAssignedPasswordHash(userInfo, "hash-2", m_settingsPasswordPolicyPtr);
	QVERIFY(userInfo.MustChangePassword());
	QCOMPARE(userInfo.GetPasswordHash(), QByteArray("hash-2"));

	// The password the user chooses himself ends it
	imtauth::StoreNewPasswordHash(userInfo, "hash-3", m_settingsPasswordPolicyPtr);
	QVERIFY(!userInfo.MustChangePassword());

	// Without a policy nothing is temporary, as before
	imtauth::StoreAssignedPasswordHash(userInfo, "hash-4", nullptr);
	QVERIFY(!userInfo.MustChangePassword());

	m_temporaryAssignedPasswordsSettingPtr->SetEnabled(false);
}


void CPasswordPolicyTest::testTemporaryPassword_ExpiresAfterItsLifetime()
{
	int daysUntilExpiration = 0;
	const QDateTime now = QDateTime::currentDateTimeUtc();
	const imtauth::CUserInfo fresh = MakeUserInfo("hash", QByteArrayList(), now.addDays(-6), true);
	const imtauth::CUserInfo old = MakeUserInfo("hash", QByteArrayList(), now.addDays(-8), true);
	const imtauth::CUserInfo undated = MakeUserInfo("hash", QByteArrayList(), QDateTime(), true);
	const imtauth::CUserInfo ordinary = MakeUserInfo("hash", QByteArrayList(), now.addDays(-8), false);

	SetSetting(m_temporaryPasswordLifetimeSettingPtr, 7);
	QCOMPARE(m_settingsPasswordPolicyPtr->GetPasswordLifetimeStatus(fresh, daysUntilExpiration), imtauth::IPasswordPolicy::LS_CHANGE_REQUIRED);
	QCOMPARE(m_settingsPasswordPolicyPtr->GetPasswordLifetimeStatus(old, daysUntilExpiration), imtauth::IPasswordPolicy::LS_TEMPORARY_EXPIRED);
	QCOMPARE(m_settingsPasswordPolicyPtr->GetPasswordLifetimeStatus(undated, daysUntilExpiration), imtauth::IPasswordPolicy::LS_CHANGE_REQUIRED);
	QCOMPARE(m_settingsPasswordPolicyPtr->GetPasswordLifetimeStatus(ordinary, daysUntilExpiration), imtauth::IPasswordPolicy::LS_OK);

	// 0 is unlimited
	SetSetting(m_temporaryPasswordLifetimeSettingPtr, 0);
	QCOMPARE(m_settingsPasswordPolicyPtr->GetPasswordLifetimeStatus(old, daysUntilExpiration), imtauth::IPasswordPolicy::LS_CHANGE_REQUIRED);

	ClearSetting(m_temporaryPasswordLifetimeSettingPtr);
}


void CPasswordPolicyTest::testTemporaryPassword_CannotBeKeptWithoutAHistory()
{
	SetSetting(m_passwordHistoryDepthSettingPtr, 0);

	// SettingsPasswordPolicy has no hashing: a comparison that is needed is refused, one that is not needed is skipped
	QVERIFY(!m_settingsPasswordPolicyPtr->IsPasswordReused(MakeUserInfo(LegacyHash("Temp_Pass_1")), "user1", "Temp_Pass_1"));
	QVERIFY(m_settingsPasswordPolicyPtr->IsPasswordReused(MakeUserInfo(LegacyHash("Temp_Pass_1"), QByteArrayList(), QDateTime(), true), "user1", "Temp_Pass_1"));

	ClearSetting(m_passwordHistoryDepthSettingPtr);
}


I_ADD_TEST(CPasswordPolicyTest);
