// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtdeskgql/CTaskControllerComp.h>
#include <GeneratedFiles/imtdesksdl/SDL/1.0/CPP/ImtDesk.h>
#include <GeneratedFiles/imtdesksdl/SDL/1.0/CPP/DeskTasks.h>


// STL includes
#include <algorithm>

// Qt includes
#include <QtCore/QDateTime>
#include <QtCore/QUuid>

// ACF includes
#include <istd/TDelPtr.h>
#include <iprm/CParamsSet.h>

// ImtCore includes
#include <imtauth/CUserGroupFilter.h>
#include <imtauth/imtauth.h>
#include <imtbase/IObjectCollectionIterator.h>
#include <imtbase/imtbase.h>
#include <imtdeskgql/TaskHelpers.h>
#include <imtdeskgql/TicketPermissions.h>
#include <imtdeskgql/imtdeskgql.h>
#include <imtgql/IGqlContext.h>



namespace imtdeskgql
{


namespace
{


QString NowUtc()
{
	return QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs);
}


/**
	Normalized ISO 8601 date of a client value: empty clears the date, an invalid value is refused.
*/
bool NormalizeDate(const QString& value, QString& normalizedValue)
{
	if (value.isEmpty()){
		normalizedValue.clear();

		return true;
	}

	const QDateTime dateTime = QDateTime::fromString(value, Qt::ISODateWithMs);
	if (!dateTime.isValid()){
		return false;
	}

	normalizedValue = dateTime.toUTC().toString(Qt::ISODateWithMs);

	return true;
}


/**
	True if the start or the due date of the task falls into the range; a task without dates is in no range.
*/
bool IsTaskInRange(const imtdesk::ITask& task, const QDateTime& rangeFrom, const QDateTime& rangeTo)
{
	QDateTime startDate = QDateTime::fromString(task.GetStartDate(), Qt::ISODateWithMs);
	QDateTime dueDate = QDateTime::fromString(task.GetDueDate(), Qt::ISODateWithMs);
	if (!startDate.isValid() && !dueDate.isValid()){
		return false;
	}

	if (!startDate.isValid()){
		startDate = dueDate;
	}

	if (!dueDate.isValid()){
		dueDate = startDate;
	}

	return !((rangeTo.isValid() && startDate > rangeTo) || (rangeFrom.isValid() && dueDate < rangeFrom));
}


void SortByDueDate(QList<sdl::V1_0::imtdesk::CTaskItemData>& items)
{
	std::sort(items.begin(), items.end(), [](const sdl::V1_0::imtdesk::CTaskItemData& left, const sdl::V1_0::imtdesk::CTaskItemData& right){
		const QString leftDue = left.dueDate ? *left.dueDate : QString();
		const QString rightDue = right.dueDate ? *right.dueDate : QString();

		// Tasks without a due date go last
		if (leftDue.isEmpty() != rightDue.isEmpty()){
			return !leftDue.isEmpty();
		}

		return leftDue < rightDue;
	});
}


} // namespace


// protected methods

// reimplemented (sdl::V1_0::imtdesk::CDeskTasksGqlHandlerCompBase)

