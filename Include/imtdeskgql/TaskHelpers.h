// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// STL includes
#include <functional>

// ImtCore includes
#include <imtbase/IObjectCollection.h>
#include <imtdesk/ISupportTicket.h>
#include <imtdesk/ITask.h>

// Generated includes
#include <GeneratedFiles/imtdesksdl/SDL/1.0/CPP/DeskTasks_fwd.h>


/**
\file TaskHelpers.h
\brief Tasks and their tickets: conversions to the SDL types and the rules that keep a ticket in step with its tasks.

A ticket is the request of a customer, a task is the internal work done for it. Until the assignees and the schedule
are removed from the ticket, the ticket mirrors its tasks:
- the responsible users of the open tasks are assignees of the ticket, so the existing visibility and notifications
  of tickets reach them;
- the work on a task moves a new ticket to Assigned and InProgress;
- a ticket is never resolved by its tasks: when all of them are finished, resolving is only suggested.
Clients that still assign tickets (AssignTicket, the ticket editor) get tasks through SyncTasksWithTicketAssignees.
*/
namespace imtdeskgql
{


typedef std::function<imtdesk::ITaskUniquePtr()> TaskCreator;


imtdesk::ITask::TaskStatus GetTaskStatusFromSdlType(sdl::V1_0::imtdesk::TaskStatus sdlStatus);
sdl::V1_0::imtdesk::TaskStatus GetSdlTypeFromTaskStatus(imtdesk::ITask::TaskStatus status);

/**
	Tasks and tickets share the priority scale.
*/
imtdesk::ITask::TaskPriority GetTaskPriorityFromTicketPriority(imtdesk::ISupportTicket::TicketPriority priority);
imtdesk::ISupportTicket::TicketPriority GetTicketPriorityFromTaskPriority(imtdesk::ITask::TaskPriority priority);

/**
	A finished task (done or cancelled) is no longer work of its assignee.
*/
bool IsTaskFinished(imtdesk::ITask::TaskStatus status);

/**
	Sets the status of the task and keeps its completion time consistent with it.
*/
void ApplyTaskStatus(imtdesk::ITask& task, imtdesk::ITask::TaskStatus status, const QString& nowUtc);

/**
	Reads the tasks of a ticket. False if the selection or one of the tasks could not be read: the tasks are then
	incomplete, and nothing may be decided on them.
*/
bool LoadTicketTasks(
			const imtbase::IObjectCollection& taskCollection,
			const QByteArray& ticketId,
			QList<imtbase::IObjectCollection::DataPtr>& taskDataList);

/**
	The tasks of a loaded list.
*/
QList<const imtdesk::ITask*> GetTasks(const QList<imtbase::IObjectCollection::DataPtr>& taskDataList);

/**
	True if every task of the ticket is finished, at least one is done and the ticket is not resolved or closed yet.
*/
bool IsResolveSuggested(const imtdesk::ISupportTicket& ticket, const QList<const imtdesk::ITask*>& tasks);

/**
	Makes the ticket follow its tasks: the responsible users of the open tasks become assignees of the ticket, the
	users in \a releasedAssigneeIds (whose task was given to another user or cancelled) stop being assignees unless
	they still have an open task of the ticket, and the work on the tasks moves the workflow status forward.
	Users assigned to the ticket without a task are kept. Returns true if the ticket changed.
*/
bool ApplyTasksToTicket(
			imtdesk::ISupportTicket& ticket,
			const QList<const imtdesk::ITask*>& tasks,
			const QByteArrayList& releasedAssigneeIds,
			const QString& nowUtc);

/**
	Makes the open tasks of a saved ticket follow its assignees, for the clients that still assign tickets:
	an assignee without an open task gets a planned task with the schedule of the ticket, a planned task whose
	assignee is no longer assigned is cancelled (a started task is kept). With \a applySchedule the planned tasks
	of the assignees also take the schedule of the ticket. False with \a errorMessage if the tasks could not be
	read or saved; the tasks that were saved before stay.
*/
bool SyncTasksWithTicketAssignees(
			imtbase::IObjectCollection& taskCollection,
			const TaskCreator& createTask,
			const imtdesk::ISupportTicket& ticket,
			const QByteArray& creatorId,
			bool applySchedule,
			QString& errorMessage);


} // namespace imtdeskgql


