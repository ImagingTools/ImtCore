// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once

// Qt includes
#include <QtCore/QObject>
#include <QtTest/QtTest>


/**
	Test of the secret store: envelope encryption, damaged and moved values, a missing or other master key,
	damaged store files, the master key wrapper and the platform key source (key file, systemd credential).
*/
class CSecretStoreTest: public QObject
{
	Q_OBJECT

private slots:
	void testStore_SetGetRemove();
	void testStore_FileHoldsNoPlainText();
	void testStore_ChangedOrMovedValueIsRefused();
	void testStore_DamagedFileIsNeverOverwritten();
	void testStore_MissingKeyIsCreatedForEmptyStoreOnly();
	void testStore_OtherMasterKeyIsRefused();
	void testStore_FailingKeySource();
	void testStore_InvalidNames();
	void testStore_SecondInstanceSharesTheFile();
	void testStore_AddKeepsExistingSecret();
	void testStore_LimitsAreKept();
	void testSecretParam_ReadsAndWritesTheStore();
	void testSecretParam_SettingsHoldNoSecret();
	void testSecretParam_GeneratedKey();
	void testSecretParam_UnavailableStore();
	void testSecretParam_WithoutStore();
	void testDatabaseSettings_PasswordInParam();
	void testStore_Status();
	void testRecovery_Document();
	void testRecovery_ExportAndImport();
	void testRotation_ReplacesKeyAndKeepsValues();
	void testRotation_FailedCommitChangesNothing();
	void testRotation_InterruptedRotationIsFinished();
	void testRotation_UncommittedJournalIsDropped();
	void testRotation_StoppedCommitKeepsJournal();
	void testWrapper_ContextIsBound();
	void testTpm_BoundKey();
	void testTpm_KeyInTpm();
	void testPkcs11_KeyInToken();
	void testPkcs11_StoreAndRotation();
	void testPkcs11_InterruptedCommit();
	void testVault_TransitKey();
	void testVault_AppRoleAndStore();
	void testVault_HttpRequest();
	void testPlatformSource_KeyFile();
	void testPlatformSource_SystemdCredential();
	void testPlatformSource_StoreAndReplace();
	void testSystemProtector_NoClearText();
	void testAesProtector_KeyFromTheStore();
};

