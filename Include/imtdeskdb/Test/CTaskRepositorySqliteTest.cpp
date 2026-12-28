// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "CTaskRepositorySqliteTest.h"


// STL includes
#include <algorithm>
#include <memory>

// Qt includes
#include <QtCore/QTemporaryDir>
#include <QtCore/QUuid>
#include <QtSql/QSqlDatabase>
#include <QtSql/QSqlError>
#include <QtSql/QSqlQuery>

// ACF includes
#include <iattr/TAttribute.h>
#include <icomp/CRegistryElement.h>
#include <icomp/TSimComponentWrap.h>
#include <iprm/CParamsSet.h>

// ImtCore includes
#include <imtauth/CUserGroupFilter.h>
#include <imtbase/IObjectCollection.h>
#include <imtdb/IDatabaseEngine.h>
#include <imtdesk/CSupportTicketComp.h>
#include <imtdesk/CTask.h>
#include <GeneratedFiles/imtdeskdbTest/CTaskRepositoryTest.h>


// The SQL scripts of the tables are resources of the static libraries
static void InitResources()
{
	Q_INIT_RESOURCE(imtdb);
	Q_INIT_RESOURCE(imtdeskdb);
}

static const bool s_isResourcesInitialized = (InitResources(), true);


namespace
{


const QByteArray s_databaseFileName = QByteArrayLiteral("tasks.sqlite");


QByteArray CreateId()
{
	return QUuid::createUuid().toString(QUuid::WithoutBraces).toUtf8();
}


/**
	The composition of the repository in a temporary directory. The connections of the engine are closed before the directory is removed.
*/
class CRepository
{
public:
	CRepository()
	{
		icomp::IRegistryElement::AttributeInfo* infoPtr = m_settingsElement.InsertAttributeInfo(
					"DatabasePath",
					iattr::TAttribute<QString>::GetTypeName());
		Q_ASSERT(infoPtr != nullptr);
		infoPtr->attributePtr.SetPtr(new iattr::TAttribute<QString>(m_dir.filePath(QString::fromUtf8(s_databaseFileName))));

		m_compositionPtr.reset(new CTaskRepositoryTest(&m_settingsElement));
	}

	~CRepository()
	{
		CloseDatabase();
	}

	void CloseDatabase()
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
		return m_dir.isValid() && GetTasks() != nullptr && GetEngine() != nullptr;
	}

	imtbase::IObjectCollection* GetTasks() const
	{
		return m_compositionPtr->GetInterface<imtbase::IObjectCollection>("Tasks");
	}

	imtbase::IObjectCollection* GetTickets() const
	{
		return m_compositionPtr->GetInterface<imtbase::IObjectCollection>("Tickets");
	}

	/// The composition is made anew on the same database, as after a restart of the server
	void Restart()
	{
		CloseDatabase();
		m_compositionPtr.reset(new CTaskRepositoryTest(&m_settingsElement));
	}

	bool Execute(const QByteArray& query) const
	{
		QSqlError sqlError;
		GetEngine()->ExecSqlQuery(query, &sqlError);

		return sqlError.type() == QSqlError::NoError;
	}

	QByteArray InsertTicket(const QByteArray& reporterId, const QByteArrayList& assigneeIds) const
	{
		icomp::TSimSharedComponentPtr<imtdesk::CSupportTicketComp> ticket;
		ticket->SetTitle(QStringLiteral("Ticket"));
		ticket->SetReporterId(reporterId);
		ticket->SetAssigneeIds(assigneeIds);

		return GetTickets()->InsertNewObject("Ticket", ticket->GetTitle(), QString(), &*ticket);
	}

	QByteArrayList SelectVisibleTickets(const QByteArray& userId, const QByteArrayList& groupIds = QByteArrayList()) const
	{
		imtauth::CUserGroupFilter groupFilter;
		groupFilter.SetUserId(userId);
		groupFilter.SetGroupIds(groupIds);

		iprm::CParamsSet filterParams;
		filterParams.SetEditableParameter("GroupFilter", &groupFilter);

		QByteArrayList ticketIds = GetTickets()->GetElementIds(0, -1, &filterParams);
		std::sort(ticketIds.begin(), ticketIds.end());

		return ticketIds;
	}

	imtdb::IDatabaseEngine* GetEngine() const
	{
		return m_compositionPtr->GetInterface<imtdb::IDatabaseEngine>("Engine");
	}

