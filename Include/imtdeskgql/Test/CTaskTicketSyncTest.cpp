// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "CTaskTicketSyncTest.h"


// STL includes
#include <algorithm>
#include <memory>

// Qt includes
#include <QtCore/QTemporaryDir>
#include <QtCore/QUuid>
#include <QtSql/QSqlDatabase>

// ACF includes
#include <iattr/TAttribute.h>
#include <icomp/CRegistryElement.h>

// ImtCore includes
#include <imtbase/IObjectCollection.h>
#include <imtdesk/CSupportTicketComp.h>
#include <imtdesk/CTaskComp.h>
#include <imtdeskgql/TaskHelpers.h>
#include <GeneratedFiles/imtdeskgqlTest/CTaskSyncTest.h>


// The SQL scripts of the tables are resources of the static libraries
static void InitResources()
{
	Q_INIT_RESOURCE(imtdb);
	Q_INIT_RESOURCE(imtdeskdb);
}

static const bool s_isResourcesInitialized = (InitResources(), true);


namespace
{


const QByteArray s_databaseFileName = QByteArrayLiteral("tasksync.sqlite");
const QString s_now = QStringLiteral("2026-11-26T10:00:00.000Z");


QByteArray CreateId()
{
	return QUuid::createUuid().toString(QUuid::WithoutBraces).toUtf8();
}


/**
	The task repository of the composition in a temporary directory.
*/
class CTasks
{
public:
	CTasks()
	{
		icomp::IRegistryElement::AttributeInfo* infoPtr = m_settingsElement.InsertAttributeInfo(
					"DatabasePath",
					iattr::TAttribute<QString>::GetTypeName());
		Q_ASSERT(infoPtr != nullptr);
		infoPtr->attributePtr.SetPtr(new iattr::TAttribute<QString>(m_dir.filePath(QString::fromUtf8(s_databaseFileName))));

		m_compositionPtr.reset(new CTaskSyncTest(&m_settingsElement));
	}

	~CTasks()
	{
		m_compositionPtr.reset();

		const QStringList names = QSqlDatabase::connectionNames();
		for (const QString& name : names){
			if (name.startsWith(QString::fromUtf8(s_databaseFileName))){
				{
					QSqlDatabase database = QSqlDatabase::database(name, false);
					database.close();
				}

				QSqlDatabase::removeDatabase(name);
			}
		}
	}

	bool IsValid() const
	{
		return m_dir.isValid() && GetCollection() != nullptr;
	}

	imtbase::IObjectCollection* GetCollection() const
	{
		return m_compositionPtr->GetInterface<imtbase::IObjectCollection>("Tasks");
	}

	QByteArray Insert(const QByteArray& ticketId, const QByteArray& assigneeId, imtdesk::ITask::TaskStatus status) const
	{
		imtdesk::CTaskComp task;
		task.SetTitle(QStringLiteral("Task"));
		task.SetTicketId(ticketId);
		task.SetAssigneeId(assigneeId);
		task.SetStatus(status);

		return GetCollection()->InsertNewObject("Task", task.GetTitle(), QString(), &task);
	}

	/**
		The tasks of the ticket, sorted by their assignees.
	*/
	QList<std::shared_ptr<imtdesk::CTaskComp>> Load(const QByteArray& ticketId) const
	{
		QList<std::shared_ptr<imtdesk::CTaskComp>> retVal;

		QList<imtbase::IObjectCollection::DataPtr> taskDataList;
		if (!imtdeskgql::LoadTicketTasks(*GetCollection(), ticketId, taskDataList)){
			return retVal;
		}

		for (const imtdesk::ITask* taskPtr : imtdeskgql::GetTasks(taskDataList)){
			std::shared_ptr<imtdesk::CTaskComp> copyPtr = std::make_shared<imtdesk::CTaskComp>();
			copyPtr->CopyFrom(*taskPtr);
			retVal << copyPtr;
		}

		std::sort(retVal.begin(), retVal.end(), [](const std::shared_ptr<imtdesk::CTaskComp>& left, const std::shared_ptr<imtdesk::CTaskComp>& right){
			return left->GetAssigneeId() < right->GetAssigneeId();
		});

		return retVal;
	}