sdl::V1_0::imtdesk::CTaskData CTaskControllerComp::OnGetTask(
			const sdl::V1_0::imtdesk::CGetTaskGqlRequest& getTaskRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	sdl::V1_0::imtdesk::CTaskData response;

	if (GetRequestUserId(gqlRequest).isEmpty()){
		errorMessage = QStringLiteral("Permission denied: the caller is not a user of this server");
		return response;
	}

	const sdl::V1_0::imtdesk::GetTaskRequestArguments arguments = getTaskRequest.GetRequestedArguments();
	const QByteArray taskId = (arguments.input && arguments.input->id) ? *arguments.input->id : QByteArray();

	imtbase::IObjectCollection::DataPtr dataPtr;
	const imtdesk::ITask* taskPtr = nullptr;
	if (imtbase::isValidUuid(taskId) && m_taskCollectionCompPtr->GetObjectData(taskId, dataPtr)){
		taskPtr = dynamic_cast<const imtdesk::ITask*>(dataPtr.GetPtr());
	}

	// An unknown task and a task of others look the same to the caller
	if (taskPtr == nullptr || !CanViewTask(gqlRequest.GetRequestContext(), *taskPtr)){
		errorMessage = QStringLiteral("Task not found");
		return response;
	}

	response.id = taskPtr->GetId();
	response.number = taskPtr->GetNumber();
	response.title = taskPtr->GetTitle();
	response.description = taskPtr->GetDescription();
	response.ticketId = taskPtr->GetTicketId();
	response.projectId = taskPtr->GetProjectId();
	response.creatorId = taskPtr->GetCreatorId();
	response.status = GetSdlTypeFromTaskStatus(taskPtr->GetStatus());
	response.priority = GetSdlTypeFromPriorityType(GetTicketPriorityFromTaskPriority(taskPtr->GetPriority()));
	response.startDate = taskPtr->GetStartDate();
	response.dueDate = taskPtr->GetDueDate();
	response.plannedEffort = taskPtr->GetPlannedEffort();
	response.createdAt = taskPtr->GetCreatedAt();
	response.updatedAt = taskPtr->GetUpdatedAt();
	response.completedAt = taskPtr->GetCompletedAt();

	if (!taskPtr->GetAssigneeId().isEmpty()){
		sdl::V1_0::imtdesk::CAssigneeData assignee;
		assignee.id = taskPtr->GetAssigneeId();
		assignee.name = GetUserName(taskPtr->GetAssigneeId());
		response.assignee = assignee;
	}

	QList<sdl::V1_0::imtdesk::CAssigneeData> watchers;
	for (const QByteArray& watcherId : taskPtr->GetWatcherIds()){
		sdl::V1_0::imtdesk::CAssigneeData watcher;
		watcher.id = watcherId;
		watcher.name = GetUserName(watcherId);
		watchers << watcher;
	}
	response.watchers.Emplace().FromList(watchers);

	return response;
}


sdl::V1_0::imtdesk::CMyTasksPayload CTaskControllerComp::OnMyTasks(
			const sdl::V1_0::imtdesk::CMyTasksGqlRequest& myTasksRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	sdl::V1_0::imtdesk::CMyTasksPayload response;

	const QByteArray userId = GetRequestUserId(gqlRequest);
	if (userId.isEmpty()){
		errorMessage = QStringLiteral("Permission denied: the caller is not a user of this server");
		return response;
	}

	const sdl::V1_0::imtdesk::MyTasksRequestArguments arguments = myTasksRequest.GetRequestedArguments();
	QDateTime rangeFrom;
	QDateTime rangeTo;
	bool includeClosed = false;
	bool includeWatched = false;
	if (arguments.input){
		if (arguments.input->from){
			rangeFrom = QDateTime::fromString(*arguments.input->from, Qt::ISODateWithMs);
		}
		if (arguments.input->to){
			rangeTo = QDateTime::fromString(*arguments.input->to, Qt::ISODateWithMs);
		}
		if (arguments.input->includeClosed){
			includeClosed = *arguments.input->includeClosed;
		}
		if (arguments.input->includeWatched){
			includeWatched = *arguments.input->includeWatched;
		}
	}
	const bool hasRange = rangeFrom.isValid() || rangeTo.isValid();

	// The visibility filter selects the tasks of the user by indexed columns: responsible, created or watched
	istd::TDelPtr<imtauth::CUserGroupFilter> groupFilterPtr(new imtauth::CUserGroupFilter());
	groupFilterPtr->SetUserId(userId);
	iprm::CParamsSet filterParams;
	filterParams.SetEditableParameter("GroupFilter", groupFilterPtr.PopPtr(), true);

	istd::TDelPtr<imtbase::IObjectCollectionIterator> iteratorPtr(
				m_taskCollectionCompPtr->CreateObjectCollectionIterator(QByteArray(), 0, -1, &filterParams));
	if (!iteratorPtr.IsValid()){
		errorMessage = QStringLiteral("The tasks could not be read");
		return response;
	}

	QList<sdl::V1_0::imtdesk::CTaskItemData> items;
	while (iteratorPtr->Next()){
		imtbase::IObjectCollection::DataPtr dataPtr;
		const imtdesk::ITask* taskPtr = nullptr;
		if (iteratorPtr->GetObjectData(dataPtr)){
			taskPtr = dynamic_cast<const imtdesk::ITask*>(dataPtr.GetPtr());
		}

		if (taskPtr == nullptr){
			errorMessage = QStringLiteral("The tasks could not be read");
			return sdl::V1_0::imtdesk::CMyTasksPayload();
		}

		// A collection that does not know the filter returns every task
		const bool isResponsible = taskPtr->GetAssigneeId() == userId;
		const bool isWatching = includeWatched && taskPtr->GetWatcherIds().contains(userId);
		if (!isResponsible && !isWatching){
			continue;
		}

		if (!includeClosed && IsTaskFinished(taskPtr->GetStatus())){
			continue;
		}

		if (hasRange && !IsTaskInRange(*taskPtr, rangeFrom, rangeTo)){
			continue;
		}

		items << CreateTaskItem(*taskPtr);
	}

	SortByDueDate(items);
	response.items.Emplace().FromList(items);

	return response;
}


