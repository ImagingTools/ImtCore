// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QObject>
#include <QtTest/QtTest>

// ACF includes
#include <itest/CStandardTestExecutor.h>


/**
	Tests of the task repository (CTaskDbDelegateComp) on a SQLite database: the task row and its watchers are stored,
	loaded, replaced and removed together, and the visibility filter selects the tasks of a user. The repository is the
	component of the composition Partitura/TaskRepositoryTest.acc.
*/
class CTaskRepositorySqliteTest: public QObject
{
	Q_OBJECT

private slots:
	void InsertedTaskIsLoadedWithAllValuesTest();
	void TasksAreNumberedInOrderTest();
	void UpdateReplacesWatchersTest();
	void RemoveDeletesWatchersTest();
	void VisibilityFilterSelectsTasksOfUserTest();
	void PagesAndCountHoldVisibleTasksOnlyTest();
	void UnreadableWatchersFailTheLoadTest();
	void TicketsOfTheReporterTheAssigneesAndTheirColleaguesTest();
	void AssigneesOfOlderTicketsAreAddedTest();
};