	bool Sync(const imtdesk::ISupportTicket& ticket, bool applySchedule, QString& errorMessage) const
	{
		const imtdeskgql::TaskCreator createTask = [](){
			return imtdesk::ITaskUniquePtr(new imtdesk::CTaskComp());
		};

		return imtdeskgql::SyncTasksWithTicketAssignees(*GetCollection(), createTask, ticket, m_creatorId, applySchedule, errorMessage);
	}

	const QByteArray m_creatorId = CreateId();

private:
	QTemporaryDir m_dir;
	icomp::CRegistryElement m_settingsElement;
	std::unique_ptr<CTaskSyncTest> m_compositionPtr;
};


std::shared_ptr<imtdesk::CTaskComp> CreateTask(const QByteArray& assigneeId, imtdesk::ITask::TaskStatus status)
{
	std::shared_ptr<imtdesk::CTaskComp> taskPtr = std::make_shared<imtdesk::CTaskComp>();
	taskPtr->SetId(CreateId());
	taskPtr->SetAssigneeId(assigneeId);
	taskPtr->SetStatus(status);

	return taskPtr;
}


QList<const imtdesk::ITask*> GetTasks(const QList<std::shared_ptr<imtdesk::CTaskComp>>& tasks)
{
	QList<const imtdesk::ITask*> retVal;
	for (const std::shared_ptr<imtdesk::CTaskComp>& taskPtr : tasks){
		retVal << taskPtr.get();
	}

	return retVal;
}


QByteArrayList Sorted(QByteArrayList ids)
{
	std::sort(ids.begin(), ids.end());

	return ids;
}


} // namespace


void CTaskTicketSyncTest::OpenTaskAssigneesBecomeTicketAssigneesTest()
{
	const QByteArray legacyAssigneeId = CreateId();
	const QByteArray workerId = CreateId();
	const QByteArray finishedWorkerId = CreateId();

	imtdesk::CSupportTicketComp ticket;
	ticket.SetAssigneeIds(QByteArrayList() << legacyAssigneeId);

	const QList<std::shared_ptr<imtdesk::CTaskComp>> tasks = QList<std::shared_ptr<imtdesk::CTaskComp>>()
				<< CreateTask(workerId, imtdesk::ITask::TS_PLANNED)
				<< CreateTask(finishedWorkerId, imtdesk::ITask::TS_DONE)
				<< CreateTask(QByteArray(), imtdesk::ITask::TS_PLANNED);

	QVERIFY(imtdeskgql::ApplyTasksToTicket(ticket, GetTasks(tasks), QByteArrayList(), s_now));

	// A user assigned without a task stays, the responsible user of an open task is added, a finished task adds nobody
	QCOMPARE(Sorted(ticket.GetAssigneeIds()), Sorted(QByteArrayList() << legacyAssigneeId << workerId));

	// Applying the same tasks again changes nothing
	QVERIFY(!imtdeskgql::ApplyTasksToTicket(ticket, GetTasks(tasks), QByteArrayList(), s_now));
}


void CTaskTicketSyncTest::ReleasedAssigneeKeepsTicketWithAnotherOpenTaskTest()
{
	const QByteArray releasedId = CreateId();
	const QByteArray busyId = CreateId();
	const QByteArray newWorkerId = CreateId();

	imtdesk::CSupportTicketComp ticket;
	ticket.SetAssigneeIds(QByteArrayList() << releasedId << busyId);

	// The task of the released user went to the new worker; the busy user still works on another task
	const QList<std::shared_ptr<imtdesk::CTaskComp>> tasks = QList<std::shared_ptr<imtdesk::CTaskComp>>()
				<< CreateTask(newWorkerId, imtdesk::ITask::TS_PLANNED)
				<< CreateTask(busyId, imtdesk::ITask::TS_IN_PROGRESS);

	QVERIFY(imtdeskgql::ApplyTasksToTicket(ticket, GetTasks(tasks), QByteArrayList() << releasedId << busyId, s_now));
	QCOMPARE(Sorted(ticket.GetAssigneeIds()), Sorted(QByteArrayList() << busyId << newWorkerId));

	// Releasing a user who still works on the ticket is no change: the assignees keep their order, the ticket is not saved again
	const QByteArrayList assigneeIds = ticket.GetAssigneeIds();
	QVERIFY(!imtdeskgql::ApplyTasksToTicket(ticket, GetTasks(tasks), QByteArrayList() << assigneeIds.first(), s_now));
	QCOMPARE(ticket.GetAssigneeIds(), assigneeIds);
}


