// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ACF includes
#include <iser/ISerializable.h>


namespace imtdesk
{


/**
	Interface representing a unit of internal work.

	A task has one responsible assignee, optional watchers and its own schedule.
	It may refer to the support ticket it is done for; a task without a ticket
	is internal work, for example on a project. A ticket may have several tasks.

	\ingroup imtdesk
*/
class ITask: virtual public iser::ISerializable
{
public:
	/**
		Processing state of the task.
	*/
	enum TaskStatus
	{
		TS_PLANNED,
		TS_IN_PROGRESS,
		TS_ON_HOLD,
		TS_DONE,
		TS_CANCELLED
	};
	I_DECLARE_ENUM(TaskStatus,
				TS_PLANNED,
				TS_IN_PROGRESS,
				TS_ON_HOLD,
				TS_DONE,
				TS_CANCELLED);

	/**
		Task priority; the values match ISupportTicket::TicketPriority.
	*/
	enum TaskPriority
	{
		TP_LOW,
		TP_MEDIUM,
		TP_HIGH,
		TP_CRITICAL
	};
	I_DECLARE_ENUM(TaskPriority,
				TP_LOW,
				TP_MEDIUM,
				TP_HIGH,
				TP_CRITICAL);

	virtual QByteArray GetId() const = 0;
	virtual void SetId(const QByteArray& id) = 0;

	/**
		Human-readable task number, independent of ticket numbers.
	*/
	virtual int GetNumber() const = 0;
	virtual void SetNumber(int number) = 0;

	virtual QString GetTitle() const = 0;
	virtual void SetTitle(const QString& title) = 0;

	virtual QString GetDescription() const = 0;
	virtual void SetDescription(const QString& description) = 0;

	/**
		Ticket the task is done for (empty for internal work).
	*/
	virtual QByteArray GetTicketId() const = 0;
	virtual void SetTicketId(const QByteArray& ticketId) = 0;

	/**
		Project the task belongs to (empty if none).
	*/
	virtual QByteArray GetProjectId() const = 0;
	virtual void SetProjectId(const QByteArray& projectId) = 0;

	/**
		The one user responsible for the task (empty while unassigned).
	*/
	virtual QByteArray GetAssigneeId() const = 0;
	virtual void SetAssigneeId(const QByteArray& assigneeId) = 0;

	/**
		Users who follow the task without being responsible for it.
	*/
	virtual QByteArrayList GetWatcherIds() const = 0;
	virtual void SetWatcherIds(const QByteArrayList& watcherIds) = 0;

	/**
		User who created the task.
	*/
	virtual QByteArray GetCreatorId() const = 0;
	virtual void SetCreatorId(const QByteArray& creatorId) = 0;

	virtual TaskStatus GetStatus() const = 0;
	virtual void SetStatus(TaskStatus status) = 0;

	virtual TaskPriority GetPriority() const = 0;
	virtual void SetPriority(TaskPriority priority) = 0;

	/**
		ISO 8601 planned start / due timestamps (empty if not scheduled).
	*/
	virtual QString GetStartDate() const = 0;
	virtual void SetStartDate(const QString& startDate) = 0;
	virtual QString GetDueDate() const = 0;
	virtual void SetDueDate(const QString& dueDate) = 0;

	/**
		Planned effort in minutes.
	*/
	virtual int GetPlannedEffort() const = 0;
	virtual void SetPlannedEffort(int minutes) = 0;

	/**
		ISO 8601 timestamps; CompletedAt is empty unless the task is done or cancelled.
	*/
	virtual QString GetCreatedAt() const = 0;
	virtual void SetCreatedAt(const QString& createdAt) = 0;
	virtual QString GetUpdatedAt() const = 0;
	virtual void SetUpdatedAt(const QString& updatedAt) = 0;
	virtual QString GetCompletedAt() const = 0;
	virtual void SetCompletedAt(const QString& completedAt) = 0;
};

typedef istd::TUniqueInterfacePtr<ITask> ITaskUniquePtr;


} // namespace imtdesk