sdl::V1_0::imtdesk::CTicketTasksPayload CTaskControllerComp::OnTicketTasks(
			const sdl::V1_0::imtdesk::CTicketTasksGqlRequest& ticketTasksRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	sdl::V1_0::imtdesk::CTicketTasksPayload response;

	if (GetRequestUserId(gqlRequest).isEmpty()){
		errorMessage = QStringLiteral("Permission denied: the caller is not a user of this server");
		return response;
	}

	const sdl::V1_0::imtdesk::TicketTasksRequestArguments arguments = ticketTasksRequest.GetRequestedArguments();
	const QByteArray ticketId = (arguments.input && arguments.input->ticketId) ? *arguments.input->ticketId : QByteArray();

	imtbase::IObjectCollection::DataPtr ticketDataPtr;
	const imtdesk::ISupportTicket* ticketPtr = nullptr;
	if (imtbase::isValidUuid(ticketId) && m_ticketCollectionCompPtr->GetObjectData(ticketId, ticketDataPtr)){
		ticketPtr = dynamic_cast<const imtdesk::ISupportTicket*>(ticketDataPtr.GetPtr());
	}

	const imtgql::IGqlContext* contextPtr = gqlRequest.GetRequestContext();
	if (ticketPtr == nullptr || !HasTicketVisibility(
				contextPtr,
				ticketPtr,
				m_userCollectionCompPtr.GetPtr(),
				m_userGroupInfoProviderCompPtr.GetPtr(),
				GetViewAllPermissionId())){
		errorMessage = QStringLiteral("Ticket not found");
		return response;
	}

	QList<imtbase::IObjectCollection::DataPtr> taskDataList;
	if (!LoadTicketTasks(*m_taskCollectionCompPtr, ticketId, taskDataList)){
		errorMessage = QStringLiteral("The tasks of the ticket could not be read");
		return response;
	}

	// Who may see the ticket sees its work
	const QList<const imtdesk::ITask*> tasks = GetTasks(taskDataList);
	QList<sdl::V1_0::imtdesk::CTaskItemData> items;
	for (const imtdesk::ITask* taskPtr : tasks){
		items << CreateTaskItem(*taskPtr);
	}

	SortByDueDate(items);
	response.items.Emplace().FromList(items);
	response.resolveSuggested = IsResolveSuggested(*ticketPtr, tasks);

	return response;
}