void CTaskTicketSyncTest::WorkMovesTicketForwardOnlyTest()
{
	const QByteArray workerId = CreateId();

	imtdesk::CSupportTicketComp ticket;
	QCOMPARE(ticket.GetWorkflowStatus(), imtdesk::ISupportTicket::WS_NEW);

	QList<std::shared_ptr<imtdesk::CTaskComp>> tasks = QList<std::shared_ptr<imtdesk::CTaskComp>>()
				<< CreateTask(workerId, imtdesk::ITask::TS_PLANNED);
	imtdeskgql::ApplyTasksToTicket(ticket, GetTasks(tasks), QByteArrayList(), s_now);
	QCOMPARE(ticket.GetWorkflowStatus(), imtdesk::ISupportTicket::WS_ASSIGNED);

	tasks.first()->SetStatus(imtdesk::ITask::TS_IN_PROGRESS);
	imtdeskgql::ApplyTasksToTicket(ticket, GetTasks(tasks), QByteArrayList(), s_now);
	QCOMPARE(ticket.GetWorkflowStatus(), imtdesk::ISupportTicket::WS_IN_PROGRESS);

	// Finishing every task does not resolve the ticket
	tasks.first()->SetStatus(imtdesk::ITask::TS_DONE);
	imtdeskgql::ApplyTasksToTicket(ticket, GetTasks(tasks), QByteArrayList() << workerId, s_now);
	QCOMPARE(ticket.GetWorkflowStatus(), imtdesk::ISupportTicket::WS_IN_PROGRESS);
	QVERIFY(ticket.GetAssigneeIds().isEmpty());

	// A resolved ticket stays resolved while new work is planned for it
	imtdesk::CSupportTicketComp resolvedTicket;
	resolvedTicket.SetWorkflowStatus(imtdesk::ISupportTicket::WS_RESOLVED);
	tasks.first()->SetStatus(imtdesk::ITask::TS_IN_PROGRESS);
	imtdeskgql::ApplyTasksToTicket(resolvedTicket, GetTasks(tasks), QByteArrayList(), s_now);
	QCOMPARE(resolvedTicket.GetWorkflowStatus(), imtdesk::ISupportTicket::WS_RESOLVED);
}


void CTaskTicketSyncTest::ResolveIsOnlySuggestedTest()
{
	imtdesk::CSupportTicketComp ticket;
	ticket.SetWorkflowStatus(imtdesk::ISupportTicket::WS_IN_PROGRESS);

	QList<std::shared_ptr<imtdesk::CTaskComp>> tasks;
	QVERIFY(!imtdeskgql::IsResolveSuggested(ticket, GetTasks(tasks)));

	tasks << CreateTask(CreateId(), imtdesk::ITask::TS_DONE) << CreateTask(CreateId(), imtdesk::ITask::TS_IN_PROGRESS);
	QVERIFY(!imtdeskgql::IsResolveSuggested(ticket, GetTasks(tasks)));

	tasks.last()->SetStatus(imtdesk::ITask::TS_CANCELLED);
	QVERIFY(imtdeskgql::IsResolveSuggested(ticket, GetTasks(tasks)));

	// Cancelled work alone is no reason to resolve
	tasks.first()->SetStatus(imtdesk::ITask::TS_CANCELLED);
	QVERIFY(!imtdeskgql::IsResolveSuggested(ticket, GetTasks(tasks)));

	// A ticket that is resolved already needs no suggestion
	tasks.first()->SetStatus(imtdesk::ITask::TS_DONE);
	ticket.SetWorkflowStatus(imtdesk::ISupportTicket::WS_RESOLVED);
	QVERIFY(!imtdeskgql::IsResolveSuggested(ticket, GetTasks(tasks)));
}


