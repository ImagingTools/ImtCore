// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtdeskgql/TaskHelpers.h>
#include <GeneratedFiles/imtdesksdl/SDL/1.0/CPP/ImtDesk.h>
#include <GeneratedFiles/imtdesksdl/SDL/1.0/CPP/DeskTasks.h>


// Qt includes
#include <QtCore/QDateTime>

// ImtCore includes
#include <imtauth/CollectionSelection.h>
#include <imtdeskgql/imtdeskgql.h>



namespace imtdeskgql
{


static_assert(int(imtdesk::ITask::TP_LOW) == int(imtdesk::ISupportTicket::TP_LOW)
			&& int(imtdesk::ITask::TP_MEDIUM) == int(imtdesk::ISupportTicket::TP_MEDIUM)
			&& int(imtdesk::ITask::TP_HIGH) == int(imtdesk::ISupportTicket::TP_HIGH)
			&& int(imtdesk::ITask::TP_CRITICAL) == int(imtdesk::ISupportTicket::TP_CRITICAL),
			"Tasks and tickets share the priority scale");


imtdesk::ITask::TaskStatus GetTaskStatusFromSdlType(sdl::V1_0::imtdesk::TaskStatus sdlStatus)
{
	switch (sdlStatus){
	case sdl::V1_0::imtdesk::TaskStatus::Planned:
		return imtdesk::ITask::TS_PLANNED;
	case sdl::V1_0::imtdesk::TaskStatus::InProgress:
		return imtdesk::ITask::TS_IN_PROGRESS;
	case sdl::V1_0::imtdesk::TaskStatus::OnHold:
		return imtdesk::ITask::TS_ON_HOLD;
	case sdl::V1_0::imtdesk::TaskStatus::Done:
		return imtdesk::ITask::TS_DONE;
	case sdl::V1_0::imtdesk::TaskStatus::Cancelled:
		return imtdesk::ITask::TS_CANCELLED;
	}

	return imtdesk::ITask::TS_PLANNED;
}


sdl::V1_0::imtdesk::TaskStatus GetSdlTypeFromTaskStatus(imtdesk::ITask::TaskStatus status)
{
	switch (status){
	case imtdesk::ITask::TS_PLANNED:
		return sdl::V1_0::imtdesk::TaskStatus::Planned;
	case imtdesk::ITask::TS_IN_PROGRESS:
		return sdl::V1_0::imtdesk::TaskStatus::InProgress;
	case imtdesk::ITask::TS_ON_HOLD:
		return sdl::V1_0::imtdesk::TaskStatus::OnHold;
	case imtdesk::ITask::TS_DONE:
		return sdl::V1_0::imtdesk::TaskStatus::Done;
	case imtdesk::ITask::TS_CANCELLED:
		return sdl::V1_0::imtdesk::TaskStatus::Cancelled;
	}

	return sdl::V1_0::imtdesk::TaskStatus::Planned;
}


imtdesk::ITask::TaskPriority GetTaskPriorityFromTicketPriority(imtdesk::ISupportTicket::TicketPriority priority)
{
	return static_cast<imtdesk::ITask::TaskPriority>(int(priority));
}


imtdesk::ISupportTicket::TicketPriority GetTicketPriorityFromTaskPriority(imtdesk::ITask::TaskPriority priority)
{
	return static_cast<imtdesk::ISupportTicket::TicketPriority>(int(priority));
}


bool IsTaskFinished(imtdesk::ITask::TaskStatus status)
{
	return status == imtdesk::ITask::TS_DONE || status == imtdesk::ITask::TS_CANCELLED;
}


void ApplyTaskStatus(imtdesk::ITask& task, imtdesk::ITask::TaskStatus status, const QString& nowUtc)
{
	task.SetStatus(status);

	if (!IsTaskFinished(status)){
		task.SetCompletedAt(QString());
	}
	else if (task.GetCompletedAt().isEmpty()){
		task.SetCompletedAt(nowUtc);
	}
}


bool LoadTicketTasks(
			const imtbase::IObjectCollection& taskCollection,
			const QByteArray& ticketId,
			QList<imtbase::IObjectCollection::DataPtr>& taskDataList)
{
	taskDataList.clear();

	if (ticketId.isEmpty()){
		return false;
	}

	bool isRead = false;
	const QByteArrayList taskIds = imtauth::CollectionSelection::SelectIds(
				taskCollection,
				imtauth::CollectionSelection::ColumnEquals("TicketId", ticketId),
				QByteArrayList(),
				&isRead);
	if (!isRead){
		return false;
	}

	for (const QByteArray& taskId : taskIds){
		imtbase::IObjectCollection::DataPtr dataPtr;
		if (!taskCollection.GetObjectData(taskId, dataPtr)){
			return false;
		}

		const imtdesk::ITask* taskPtr = dynamic_cast<const imtdesk::ITask*>(dataPtr.GetPtr());
		if (taskPtr == nullptr){
			return false;
		}

		// A collection that does not know the filter returns every task
		if (taskPtr->GetTicketId() == ticketId){
			taskDataList << dataPtr;
		}
	}

	return true;
}


QList<const imtdesk::ITask*> GetTasks(const QList<imtbase::IObjectCollection::DataPtr>& taskDataList)
{
	QList<const imtdesk::ITask*> retVal;
	for (const imtbase::IObjectCollection::DataPtr& dataPtr : taskDataList){
		const imtdesk::ITask* taskPtr = dynamic_cast<const imtdesk::ITask*>(dataPtr.GetPtr());
		if (taskPtr != nullptr){
			retVal << taskPtr;
		}
	}

	return retVal;
}


bool IsResolveSuggested(const imtdesk::ISupportTicket& ticket, const QList<const imtdesk::ITask*>& tasks)
{
	const imtdesk::ISupportTicket::WorkflowStatus ticketStatus = ticket.GetWorkflowStatus();
	if (ticketStatus == imtdesk::ISupportTicket::WS_RESOLVED
				|| ticketStatus == imtdesk::ISupportTicket::WS_CLOSED
				|| ticketStatus == imtdesk::ISupportTicket::WS_REJECTED){
		return false;
	}

	bool hasDoneTask = false;
	for (const imtdesk::ITask* taskPtr : tasks){
		if (!IsTaskFinished(taskPtr->GetStatus())){
			return false;
		}

		hasDoneTask = hasDoneTask || (taskPtr->GetStatus() == imtdesk::ITask::TS_DONE);
	}

	return hasDoneTask;
}


bool ApplyTasksToTicket(
			imtdesk::ISupportTicket& ticket,
			const QList<const imtdesk::ITask*>& tasks,
			const QByteArrayList& releasedAssigneeIds,
			const QString& nowUtc)
{
	QByteArrayList openTaskAssigneeIds;
	bool hasOpenTask = false;
	bool hasTaskInProgress = false;
	for (const imtdesk::ITask* taskPtr : tasks){
		if (IsTaskFinished(taskPtr->GetStatus())){
			continue;
		}

		hasOpenTask = true;
		hasTaskInProgress = hasTaskInProgress || (taskPtr->GetStatus() == imtdesk::ITask::TS_IN_PROGRESS);

		const QByteArray assigneeId = taskPtr->GetAssigneeId();
		if (!assigneeId.isEmpty() && !openTaskAssigneeIds.contains(assigneeId)){
			openTaskAssigneeIds << assigneeId;
		}
	}

	QByteArrayList assigneeIds;
	for (const QByteArray& assigneeId : ticket.GetAssigneeIds()){
		if (!releasedAssigneeIds.contains(assigneeId) || openTaskAssigneeIds.contains(assigneeId)){
			assigneeIds << assigneeId;
		}
	}

	for (const QByteArray& assigneeId : std::as_const(openTaskAssigneeIds)){
		if (!assigneeIds.contains(assigneeId)){
			assigneeIds << assigneeId;
		}
	}

	bool isChanged = false;
	if (assigneeIds != ticket.GetAssigneeIds()){
		ticket.SetAssigneeIds(assigneeIds);
		isChanged = true;
	}

	// The work moves the ticket forward only; going back and resolving stay decisions of the dispatcher
	const imtdesk::ISupportTicket::WorkflowStatus ticketStatus = ticket.GetWorkflowStatus();
	const bool isWaiting = ticketStatus == imtdesk::ISupportTicket::WS_NEW || ticketStatus == imtdesk::ISupportTicket::WS_TRIAGED;
	if (hasTaskInProgress && (isWaiting || ticketStatus == imtdesk::ISupportTicket::WS_ASSIGNED)){
		ApplyWorkflowStatus(ticket, imtdesk::ISupportTicket::WS_IN_PROGRESS, nowUtc);
		isChanged = true;
	}
	else if (hasOpenTask && isWaiting){
		ApplyWorkflowStatus(ticket, imtdesk::ISupportTicket::WS_ASSIGNED, nowUtc);
		isChanged = true;
	}

	return isChanged;
}


bool SyncTasksWithTicketAssignees(
			imtbase::IObjectCollection& taskCollection,
			const TaskCreator& createTask,
			const imtdesk::ISupportTicket& ticket,
			const QByteArray& creatorId,
			bool applySchedule,
			QString& errorMessage)
{
	const QByteArray ticketId = ticket.GetId();

	QList<imtbase::IObjectCollection::DataPtr> taskDataList;
	if (!LoadTicketTasks(taskCollection, ticketId, taskDataList)){
		errorMessage = QStringLiteral("The tasks of the ticket could not be read");

		return false;
	}

	const QString nowUtc = QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs);
	const QByteArrayList ticketAssigneeIds = ticket.GetAssigneeIds();