sdl::V1_0::imtdesk::CCreateTaskPayload CTaskControllerComp::OnCreateTask(
			const sdl::V1_0::imtdesk::CCreateTaskGqlRequest& createTaskRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	sdl::V1_0::imtdesk::CCreateTaskPayload response;

	const QByteArray userId = GetRequestUserId(gqlRequest);
	if (userId.isEmpty()){
		errorMessage = QStringLiteral("Permission denied: the caller is not a user of this server");
		return response;
	}

	const sdl::V1_0::imtdesk::CreateTaskRequestArguments arguments = createTaskRequest.GetRequestedArguments();
	if (!arguments.input){
		errorMessage = QStringLiteral("The task is not given");
		return response;
	}

	const sdl::V1_0::imtdesk::CCreateTaskInput& input = *arguments.input;
	const imtgql::IGqlContext* contextPtr = gqlRequest.GetRequestContext();
	const bool isDispatcher = IsDispatcher(contextPtr);

	imtdesk::ITaskUniquePtr taskPtr = m_taskFactCompPtr.CreateInstance();
	if (!taskPtr.IsValid()){
		errorMessage = QStringLiteral("A task could not be created");
		return response;
	}

	taskPtr->SetCreatorId(userId);
	taskPtr->SetAssigneeId(input.assigneeId ? *input.assigneeId : QByteArray());

	// A task for a ticket takes what the ticket is about
	const QByteArray ticketId = input.ticketId ? *input.ticketId : QByteArray();
	if (!ticketId.isEmpty()){
		imtbase::IObjectCollection::DataPtr ticketDataPtr;
		const imtdesk::ISupportTicket* ticketPtr = nullptr;
		if (imtbase::isValidUuid(ticketId) && m_ticketCollectionCompPtr->GetObjectData(ticketId, ticketDataPtr)){
			ticketPtr = dynamic_cast<const imtdesk::ISupportTicket*>(ticketDataPtr.GetPtr());
		}

		if (ticketPtr == nullptr){
			errorMessage = QStringLiteral("Ticket not found");
			return response;
		}

		if (!isDispatcher && !CanEditTicket(contextPtr, ticketPtr)){
			errorMessage = QStringLiteral("Permission denied: you cannot plan the work on this ticket");
			return response;
		}

		taskPtr->SetTicketId(ticketId);
		taskPtr->SetTitle(ticketPtr->GetTitle());
		taskPtr->SetProjectId(ticketPtr->GetProjectId());
		taskPtr->SetPriority(GetTaskPriorityFromTicketPriority(ticketPtr->GetPriority()));
	}

	// Others get their work from a dispatcher only
	if (!isDispatcher && !taskPtr->GetAssigneeId().isEmpty() && taskPtr->GetAssigneeId() != userId){
		errorMessage = QStringLiteral("Permission denied: you are not allowed to give tasks to other users");
		return response;
	}

	if (input.title && !input.title->isEmpty()){
		taskPtr->SetTitle(*input.title);
	}

	if (taskPtr->GetTitle().isEmpty()){
		errorMessage = QStringLiteral("The task has no title");
		return response;
	}

	if (input.description){
		taskPtr->SetDescription(*input.description);
	}

	if (input.projectId && !input.projectId->isEmpty()){
		taskPtr->SetProjectId(*input.projectId);
	}

	if (input.priority){
		taskPtr->SetPriority(GetTaskPriorityFromTicketPriority(GetPriorityTypeFromSdlType(*input.priority)));
	}

	if (input.watcherIds){
		taskPtr->SetWatcherIds(input.watcherIds->ToList());
	}

	QString startDate;
	QString dueDate;
	if ((input.startDate && !NormalizeDate(*input.startDate, startDate)) || (input.dueDate && !NormalizeDate(*input.dueDate, dueDate))){
		errorMessage = QStringLiteral("The start or due date is not a valid date");
		return response;
	}

	const int plannedEffort = input.plannedEffort ? qMax(0, int(*input.plannedEffort)) : 0;
	if ((!startDate.isEmpty() || !dueDate.isEmpty() || plannedEffort > 0) && !CanScheduleTickets(contextPtr, GetSchedulePermissionId())){
		errorMessage = QStringLiteral("Permission denied: you are not allowed to set the schedule of tasks");
		return response;
	}

	taskPtr->SetStartDate(startDate);
	taskPtr->SetDueDate(dueDate);
	taskPtr->SetPlannedEffort(plannedEffort);

	// Not given by the client: the task starts now and is due in a day (no schedule permission needed for that)
	imtdeskgql::ApplyDefaultSchedule(*taskPtr);

	QByteArrayList users = taskPtr->GetWatcherIds();
	if (!taskPtr->GetAssigneeId().isEmpty()){
		users << taskPtr->GetAssigneeId();
	}

	if (!AreUsersKnown(users, errorMessage)){
		return response;
	}

	const QByteArray taskId = QUuid::createUuid().toString(QUuid::WithoutBraces).toUtf8();
	taskPtr->SetId(taskId);

	bool resolveSuggested = false;
	if (!ticketId.isEmpty() && !UpdateTicketOfTask(*taskPtr, QByteArrayList(), resolveSuggested, errorMessage)){
		return response;
	}

	if (m_taskCollectionCompPtr->InsertNewObject("Task", taskPtr->GetTitle(), QString(), taskPtr.GetPtr(), taskId).isEmpty()){
		errorMessage = QStringLiteral("The task could not be saved");
		return response;
	}

	response.id = taskId;

	imtbase::IObjectCollection::DataPtr savedDataPtr;
	if (m_taskCollectionCompPtr->GetObjectData(taskId, savedDataPtr)){
		const imtdesk::ITask* savedTaskPtr = dynamic_cast<const imtdesk::ITask*>(savedDataPtr.GetPtr());
		if (savedTaskPtr != nullptr){
			response.number = savedTaskPtr->GetNumber();
		}
	}

	return response;
}