void CTaskTicketSyncTest::TicketTasksAreSelectedByTicketTest()
{
	CTasks tasks;
	QVERIFY(tasks.IsValid());

	const QByteArray ticketId = CreateId();
	const QByteArray otherTicketId = CreateId();
	QVERIFY(!tasks.Insert(ticketId, CreateId(), imtdesk::ITask::TS_PLANNED).isEmpty());
	QVERIFY(!tasks.Insert(ticketId, CreateId(), imtdesk::ITask::TS_DONE).isEmpty());
	QVERIFY(!tasks.Insert(otherTicketId, CreateId(), imtdesk::ITask::TS_PLANNED).isEmpty());
	QVERIFY(!tasks.Insert(QByteArray(), CreateId(), imtdesk::ITask::TS_PLANNED).isEmpty());

	const QList<std::shared_ptr<imtdesk::CTaskComp>> ticketTasks = tasks.Load(ticketId);
	QCOMPARE(ticketTasks.size(), 2);
	for (const std::shared_ptr<imtdesk::CTaskComp>& taskPtr : ticketTasks){
		QCOMPARE(taskPtr->GetTicketId(), ticketId);
	}

	QCOMPARE(tasks.Load(otherTicketId).size(), 1);

	// A ticket id that is no UUID selects nothing instead of failing
	QList<imtbase::IObjectCollection::DataPtr> taskDataList;
	QVERIFY(imtdeskgql::LoadTicketTasks(*tasks.GetCollection(), QByteArrayLiteral("not-a-ticket"), taskDataList));
	QVERIFY(taskDataList.isEmpty());
}


void CTaskTicketSyncTest::AssigningTicketPlansTasksTest()
{
	CTasks tasks;
	QVERIFY(tasks.IsValid());

	const QByteArray firstId = CreateId();
	const QByteArray secondId = CreateId();

	imtdesk::CSupportTicketComp ticket;
	ticket.SetId(CreateId());
	ticket.SetTitle(QStringLiteral("License does not start"));
	ticket.SetProjectId(QByteArrayLiteral("project-1"));
	ticket.SetPriority(imtdesk::ISupportTicket::TP_HIGH);
	ticket.SetAssigneeIds(QByteArrayList() << firstId << secondId);
	ticket.SetDueDate(QStringLiteral("2026-12-01T00:00:00.000Z"));

	QString errorMessage;
	QVERIFY2(tasks.Sync(ticket, false, errorMessage), qPrintable(errorMessage));

	const QList<std::shared_ptr<imtdesk::CTaskComp>> planned = tasks.Load(ticket.GetId());
	QCOMPARE(planned.size(), 2);
	QCOMPARE(Sorted(QByteArrayList() << planned[0]->GetAssigneeId() << planned[1]->GetAssigneeId()), Sorted(QByteArrayList() << firstId << secondId));
	for (const std::shared_ptr<imtdesk::CTaskComp>& taskPtr : planned){
		QCOMPARE(taskPtr->GetTitle(), ticket.GetTitle());
		QCOMPARE(taskPtr->GetProjectId(), ticket.GetProjectId());
		QCOMPARE(taskPtr->GetPriority(), imtdesk::ITask::TP_HIGH);
		QCOMPARE(taskPtr->GetStatus(), imtdesk::ITask::TS_PLANNED);
		QCOMPARE(taskPtr->GetCreatorId(), tasks.m_creatorId);
		QCOMPARE(QDateTime::fromString(taskPtr->GetDueDate(), Qt::ISODateWithMs), QDateTime::fromString(ticket.GetDueDate(), Qt::ISODateWithMs));
	}

	// Repeating the assignment plans nothing twice
	QVERIFY2(tasks.Sync(ticket, false, errorMessage), qPrintable(errorMessage));
	QCOMPARE(tasks.Load(ticket.GetId()).size(), 2);
}


