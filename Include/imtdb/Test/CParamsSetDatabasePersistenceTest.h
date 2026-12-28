// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QObject>
#include <QtTest/QtTest>

// ACF includes
#include <itest/CStandardTestExecutor.h>


/**
	Tests of the persistence of settings (imtdb::CParamsSetDatabasePersistenceComp) in the composition that the products use
	(ImtCoreVoce/SettingsDatabasePersistence). The settings are the composition Partitura/SettingsPersistenceTest.acc: the sets
	"Settings" and "AdminSettings", both use the mail settings.
*/
class CParamsSetDatabasePersistenceTest: public QObject
{
	Q_OBJECT
private slots:
	void SettingsAreRestoredTest();
	void DirectoryIsCreatedTest();
	void SetsShareParametersTest();
	void ChangesAreWrittenTogetherTest();
	void ChangeOfOtherProgramIsReadTest();
	void PreviousFileIsImportedOnceTest();
	void BrokenPreviousFileIsNotReplacedTest();
	void UnreadableDatabaseIsNotOverwrittenTest();
	void SecretWithoutStoreIsReportedTest();
};