sdl::V1_0::imtdesk::CUpdateTaskPayload CTaskControllerComp::OnUpdateTask(
			const sdl::V1_0::imtdesk::CUpdateTaskGqlRequest& updateTaskRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	sdl::V1_0::imtdesk::CUpdateTaskPayload response;
	response.success = false;

	const QByteArray userId = GetRequestUserId(gqlRequest);
	if (userId.isEmpty()){
		errorMessage = QStringLiteral("Permission denied: the caller is not a user of this server");
		return response;
	}

	const sdl::V1_0::imtdesk::UpdateTaskRequestArguments arguments = updateTaskRequest.GetRequestedArguments();
	if (!arguments.input || !arguments.input->id){
		errorMessage = QStringLiteral("The task is not given");
		return response;
	}

	const sdl::V1_0::imtdesk::CUpdateTaskInput& input = *arguments.input;
	const QByteArray taskId = *input.id;
	const imtgql::IGqlContext* contextPtr = gqlRequest.GetRequestContext();

	imtbase::IObjectCollection::DataPtr dataPtr;
	imtdesk::ITask* storedTaskPtr = nullptr;
	if (imtbase::isValidUuid(taskId) && m_taskCollectionCompPtr->GetObjectData(taskId, dataPtr)){
		storedTaskPtr = dynamic_cast<imtdesk::ITask*>(dataPtr.GetPtr());
	}

	if (storedTaskPtr == nullptr || !CanViewTask(contextPtr, *storedTaskPtr)){
		errorMessage = QStringLiteral("Task not found");
		return response;
	}

	if (!CanEditTask(contextPtr, *storedTaskPtr)){
		errorMessage = QStringLiteral("Permission denied: you cannot change this task");
		return response;
	}

	// The change is made on a copy: the stored task stays as it is until the ticket follows it
	istd::IChangeableUniquePtr copyPtr = storedTaskPtr->CloneMe();
	imtdesk::ITask* taskPtr = dynamic_cast<imtdesk::ITask*>(copyPtr.GetPtr());
	if (taskPtr == nullptr){
		errorMessage = QStringLiteral("The task could not be changed");
		return response;
	}

	const QByteArray previousAssigneeId = storedTaskPtr->GetAssigneeId();
	if (input.assigneeId && *input.assigneeId != previousAssigneeId){
		// Taking a task or giving it back is the own decision; giving it to another user is dispatching
		const QByteArray newAssigneeId = *input.assigneeId;
		const bool concernsOthers = (!newAssigneeId.isEmpty() && newAssigneeId != userId)
					|| (!previousAssigneeId.isEmpty() && previousAssigneeId != userId);
		if (concernsOthers && !IsDispatcher(contextPtr)){
			errorMessage = QStringLiteral("Permission denied: you are not allowed to give tasks to other users");
			return response;
		}

		taskPtr->SetAssigneeId(newAssigneeId);
	}

	QString startDate = taskPtr->GetStartDate();
	QString dueDate = taskPtr->GetDueDate();
	if ((input.startDate && !NormalizeDate(*input.startDate, startDate)) || (input.dueDate && !NormalizeDate(*input.dueDate, dueDate))){
		errorMessage = QStringLiteral("The start or due date is not a valid date");
		return response;
	}

	const int plannedEffort = input.plannedEffort ? qMax(0, int(*input.plannedEffort)) : taskPtr->GetPlannedEffort();
	const bool scheduleChanged = startDate != taskPtr->GetStartDate()
				|| dueDate != taskPtr->GetDueDate()
				|| plannedEffort != taskPtr->GetPlannedEffort();
	if (scheduleChanged && !CanScheduleTickets(contextPtr, GetSchedulePermissionId())){
		errorMessage = QStringLiteral("Permission denied: you are not allowed to set the schedule of tasks");
		return response;
	}

	taskPtr->SetStartDate(startDate);
	taskPtr->SetDueDate(dueDate);
	taskPtr->SetPlannedEffort(plannedEffort);

	if (input.title){
		if (input.title->isEmpty()){
			errorMessage = QStringLiteral("The task has no title");
			return response;
		}

		taskPtr->SetTitle(*input.title);
	}

	if (input.description){
		taskPtr->SetDescription(*input.description);
	}

	if (input.projectId){
		taskPtr->SetProjectId(*input.projectId);
	}

	if (input.priority){
		taskPtr->SetPriority(GetTaskPriorityFromTicketPriority(GetPriorityTypeFromSdlType(*input.priority)));
	}

	if (input.watcherIds){
		taskPtr->SetWatcherIds(input.watcherIds->ToList());
	}

	if (input.status){
		ApplyTaskStatus(*taskPtr, GetTaskStatusFromSdlType(*input.status), NowUtc());
	}

	QByteArrayList users = taskPtr->GetWatcherIds();
	if (!taskPtr->GetAssigneeId().isEmpty()){
		users << taskPtr->GetAssigneeId();
	}

	if (!AreUsersKnown(users, errorMessage)){
		return response;
	}

	// The previous assignee is released when the task goes to another user or is finished
	QByteArrayList releasedAssigneeIds;
	if (!previousAssigneeId.isEmpty()
				&& (taskPtr->GetAssigneeId() != previousAssigneeId || IsTaskFinished(taskPtr->GetStatus()))){
		releasedAssigneeIds << previousAssigneeId;
	}

	bool resolveSuggested = false;
	if (!taskPtr->GetTicketId().isEmpty() && !UpdateTicketOfTask(*taskPtr, releasedAssigneeIds, resolveSuggested, errorMessage)){
		return response;
	}

	if (!m_taskCollectionCompPtr->SetObjectData(taskId, *taskPtr)){
		errorMessage = QStringLiteral("The task could not be saved");
		return response;
	}

	response.success = true;
	response.resolveSuggested = resolveSuggested;

	return response;
}