	QByteArray Insert(const imtdesk::ITask& task) const
	{
		return GetTasks()->InsertNewObject("Task", task.GetTitle(), task.GetDescription(), &task);
	}

	/**
		The task of the collection, null if it cannot be loaded. The data pointer keeps the loaded object alive.
	*/
	imtdesk::ITask* Load(const QByteArray& taskId, imtbase::IObjectCollection::DataPtr& dataPtr) const
	{
		if (!GetTasks()->GetObjectData(taskId, dataPtr)){
			return nullptr;
		}

		return dynamic_cast<imtdesk::ITask*>(dataPtr.GetPtr());
	}

	int CountWatcherRows(const QByteArray& taskId) const
	{
		QSqlError sqlError;
		QSqlQuery query = GetEngine()->ExecSqlQuery(
					QStringLiteral(R"(SELECT COUNT(*) FROM "TaskWatchers" WHERE "TaskId"='%1';)")
								.arg(QString::fromUtf8(taskId)).toUtf8(),
					&sqlError);
		if (sqlError.type() != QSqlError::NoError || !query.next()){
			return -1;
		}

		return query.value(0).toInt();
	}

	int CountVisibleTasks(const QByteArray& userId) const
	{
		imtauth::CUserGroupFilter groupFilter;
		groupFilter.SetUserId(userId);

		iprm::CParamsSet filterParams;
		filterParams.SetEditableParameter("GroupFilter", &groupFilter);

		return GetTasks()->GetElementsCount(&filterParams);
	}

	QByteArrayList SelectVisibleTasks(const QByteArray& userId, int offset = 0, int count = -1) const
	{
		istd::TDelPtr<imtauth::CUserGroupFilter> groupFilterPtr(new imtauth::CUserGroupFilter());
		groupFilterPtr->SetUserId(userId);

		iprm::CParamsSet filterParams;
		filterParams.SetEditableParameter("GroupFilter", groupFilterPtr.PopPtr(), true);

		QByteArrayList taskIds = GetTasks()->GetElementIds(offset, count, &filterParams);
		std::sort(taskIds.begin(), taskIds.end());

		return taskIds;
	}

private:
	QTemporaryDir m_dir;
	icomp::CRegistryElement m_settingsElement;
	std::unique_ptr<CTaskRepositoryTest> m_compositionPtr;
};


void FillTask(imtdesk::CTask& task)
{
	task.SetTitle(QStringLiteral("Prüfung der Lizenz 'Pro'"));
	task.SetDescription(QStringLiteral("Check the license of the customer"));
	task.SetTicketId(CreateId());
	task.SetProjectId(QByteArrayLiteral("project-1"));
	task.SetAssigneeId(CreateId());
	task.SetWatcherIds(QByteArrayList() << CreateId() << CreateId());
	task.SetCreatorId(CreateId());
	task.SetStatus(imtdesk::ITask::TS_IN_PROGRESS);
	task.SetPriority(imtdesk::ITask::TP_HIGH);
	task.SetStartDate(QStringLiteral("2026-11-26T00:00:00.000Z"));
	task.SetDueDate(QStringLiteral("2026-11-30T00:00:00.000Z"));
	task.SetPlannedEffort(90);
}


} // namespace


void CTaskRepositorySqliteTest::InsertedTaskIsLoadedWithAllValuesTest()
{
	CRepository repository;
	QVERIFY(repository.IsValid());

	imtdesk::CTask task;
	FillTask(task);
	task.SetCompletedAt(QStringLiteral("2026-11-29T12:30:00.000Z"));

	const QByteArray taskId = repository.Insert(task);
	QVERIFY(!taskId.isEmpty());

	imtbase::IObjectCollection::DataPtr loadedPtrData;
	imtdesk::ITask* loadedPtr = repository.Load(taskId, loadedPtrData);
	QVERIFY(loadedPtr != nullptr);

	QCOMPARE(loadedPtr->GetId(), taskId);
	QCOMPARE(loadedPtr->GetTitle(), task.GetTitle());
	QCOMPARE(loadedPtr->GetDescription(), task.GetDescription());
	QCOMPARE(loadedPtr->GetTicketId(), task.GetTicketId());
	QCOMPARE(loadedPtr->GetProjectId(), task.GetProjectId());
	QCOMPARE(loadedPtr->GetAssigneeId(), task.GetAssigneeId());
	QCOMPARE(loadedPtr->GetWatcherIds(), task.GetWatcherIds());
	QCOMPARE(loadedPtr->GetCreatorId(), task.GetCreatorId());
	QCOMPARE(loadedPtr->GetStatus(), imtdesk::ITask::TS_IN_PROGRESS);
	QCOMPARE(loadedPtr->GetPriority(), imtdesk::ITask::TP_HIGH);
	QCOMPARE(QDateTime::fromString(loadedPtr->GetStartDate(), Qt::ISODateWithMs), QDateTime::fromString(task.GetStartDate(), Qt::ISODateWithMs));
	QCOMPARE(QDateTime::fromString(loadedPtr->GetDueDate(), Qt::ISODateWithMs), QDateTime::fromString(task.GetDueDate(), Qt::ISODateWithMs));
	QCOMPARE(QDateTime::fromString(loadedPtr->GetCompletedAt(), Qt::ISODateWithMs), QDateTime::fromString(task.GetCompletedAt(), Qt::ISODateWithMs));
	QCOMPARE(loadedPtr->GetPlannedEffort(), 90);
	QVERIFY(!loadedPtr->GetCreatedAt().isEmpty());
}


