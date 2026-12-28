// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QObject>
#include <QtTest/QtTest>

// ACF includes
#include <itest/CStandardTestExecutor.h>


/**
	Tests of the persistence of a parameter set in a SQLite file (imtdb::CSqliteParamsSetPersistenceComp).
*/
class CSqliteParamsSetPersistenceTest: public QObject
{
	Q_OBJECT
private slots:
	void ParametersAreRestoredTest();
	void EveryParameterHasRowWithVersionTest();
	void FileHasOnlySavedSetTest();
	void OneComponentSavesSeveralSetsTest();
	void SetIsSavedInOtherThreadTest();
	void ObserverGetsOneNotificationTest();
	void SettingsAreKeptByAutoPersistenceTest();

	// Changes of the parameter set in a new version of the program
	void NewParameterKeepsDefaultTest();
	void RemovedParameterIsIgnoredTest();
	void OldValueIsMigratedTest();
	void MigrationIsDoneStepByStepTest();
	void ParameterOfOtherTypeIsMigratedTest();
	void MovedParameterKeepsValueTest();
	void MovedSetKeepsValuesTest();
	void ParameterIsMovedFromReplacedSetTest();

	// A value that cannot be used
	void NotUsableValueConcernsOneParameterTest_data();
	void NotUsableValueConcernsOneParameterTest();
	void ChangeWithoutNewVersionIsNotStoredTest();

	// Composition and aggregation
	void SharedParameterIsOneRowTest();
	void SharedSetIsOneRowTest();
	void SharedParameterIsSplitTest();
	void ParametersAreMergedTest();
	void OwnerIsRemovedTest();
	void SetThatContainsItselfTest();

	// A file or an object that cannot be used
	void MissingFileIsNotLoadedTest();
	void DamagedFileIsNotLoadedTest();
	void OtherTablesVersionIsNotLoadedTest();
	void FailedSaveChangesNothingTest();
	void OtherObjectIsRefusedTest();

	// What is not stored
	void SecretIsNotStoredTest();
	void TemporaryParameterIsNotStoredTest();
	void ParameterWithoutTypeIsReportedTest();
};