// private methods

QByteArray CTaskControllerComp::GetRequestUserId(const ::imtgql::CGqlRequest& gqlRequest)
{
	const imtgql::IGqlContext* contextPtr = gqlRequest.GetRequestContext();
	if (contextPtr == nullptr || !GetActingServerProductId(contextPtr).isEmpty()){
		return QByteArray();
	}

	return contextPtr->GetUserId();
}


bool CTaskControllerComp::IsDispatcher(const imtgql::IGqlContext* contextPtr) const
{
	if (IsCurrentUserAdmin(contextPtr)){
		return true;
	}

	const QByteArray assignPermissionId = m_assignPermissionIdAttrPtr.IsValid() ? *m_assignPermissionIdAttrPtr : QByteArray();
	if (assignPermissionId.isEmpty() || contextPtr == nullptr || contextPtr->GetUserInfo() == nullptr){
		return false;
	}

	return imtauth::HasPermission(imtservergql::GetUserPermissions(*contextPtr), assignPermissionId);
}


bool CTaskControllerComp::CanViewAllTasks(const imtgql::IGqlContext* contextPtr) const
{
	return IsDispatcher(contextPtr) || CanViewAllTickets(contextPtr, GetViewAllPermissionId());
}


bool CTaskControllerComp::CanViewTask(const imtgql::IGqlContext* contextPtr, const imtdesk::ITask& task) const
{
	if (CanViewAllTasks(contextPtr)){
		return true;
	}

	const QByteArray userId = (contextPtr != nullptr) ? contextPtr->GetUserId() : QByteArray();

	return !userId.isEmpty()
				&& (task.GetAssigneeId() == userId || task.GetCreatorId() == userId || task.GetWatcherIds().contains(userId));
}