void CTaskTicketSyncTest::UnassigningTicketCancelsPlannedTasksOnlyTest()
{
	CTasks tasks;
	QVERIFY(tasks.IsValid());

	const QByteArray plannedId = CreateId();
	const QByteArray workingId = CreateId();

	imtdesk::CSupportTicketComp ticket;
	ticket.SetId(CreateId());
	ticket.SetTitle(QStringLiteral("Ticket"));
	QVERIFY(!tasks.Insert(ticket.GetId(), plannedId, imtdesk::ITask::TS_PLANNED).isEmpty());
	QVERIFY(!tasks.Insert(ticket.GetId(), workingId, imtdesk::ITask::TS_IN_PROGRESS).isEmpty());

	// Both are unassigned from the ticket: the work that has not started is cancelled, the started work stays
	QString errorMessage;
	QVERIFY2(tasks.Sync(ticket, false, errorMessage), qPrintable(errorMessage));

	const QList<std::shared_ptr<imtdesk::CTaskComp>> result = tasks.Load(ticket.GetId());
	QCOMPARE(result.size(), 2);
	for (const std::shared_ptr<imtdesk::CTaskComp>& taskPtr : result){
		if (taskPtr->GetAssigneeId() == plannedId){
			QCOMPARE(taskPtr->GetStatus(), imtdesk::ITask::TS_CANCELLED);
			QVERIFY(!taskPtr->GetCompletedAt().isEmpty());
		}
		else{
			QCOMPARE(taskPtr->GetStatus(), imtdesk::ITask::TS_IN_PROGRESS);
		}
	}

	// Assigning the user again plans new work instead of reviving the cancelled task
	ticket.SetAssigneeIds(QByteArrayList() << plannedId);
	QVERIFY2(tasks.Sync(ticket, false, errorMessage), qPrintable(errorMessage));
	QCOMPARE(tasks.Load(ticket.GetId()).size(), 3);
}


void CTaskTicketSyncTest::AssigningTicketAppliesScheduleToPlannedTasksTest()
{
	CTasks tasks;
	QVERIFY(tasks.IsValid());

	const QByteArray plannedId = CreateId();
	const QByteArray workingId = CreateId();

	imtdesk::CSupportTicketComp ticket;
	ticket.SetId(CreateId());
	ticket.SetTitle(QStringLiteral("Ticket"));
	ticket.SetAssigneeIds(QByteArrayList() << plannedId << workingId);
	QVERIFY(!tasks.Insert(ticket.GetId(), plannedId, imtdesk::ITask::TS_PLANNED).isEmpty());
	QVERIFY(!tasks.Insert(ticket.GetId(), workingId, imtdesk::ITask::TS_IN_PROGRESS).isEmpty());

	ticket.SetStartDate(QStringLiteral("2026-12-01T00:00:00.000Z"));
	ticket.SetDueDate(QStringLiteral("2026-12-05T00:00:00.000Z"));
	ticket.SetPlannedEffort(120);

	QString errorMessage;
	QVERIFY2(tasks.Sync(ticket, true, errorMessage), qPrintable(errorMessage));

	for (const std::shared_ptr<imtdesk::CTaskComp>& taskPtr : tasks.Load(ticket.GetId())){
		if (taskPtr->GetAssigneeId() == plannedId){
			QCOMPARE(QDateTime::fromString(taskPtr->GetDueDate(), Qt::ISODateWithMs), QDateTime::fromString(ticket.GetDueDate(), Qt::ISODateWithMs));
			QCOMPARE(taskPtr->GetPlannedEffort(), 120);
		}
		else{
			// The schedule of started work is the decision of its assignee
			QVERIFY(taskPtr->GetDueDate().isEmpty());
			QCOMPARE(taskPtr->GetPlannedEffort(), 0);
		}
	}
}


I_ADD_TEST(CTaskTicketSyncTest);


