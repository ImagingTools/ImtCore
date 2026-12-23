// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QObject>
#include <QtTest/QtTest>


/**
	Test of the settings of a server changed over GraphQL (CServerSettingsControllerComp) and of the representation of
	settings under it: a change is checked as a whole before anything is applied, the refusal names the parameter,
	unknown parameters are refused, a secret is never given, only the superuser may read or change, one change is one
	notification and one audit event, and the change is made in the main thread.
*/
class CServerSettingsTest: public QObject
{
	Q_OBJECT

private slots:
	void testSet_OutOfLimitsRefusedWithPath();
	void testSet_RefusalInLanguageOfRequest();
	void testSet_RefusedChangeKeepsOtherParameters();
	void testSet_ApplyFailureRestoresChangedParameters();
	void testRepresentation_RefusedChangeNotifiesNothing();
	void testSet_UnknownParameterAndSectionRefused();
	void testSet_UnknownParameterIgnoredWithoutRefusal();
	void testGet_SecretNotGiven();
	void testSet_EmptySecretKept();
	void testTextController_NeverTakesSecret();
	void testFileNameController_RefusedPathReported();
	void testSchedulerController_RefusalReported();
	void testEnableableController_RefusalReported();
	void testSelectionController_RefusalReported();
	void testAccess_SuperuserOnly();
	void testSet_OneNotificationAndOneAuditEvent();
	void testSet_FromWorkerAppliedInMainThread();
	void testSet_BusyMainThreadRefusedAndNotApplied();
	void testAudit_ChangeWhileNotRunningReported();
	void testAudit_UnreadableStateReported();
	void testAudit_ReportedChangeKeptInState();
	void testCommandLine_ExportStoresNothing();
	void testCommandLine_ImportWritesSettingsFile();
	void testCommandLine_ImportReportsUnwrittenFile();
	void testCommandLine_ImportWithoutPersistence();
};