	QByteArrayList assigneesWithOpenTask;
	for (imtbase::IObjectCollection::DataPtr dataPtr : std::as_const(taskDataList)){
		imtdesk::ITask* taskPtr = dynamic_cast<imtdesk::ITask*>(dataPtr.GetPtr());
		if (taskPtr == nullptr || IsTaskFinished(taskPtr->GetStatus())){
			continue;
		}

		const QByteArray assigneeId = taskPtr->GetAssigneeId();
		assigneesWithOpenTask << assigneeId;

		// Only the work that has not started yet follows the ticket
		if (taskPtr->GetStatus() != imtdesk::ITask::TS_PLANNED || assigneeId.isEmpty()){
			continue;
		}

		bool isChanged = false;
		if (!ticketAssigneeIds.contains(assigneeId)){
			ApplyTaskStatus(*taskPtr, imtdesk::ITask::TS_CANCELLED, nowUtc);
			isChanged = true;
		}
		else if (applySchedule
					&& (taskPtr->GetStartDate() != ticket.GetStartDate()
						|| taskPtr->GetDueDate() != ticket.GetDueDate()
						|| taskPtr->GetPlannedEffort() != ticket.GetPlannedEffort())){
			taskPtr->SetStartDate(ticket.GetStartDate());
			taskPtr->SetDueDate(ticket.GetDueDate());
			taskPtr->SetPlannedEffort(ticket.GetPlannedEffort());
			isChanged = true;
		}

		if (isChanged && !taskCollection.SetObjectData(taskPtr->GetId(), *taskPtr)){
			errorMessage = QStringLiteral("The task '%1' could not be saved").arg(QString::fromUtf8(taskPtr->GetId()));

			return false;
		}
	}