void CTaskRepositorySqliteTest::TasksAreNumberedInOrderTest()
{
	CRepository repository;
	QVERIFY(repository.IsValid());

	imtdesk::CTask task;
	task.SetTitle(QStringLiteral("First"));
	const QByteArray firstId = repository.Insert(task);
	task.SetTitle(QStringLiteral("Second"));
	const QByteArray secondId = repository.Insert(task);
	QVERIFY(!firstId.isEmpty());
	QVERIFY(!secondId.isEmpty());

	imtbase::IObjectCollection::DataPtr firstPtrData;
	imtdesk::ITask* firstPtr = repository.Load(firstId, firstPtrData);
	imtbase::IObjectCollection::DataPtr secondPtrData;
	imtdesk::ITask* secondPtr = repository.Load(secondId, secondPtrData);
	QVERIFY(firstPtr != nullptr);
	QVERIFY(secondPtr != nullptr);
	QCOMPARE(firstPtr->GetNumber(), 1);
	QCOMPARE(secondPtr->GetNumber(), 2);

	// An unscheduled, unassigned task keeps its values empty, not "invalid" strings
	QVERIFY(firstPtr->GetAssigneeId().isEmpty());
	QVERIFY(firstPtr->GetTicketId().isEmpty());
	QVERIFY(firstPtr->GetDueDate().isEmpty());
	QVERIFY(firstPtr->GetCompletedAt().isEmpty());
	QVERIFY(firstPtr->GetWatcherIds().isEmpty());
}


void CTaskRepositorySqliteTest::UpdateReplacesWatchersTest()
{
	CRepository repository;
	QVERIFY(repository.IsValid());

	imtdesk::CTask task;
	FillTask(task);
	const QByteArray taskId = repository.Insert(task);
	QVERIFY(!taskId.isEmpty());
	QCOMPARE(repository.CountWatcherRows(taskId), 2);

	const QByteArray keptWatcherId = task.GetWatcherIds().first();
	const QByteArray newWatcherId = CreateId();
	const QByteArray newAssigneeId = CreateId();

	imtbase::IObjectCollection::DataPtr loadedPtrData;
	imtdesk::ITask* loadedPtr = repository.Load(taskId, loadedPtrData);
	QVERIFY(loadedPtr != nullptr);
	loadedPtr->SetWatcherIds(QByteArrayList() << newWatcherId << keptWatcherId << newWatcherId);
	loadedPtr->SetAssigneeId(newAssigneeId);
	loadedPtr->SetStatus(imtdesk::ITask::TS_DONE);
	QVERIFY(repository.GetTasks()->SetObjectData(taskId, *loadedPtr));

	imtbase::IObjectCollection::DataPtr updatedPtrData;
	imtdesk::ITask* updatedPtr = repository.Load(taskId, updatedPtrData);
	QVERIFY(updatedPtr != nullptr);
	QByteArrayList expectedWatchers = QByteArrayList() << newWatcherId << keptWatcherId;
	std::sort(expectedWatchers.begin(), expectedWatchers.end());
	QCOMPARE(updatedPtr->GetWatcherIds(), expectedWatchers);
	QCOMPARE(repository.CountWatcherRows(taskId), 2);
	QCOMPARE(updatedPtr->GetAssigneeId(), newAssigneeId);
	QCOMPARE(updatedPtr->GetStatus(), imtdesk::ITask::TS_DONE);
	QCOMPARE(updatedPtr->GetNumber(), loadedPtr->GetNumber());

	// Removing every watcher leaves no rows behind
	updatedPtr->SetWatcherIds(QByteArrayList());
	QVERIFY(repository.GetTasks()->SetObjectData(taskId, *updatedPtr));
	QCOMPARE(repository.CountWatcherRows(taskId), 0);
}


