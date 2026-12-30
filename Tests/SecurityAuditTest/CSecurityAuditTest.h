// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once

// Qt includes
#include <QtCore/QObject>
#include <QtCore/QTemporaryDir>
#include <QtTest/QtTest>


/**
	Test of the security audit trail: the JSON line of an event, masking of secrets, the file with its permissions and
	rotation, the opt-out, the events of a user change and of a settings change; the audit log in a collection with its
	log types and organizations.
*/
class CSecurityAuditTest: public QObject
{
	Q_OBJECT

private slots:
	void testEventLine_Fields();
	void testSeverity_FromEventAndOutcome();
	void testSetupToken_IssuedOwnerOnlyAndChecked();
	void testSetupToken_UntrustedFileIsReplaced();
	void testSetupToken_WithoutFileIsRefused();
	void testSanitize_MasksSecrets();
	void testFile_WritesLinesOwnerOnly();
	void testFile_RotatesBySize();
	void testOptOut_WritesNothing();
	void testWithoutFile_ReportsToLogOnly();
	void testUserChange_CreatedPasswordAndRights();
	void testUserChange_OnlySavedChangesByEditor();
	void testMembership_PermissionOrderIsIgnored();
	void testUserChange_RenewedHashIsNoPasswordChange();
	void testSettings_ReportsChangedGroupsOnly();
	void testAuditMessage_SerializeRoundTrip();
	void testSecurityEvent_WrittenToAuditLog();
	void testAuditLog_WritesSanitizedMessage();
	void testAuditLog_ReadsOnlyEntriesOfTenantAndType();
	void testAuditLog_FailsOnReadError();
	void testAuditLog_SkipsUnreadableMessage();
	void testAuditLog_Disabled_WritesNothing();
	void testAuditLog_TakesLoggerMessages();
	void testAuditLog_ServerMessagesNotStoredByDefault();
	void testAuditLog_WriteErrorReportedOnce();
	void testAlert_LockedAccountIsMailedToEveryOfficer();
	void testAlert_FrequentSignIns();
	void testAlert_CriticalEventAlsoWithoutTrail();
	void testAlert_OrdinaryEventsAndNoRecipient();
	void testAlert_FurtherAlertsAreCollected();
	void testAlert_EnteredNameIsCutAndCleaned();
};