bool CTaskControllerComp::CanEditTask(const imtgql::IGqlContext* contextPtr, const imtdesk::ITask& task) const
{
	if (IsDispatcher(contextPtr)){
		return true;
	}

	const QByteArray userId = (contextPtr != nullptr) ? contextPtr->GetUserId() : QByteArray();

	return !userId.isEmpty() && (task.GetAssigneeId() == userId || task.GetCreatorId() == userId);
}


bool CTaskControllerComp::AreUsersKnown(const QByteArrayList& userIds, QString& errorMessage) const
{
	for (const QByteArray& userId : userIds){
		imtbase::IObjectCollection::DataPtr userDataPtr;
		if (!imtbase::isValidUuid(userId) || !m_userCollectionCompPtr->GetObjectData(userId, userDataPtr)){
			errorMessage = QStringLiteral("Unknown user '%1'").arg(QString::fromUtf8(userId));

			return false;
		}
	}

	return true;
}


bool CTaskControllerComp::UpdateTicketOfTask(
			const imtdesk::ITask& changedTask,
			const QByteArrayList& releasedAssigneeIds,
			bool& resolveSuggested,
			QString& errorMessage) const
{
	resolveSuggested = false;

	const QByteArray ticketId = changedTask.GetTicketId();

	imtbase::IObjectCollection::DataPtr ticketDataPtr;
	imtdesk::ISupportTicket* ticketPtr = nullptr;
	if (m_ticketCollectionCompPtr->GetObjectData(ticketId, ticketDataPtr)){
		ticketPtr = dynamic_cast<imtdesk::ISupportTicket*>(ticketDataPtr.GetPtr());
	}

	if (ticketPtr == nullptr){
		errorMessage = QStringLiteral("The ticket of the task could not be read");
		return false;
	}

	QList<imtbase::IObjectCollection::DataPtr> taskDataList;
	if (!LoadTicketTasks(*m_taskCollectionCompPtr, ticketId, taskDataList)){
		errorMessage = QStringLiteral("The tasks of the ticket could not be read");
		return false;
	}

	QList<const imtdesk::ITask*> tasks;
	for (const imtdesk::ITask* taskPtr : GetTasks(taskDataList)){
		if (taskPtr->GetId() != changedTask.GetId()){
			tasks << taskPtr;
		}
	}
	tasks << &changedTask;

	if (ApplyTasksToTicket(*ticketPtr, tasks, releasedAssigneeIds, NowUtc())
				&& !m_ticketCollectionCompPtr->SetObjectData(ticketId, *ticketPtr)){
		errorMessage = QStringLiteral("The ticket of the task could not be updated");
		return false;
	}

	resolveSuggested = IsResolveSuggested(*ticketPtr, tasks);

	return true;
}


sdl::V1_0::imtdesk::CTaskItemData CTaskControllerComp::CreateTaskItem(const imtdesk::ITask& task) const
{
	sdl::V1_0::imtdesk::CTaskItemData item;
	item.id = task.GetId();
	item.typeId = QByteArrayLiteral("Task");
	item.number = task.GetNumber();
	item.title = task.GetTitle();
	item.ticketId = task.GetTicketId();
	item.projectId = task.GetProjectId();
	item.assigneeId = task.GetAssigneeId();
	item.assignee = GetUserName(task.GetAssigneeId());
	item.status = GetSdlTypeFromTaskStatus(task.GetStatus());
	item.priority = GetSdlTypeFromPriorityType(GetTicketPriorityFromTaskPriority(task.GetPriority()));
	item.startDate = task.GetStartDate();
	item.dueDate = task.GetDueDate();
	item.plannedEffort = task.GetPlannedEffort();

	return item;
}


QString CTaskControllerComp::GetUserName(const QByteArray& userId) const
{
	return userId.isEmpty() ? QString() : imtauth::GetUserName(*m_userCollectionCompPtr, userId);
}


QByteArray CTaskControllerComp::GetViewAllPermissionId() const
{
	return m_viewAllPermissionIdAttrPtr.IsValid() ? *m_viewAllPermissionIdAttrPtr : QByteArray();
}


QByteArray CTaskControllerComp::GetSchedulePermissionId() const
{
	return m_schedulePermissionIdAttrPtr.IsValid() ? *m_schedulePermissionIdAttrPtr : QByteArray();
}


} // namespace imtdeskgql