void CTaskRepositorySqliteTest::RemoveDeletesWatchersTest()
{
	CRepository repository;
	QVERIFY(repository.IsValid());

	imtdesk::CTask task;
	FillTask(task);
	const QByteArray removedId = repository.Insert(task);
	const QByteArray keptId = repository.Insert(task);
	QVERIFY(!removedId.isEmpty());
	QVERIFY(!keptId.isEmpty());

	QVERIFY(repository.GetTasks()->RemoveElements(QByteArrayList() << removedId));

	imtbase::IObjectCollection::DataPtr checkData1;
	QVERIFY(repository.Load(removedId, checkData1) == nullptr);
	QCOMPARE(repository.CountWatcherRows(removedId), 0);
	imtbase::IObjectCollection::DataPtr checkData2;
	QVERIFY(repository.Load(keptId, checkData2) != nullptr);
	QCOMPARE(repository.CountWatcherRows(keptId), 2);
}


void CTaskRepositorySqliteTest::VisibilityFilterSelectsTasksOfUserTest()
{
	CRepository repository;
	QVERIFY(repository.IsValid());

	const QByteArray userId = CreateId();
	const QByteArray otherUserId = CreateId();

	imtdesk::CTask task;
	task.SetTitle(QStringLiteral("Assigned"));
	task.SetAssigneeId(userId);
	const QByteArray assignedId = repository.Insert(task);

	task.SetTitle(QStringLiteral("Created"));
	task.SetAssigneeId(otherUserId);
	task.SetCreatorId(userId);
	const QByteArray createdId = repository.Insert(task);

	task.SetTitle(QStringLiteral("Watched"));
	task.SetCreatorId(otherUserId);
	task.SetWatcherIds(QByteArrayList() << otherUserId << userId);
	const QByteArray watchedId = repository.Insert(task);

	task.SetTitle(QStringLiteral("Foreign"));
	task.SetWatcherIds(QByteArrayList() << otherUserId);
	const QByteArray foreignId = repository.Insert(task);

	QVERIFY(!assignedId.isEmpty() && !createdId.isEmpty() && !watchedId.isEmpty() && !foreignId.isEmpty());

	QByteArrayList expectedIds = QByteArrayList() << assignedId << createdId << watchedId;
	std::sort(expectedIds.begin(), expectedIds.end());
	QCOMPARE(repository.SelectVisibleTasks(userId), expectedIds);

	// A filter without a user selects nothing instead of everything
	QVERIFY(repository.SelectVisibleTasks(QByteArray()).isEmpty());

	// Without the filter every task is selected
	QCOMPARE(repository.GetTasks()->GetElementIds().size(), 4);
}


void CTaskRepositorySqliteTest::PagesAndCountHoldVisibleTasksOnlyTest()
{
	CRepository repository;
	QVERIFY(repository.IsValid());

	const QByteArray userId = CreateId();
	const QByteArray otherUserId = CreateId();

	// The tasks of the user lie between those of another one
	imtdesk::CTask task;
	QByteArrayList ownIds;
	for (int i = 0; i < 6; ++i){
		const bool isOwn = i % 3 == 2;
		task.SetTitle(QStringLiteral("Task %1").arg(i));
		task.SetAssigneeId(isOwn ? userId : otherUserId);
		const QByteArray taskId = repository.Insert(task);
		QVERIFY(!taskId.isEmpty());
		if (isOwn){
			ownIds << taskId;
		}
	}
	std::sort(ownIds.begin(), ownIds.end());

	QCOMPARE(repository.CountVisibleTasks(userId), 2);
	QCOMPARE(repository.CountVisibleTasks(CreateId()), 0);
	QCOMPARE(repository.CountVisibleTasks(QByteArray()), 0);

	// The first page is full although foreign tasks come first
	QCOMPARE(repository.SelectVisibleTasks(userId, 0, 2), ownIds);
	QVERIFY(repository.SelectVisibleTasks(userId, 2, 2).isEmpty());
}


