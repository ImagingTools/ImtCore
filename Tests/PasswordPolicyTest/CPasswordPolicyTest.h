// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once

// Qt includes
#include <QtCore/QObject>
#include <QtTest/QtTest>

// ACF includes
#include <iprm/IEnableableParam.h>
#include <ipackage/CComponentAccessor.h>
#include <istd/TDelPtr.h>

// ACF-Solutions includes
#include <imeas/INumericValue.h>

// ImtCore includes
#include <imtauth/IPasswordPolicy.h>


/**
	Test class for the configurable password policy (IEC 62443-4-2 CR 1.7).
	Tests password strength rules, password history (reuse) checks,
	password lifetime evaluation and the extended user info data model.
*/
class CPasswordPolicyTest: public QObject
{
	Q_OBJECT

private slots:
	void initTestCase();
	void cleanupTestCase();

	// Password strength
	void testPasswordStrength_AcceptedPassword();
	void testPasswordStrength_TooShort();
	void testPasswordStrength_MissingUppercase();
	void testPasswordStrength_MissingDigit();
	void testPasswordStrength_LoginAsPassword();
	void testPasswordStrength_MultipleViolations();

	// Password history
	void testPasswordReuse_CurrentPassword();
	void testPasswordReuse_HistoryGenerations();
	void testPasswordReuse_TrimmedHistory();
	void testPasswordReuse_SaltedHashes();
	void testPasswordReuse_WithoutHashingIsRefused();
	void testPasswordReuse_UnverifiableHashIsRefused();
	void testOnPasswordChanged_UpdatesHistoryAndTimestamp();

	// Password lifetime
	void testPasswordChangeAllowed_MinimumAge();
	void testLifetimeStatus_Ok();
	void testLifetimeStatus_ExpiresSoon();
	void testLifetimeStatus_Expired();
	void testLifetimeStatus_MustChangePassword();
	void testLifetimeStatus_LegacyUserWithoutTimestamp();

	// User info data model
	void testUserInfo_CopyFromAndClone();
	void testUserInfo_IsEqual();
	void testUserInfo_ResetDataDefaults();

	// User info serialization
	void testUserInfo_SerializationRoundTrip();
	void testUserInfo_SerializationLegacyArchive();

	// Defaults of an unconfigured component
	void testDefaults_UnsetAttributes();
	void testDefaults_HistoryIsKeptWhenUnconfigured();

	// Helpers used on every path that sets a password
	void testCheckNewPassword_StrengthAndReuse();
	void testStoreNewPasswordHash_RecordsTheChange();
	void testReplacePasswordHashOfUser_ReplacesHashAndHistory();
	void testPasswordHashWorkFactor();
	void testKeepNewerStoredCredential_RenewedHash();
	void testKeepNewerStoredCredential_NewerPasswordChange();
	void testKeepNewerStoredCredential_OwnChangesAreKept();

	// Frequently used passwords (NIST SP 800-63B)
	void testCommonPasswords_AreRefusedByDefault();
	void testCommonPasswords_CanBeTurnedOff();

	// Settings of the server
	void testSettings_OverrideTheAttributes();
	void testSettings_InvalidValuesFallBackOrAreBounded();
	void testSettings_PasswordAges();
	void testSettings_ShortMaximumLength();
	void testSettings_SpecialCharacter();

	// Temporary passwords
	void testTemporaryPassword_OnlyAnAssignedOneMustBeChanged();
	void testTemporaryPassword_ExpiresAfterItsLifetime();
	void testTemporaryPassword_CannotBeKeptWithoutAHistory();

private:
	QString m_imtCorePath;
	QString m_registryFile;
	QString m_configFile;
	istd::TDelPtr<ipackage::CComponentAccessor> m_compositePtr;
	imtauth::IPasswordPolicy* m_passwordPolicyPtr = nullptr;
	imtauth::IPasswordPolicy* m_unconfiguredPasswordPolicyPtr = nullptr;
	imtauth::IPasswordPolicy* m_saltedPasswordPolicyPtr = nullptr;
	imtauth::IPasswordPolicy* m_policyWithoutHashingPtr = nullptr;
	imtauth::IPasswordPolicy* m_settingsPasswordPolicyPtr = nullptr;
	imtauth::IPasswordPolicy* m_shortMaximumPasswordPolicyPtr = nullptr;
	imeas::INumericValue* m_minPasswordLengthSettingPtr = nullptr;
	imeas::INumericValue* m_shortMaximumMinPasswordLengthSettingPtr = nullptr;
	imeas::INumericValue* m_passwordHistoryDepthSettingPtr = nullptr;
	imeas::INumericValue* m_minPasswordAgeSettingPtr = nullptr;
	imeas::INumericValue* m_maxPasswordAgeSettingPtr = nullptr;
	iprm::IEnableableParam* m_requireSpecialCharSettingPtr = nullptr;
	iprm::IEnableableParam* m_temporaryAssignedPasswordsSettingPtr = nullptr;
	imeas::INumericValue* m_temporaryPasswordLifetimeSettingPtr = nullptr;
};