	for (const QByteArray& assigneeId : ticketAssigneeIds){
		if (assigneeId.isEmpty() || assigneesWithOpenTask.contains(assigneeId)){
			continue;
		}

		imtdesk::ITaskUniquePtr taskPtr = createTask ? createTask() : imtdesk::ITaskUniquePtr();
		if (!taskPtr.IsValid()){
			errorMessage = QStringLiteral("A task could not be created");

			return false;
		}

		taskPtr->SetTitle(ticket.GetTitle());
		taskPtr->SetTicketId(ticketId);
		taskPtr->SetProjectId(ticket.GetProjectId());
		taskPtr->SetAssigneeId(assigneeId);
		taskPtr->SetCreatorId(creatorId);
		taskPtr->SetPriority(GetTaskPriorityFromTicketPriority(ticket.GetPriority()));
		taskPtr->SetStartDate(ticket.GetStartDate());
		taskPtr->SetDueDate(ticket.GetDueDate());
		taskPtr->SetPlannedEffort(ticket.GetPlannedEffort());
		ApplyDefaultSchedule(*taskPtr);

		if (taskCollection.InsertNewObject("Task", taskPtr->GetTitle(), QString(), taskPtr.GetPtr()).isEmpty()){
			errorMessage = QStringLiteral("The task of the assignee '%1' could not be saved").arg(QString::fromUtf8(assigneeId));

			return false;
		}

		assigneesWithOpenTask << assigneeId;
	}

	return true;
}


} // namespace imtdeskgql