void CTaskRepositorySqliteTest::UnreadableWatchersFailTheLoadTest()
{
	CRepository repository;
	QVERIFY(repository.IsValid());

	imtdesk::CTask task;
	FillTask(task);
	const QByteArray taskId = repository.Insert(task);
	QVERIFY(!taskId.isEmpty());

	// A task loaded without its watchers would drop them on the next save: the load must fail instead
	QSqlError sqlError;
	repository.GetEngine()->ExecSqlQuery(QByteArrayLiteral(R"(DROP TABLE "TaskWatchers";)"), &sqlError);
	QCOMPARE(sqlError.type(), QSqlError::NoError);

	imtbase::IObjectCollection::DataPtr checkData3;
	QVERIFY(repository.Load(taskId, checkData3) == nullptr);
}


void CTaskRepositorySqliteTest::TicketsOfTheReporterTheAssigneesAndTheirColleaguesTest()
{
	CRepository repository;
	QVERIFY(repository.IsValid() && repository.GetTickets() != nullptr);

	const QByteArray reporterId = CreateId();
	const QByteArray assigneeId = CreateId();
	const QByteArray colleagueId = CreateId();
	const QByteArray groupId = CreateId();
	QVERIFY(repository.Execute(R"(CREATE TABLE "Users" ("DocumentId" TEXT, "State" TEXT, "Document" TEXT);)"));
	for (const QByteArray& userId : {reporterId, assigneeId}){
		QVERIFY(repository.Execute(R"(INSERT INTO "Users" VALUES(')" + userId + R"(', 'Active', '{"Groups":[")" + groupId + R"("]}');)"));
	}

	const QByteArray reportedId = repository.InsertTicket(reporterId, {});
	const QByteArray assignedId = repository.InsertTicket(CreateId(), {CreateId(), assigneeId});
	const QByteArray foreignId = repository.InsertTicket(CreateId(), {CreateId()});
	QVERIFY(!reportedId.isEmpty() && !assignedId.isEmpty() && !foreignId.isEmpty());

	QCOMPARE(repository.SelectVisibleTickets(reporterId), QByteArrayList({reportedId}));
	QCOMPARE(repository.SelectVisibleTickets(assigneeId), QByteArrayList({assignedId}));

	// A colleague sees the tickets reported by and assigned to the members of its group
	QVERIFY(repository.SelectVisibleTickets(colleagueId).isEmpty());
	QByteArrayList colleagueTicketIds = {reportedId, assignedId};
	std::sort(colleagueTicketIds.begin(), colleagueTicketIds.end());
	QCOMPARE(repository.SelectVisibleTickets(colleagueId, {groupId}), colleagueTicketIds);
	QVERIFY(repository.SelectVisibleTickets(colleagueId, {CreateId()}).isEmpty());

	// Assigned to somebody else
	imtbase::IObjectCollection::DataPtr dataPtr;
	QVERIFY(repository.GetTickets()->GetObjectData(assignedId, dataPtr));
	auto* ticketPtr = dynamic_cast<imtdesk::ISupportTicket*>(dataPtr.GetPtr());
	QVERIFY(ticketPtr != nullptr);
	ticketPtr->SetAssigneeIds({reporterId});
	QVERIFY(repository.GetTickets()->SetObjectData(assignedId, *ticketPtr));
	QVERIFY(repository.SelectVisibleTickets(assigneeId).isEmpty());
	QCOMPARE(repository.SelectVisibleTickets(reporterId), colleagueTicketIds);
}


void CTaskRepositorySqliteTest::AssigneesOfOlderTicketsAreAddedTest()
{
	CRepository repository;
	QVERIFY(repository.IsValid() && repository.GetTickets() != nullptr);

	const QByteArray assigneeId = CreateId();
	const QByteArray otherAssigneeId = CreateId();
	const QByteArray ticketId = repository.InsertTicket(CreateId(), {assigneeId, otherAssigneeId});
	QVERIFY(!ticketId.isEmpty());
	QVERIFY(!repository.InsertTicket(CreateId(), {}).isEmpty());

	// The database as it was before the table
	QVERIFY(repository.Execute(R"(DROP TABLE "TicketAssignees";)"));
	repository.Restart();
	QCOMPARE(repository.GetTickets()->GetElementIds().size(), 2);
	QCOMPARE(repository.SelectVisibleTickets(assigneeId), QByteArrayList({ticketId}));
	QCOMPARE(repository.SelectVisibleTickets(otherAssigneeId), QByteArrayList({ticketId}));
}


I_ADD_TEST(CTaskRepositorySqliteTest);


