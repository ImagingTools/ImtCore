// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QObject>
#include <QtTest/QtTest>

// ACF includes
#include <itest/CStandardTestExecutor.h>


/**
	Tests of the parameter sets in a SQLite database (imtdb::CParamsSetStore).
*/
class CParamsSetStoreTest: public QObject
{
	Q_OBJECT
private slots:
	void ParametersAreRestoredTest();
	void EveryParameterHasRowWithVersionTest();
	void ObserverGetsOneNotificationTest();

	// Changes of the parameter set in a new version of the program
	void NewParameterKeepsDefaultTest();
	void RemovedParameterKeepsRowTest();
	void OldValueIsMigratedTest();
	void MigrationIsDoneStepByStepTest();
	void ParameterOfOtherTypeIsMigratedTest();
	void RenamedParameterKeepsValueTest();
	void MovedSetKeepsValuesTest();
	void ParameterIsMovedFromReplacedSetTest();

	// A value that cannot be used
	void NotUsableValueConcernsOneParameterTest_data();
	void NotUsableValueConcernsOneParameterTest();
	void ChangeWithoutNewVersionIsNotStoredTest();

	// Composition and aggregation
	void SharedParameterIsOneRowTest();
	void SharedSetIsOneRowTest();
	void SetOfStoreIsNotOwnedByOtherSetTest();
	void SharedParameterIsSplitTest();
	void ParametersAreMergedTest();
	void OwnerIsRemovedTest();
	void ReplacedSetIsRemovedWithOwnedParametersTest();
	void SetThatContainsItselfTest();

	// Several programs with one database
	void OnlyChangedParametersAreWrittenTest();
	void ChangesOfOtherProgramAreFoundTest();
	void SaveWithoutChangesWritesNothingTest();
	void FailedSaveChangesNothingTest();

	// What is not stored
	void SecretIsNotStoredTest();
	void TemporaryParameterIsNotStoredTest();
	void ParameterWithoutTypeIsReportedTest();
	void OtherDatabaseIsRefusedTest();
};


