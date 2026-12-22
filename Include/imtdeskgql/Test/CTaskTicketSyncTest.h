// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QObject>
#include <QtTest/QtTest>

// ACF includes
#include <itest/CStandardTestExecutor.h>


/**
	Tests of the rules between a ticket and its tasks (TaskHelpers.h): the ticket follows its tasks, resolving is
	only suggested, and the clients that still assign tickets get the tasks of the assignees. The tasks are stored
	in a SQLite database by the composition Partitura/TaskSyncTest.acc.
*/
class CTaskTicketSyncTest: public QObject
{
	Q_OBJECT

private slots:
	void OpenTaskAssigneesBecomeTicketAssigneesTest();
	void ReleasedAssigneeKeepsTicketWithAnotherOpenTaskTest();
	void WorkMovesTicketForwardOnlyTest();
	void ResolveIsOnlySuggestedTest();
	void TicketTasksAreSelectedByTicketTest();
	void AssigningTicketPlansTasksTest();
	void UnassigningTicketCancelsPlannedTasksOnlyTest();
	void AssigningTicketAppliesScheduleToPlannedTasksTest();
};


