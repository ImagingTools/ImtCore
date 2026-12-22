// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ImtCore includes
#include <imtbase/IObjectCollection.h>
#include <imtauth/IUserGroupInfoProvider.h>
#include <imtdesk/ISupportTicket.h>
#include <imtdesk/ITask.h>

// Generated includes
#include <GeneratedFiles/imtdesksdl/SDL/1.0/CPP/DeskTasks_fwd.h>


namespace imtdeskgql
{


/**
	GraphQL handler of the tasks: a task, the tasks of the current user and of a ticket, creation and change.

	Tasks are internal work: the server of a product never gets them. A dispatcher (administrator or holder of
	AssignPermissionId) creates and changes every task. Other users create tasks for themselves (for a ticket they
	may edit) and change the tasks they are responsible for or created; the schedule needs SchedulePermissionId,
	if given. A change of a task updates its ticket (see TaskHelpers.h).
*/
class CTaskControllerComp: public sdl::V1_0::imtdesk::CDeskTasksGqlHandlerCompBase
{
public:
	typedef sdl::V1_0::imtdesk::CDeskTasksGqlHandlerCompBase BaseClass;

	I_BEGIN_COMPONENT(CTaskControllerComp);
		I_ASSIGN(m_taskCollectionCompPtr, "TaskCollection", "Collection of tasks", true, "TaskCollection");
		I_ASSIGN(m_taskFactCompPtr, "TaskFactory", "Factory of new tasks", true, "TaskFactory");
		I_ASSIGN(m_ticketCollectionCompPtr, "TicketCollection", "Collection of tickets", true, "TicketCollection");
		I_ASSIGN(m_userCollectionCompPtr, "UserCollection", "Collection of users", true, "UserCollection");
		I_ASSIGN(m_userGroupInfoProviderCompPtr, "UserGroupInfoProvider", "User group info provider for the visibility of tickets", false, "UserGroupInfoProvider");
		I_ASSIGN(m_viewAllPermissionIdAttrPtr, "ViewAllPermissionId", "Permission allowing to see all tasks and tickets; empty - administrators only", false, "");
		I_ASSIGN(m_assignPermissionIdAttrPtr, "AssignPermissionId", "Permission allowing to create and change the tasks of other users; empty - administrators only", false, "");
		I_ASSIGN(m_schedulePermissionIdAttrPtr, "SchedulePermissionId", "Permission allowing to set the start date, the due date and the planned effort of tasks; empty - no separate permission", false, "");
	I_END_COMPONENT;

protected:
	// reimplemented (sdl::V1_0::imtdesk::CDeskTasksGqlHandlerCompBase)
	virtual sdl::V1_0::imtdesk::CTaskData OnGetTask(
				const sdl::V1_0::imtdesk::CGetTaskGqlRequest& getTaskRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtdesk::CMyTasksPayload OnMyTasks(
				const sdl::V1_0::imtdesk::CMyTasksGqlRequest& myTasksRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtdesk::CTicketTasksPayload OnTicketTasks(
				const sdl::V1_0::imtdesk::CTicketTasksGqlRequest& ticketTasksRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtdesk::CCreateTaskPayload OnCreateTask(
				const sdl::V1_0::imtdesk::CCreateTaskGqlRequest& createTaskRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtdesk::CUpdateTaskPayload OnUpdateTask(
				const sdl::V1_0::imtdesk::CUpdateTaskGqlRequest& updateTaskRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;

private:
	/**
		The user of the request; empty for a request without a user and for the server of a product.
	*/
	static QByteArray GetRequestUserId(const ::imtgql::CGqlRequest& gqlRequest);

	bool IsDispatcher(const imtgql::IGqlContext* contextPtr) const;
	bool CanViewAllTasks(const imtgql::IGqlContext* contextPtr) const;
	bool CanViewTask(const imtgql::IGqlContext* contextPtr, const imtdesk::ITask& task) const;
	bool CanEditTask(const imtgql::IGqlContext* contextPtr, const imtdesk::ITask& task) const;

	/**
		False with \a errorMessage if one of the users does not exist.
	*/
	bool AreUsersKnown(const QByteArrayList& userIds, QString& errorMessage) const;

	/**
		Saves the ticket of a changed task after it followed all its tasks; \a changedTask replaces its stored version.
		The ticket is saved before the task, so a failure leaves the whole change to repeat.
	*/
	bool UpdateTicketOfTask(
				const imtdesk::ITask& changedTask,
				const QByteArrayList& releasedAssigneeIds,
				bool& resolveSuggested,
				QString& errorMessage) const;

	sdl::V1_0::imtdesk::CTaskItemData CreateTaskItem(const imtdesk::ITask& task) const;
	QString GetUserName(const QByteArray& userId) const;
	QByteArray GetViewAllPermissionId() const;
	QByteArray GetSchedulePermissionId() const;

private:
	I_REF(imtbase::IObjectCollection, m_taskCollectionCompPtr);
	I_FACT(imtdesk::ITask, m_taskFactCompPtr);
	I_REF(imtbase::IObjectCollection, m_ticketCollectionCompPtr);
	I_REF(imtbase::IObjectCollection, m_userCollectionCompPtr);
	I_REF(imtauth::IUserGroupInfoProvider, m_userGroupInfoProviderCompPtr);
	I_ATTR(QByteArray, m_viewAllPermissionIdAttrPtr);
	I_ATTR(QByteArray, m_assignPermissionIdAttrPtr);
	I_ATTR(QByteArray, m_schedulePermissionIdAttrPtr);
};


} // namespace imtdeskgql


