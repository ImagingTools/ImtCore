// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ImtCore includes
#include <imtdesk/ISupportTicket.h>
#include <imtbase/IObjectCollection.h>
#include <imtauth/IUserInfo.h>
#include <imtauth/IUserGroupInfoProvider.h>
#include <imtauth/imtauth.h>
#include <imtgql/IGqlContext.h>
#include <imtgql/imtgql.h>
#include <imtservergql/imtservergql.h>

// Generated includes
#include <GeneratedFiles/imtdesksdl/SDL/1.0/CPP/ImtDesk.h>


/**
\file TicketPermissions.h
\brief Free helper functions for ticket-related permission checks.

These helpers are shared between CTicketCollectionControllerComp (list
visibility filtering), CTicketCollectionDocumentServiceComp (document
get/update permission guards) and the ticket message notifier.

All helpers operate on an imtgql::IGqlContext pointer, which is the
common abstraction holding the current user info. The DocumentService
obtains it via gqlRequest.GetRequestContext(); the controller and
notifier obtain it via imtgql::CGqlRequestContextManager::GetContext().
*/

namespace imtdeskgql
{


/**
Returns true if the current user is an administrator.
*/
inline bool IsCurrentUserAdmin(const imtgql::IGqlContext* contextPtr)
{
	if (contextPtr != nullptr){
		const imtauth::IUserInfo* userInfoPtr = contextPtr->GetUserInfo();
		if (userInfoPtr != nullptr){
			return userInfoPtr->IsAdmin();
		}
	}
	return false;
}


/**
Returns the server of an installed product acting on its own, without a user of this server. It stands for all
its users: the tickets that came through it are its tickets. Empty for a request of a user.
*/
inline QByteArray GetActingServerProductId(const imtgql::IGqlContext* contextPtr)
{
	return (contextPtr != nullptr) ? imtgql::GetSenderServerProductId(*contextPtr) : QByteArray();
}


/**
Returns true if the server of an installed product acts and the ticket came through it. A new ticket, not saved yet,
is its ticket too: the ticket gets this server as its source on save.
*/
inline bool IsTicketOfActingServer(
		const imtgql::IGqlContext* contextPtr,
		const imtdesk::ISupportTicket* ticketPtr)
{
	const QByteArray serverProductId = GetActingServerProductId(contextPtr);
	if (serverProductId.isEmpty() || ticketPtr == nullptr){
		return false;
	}

	return (ticketPtr->GetConnectorId() == serverProductId)
				|| (ticketPtr->GetNumber() == 0 && ticketPtr->GetConnectorId().isEmpty());
}


/**
Returns true if the current user may dispatch tickets of other users (assign, schedule, triage):
an administrator or a holder of \a dispatchPermissionId. An empty permission id restricts dispatching to administrators.
*/
inline bool CanDispatchTickets(const imtgql::IGqlContext* contextPtr, const QByteArray& dispatchPermissionId)
{
	if (IsCurrentUserAdmin(contextPtr)){
		return true;
	}

	if (contextPtr == nullptr || contextPtr->GetUserInfo() == nullptr || dispatchPermissionId.isEmpty()){
		return false;
	}

	return imtauth::HasPermission(imtservergql::GetUserPermissions(*contextPtr), dispatchPermissionId);
}


/**
Returns true if the current user may see the tickets of other users, also those not assigned to him and
not reported by him or his group: an administrator or a holder of \a viewAllPermissionId.
An empty permission id gives this view to administrators only.
*/
inline bool CanViewAllTickets(const imtgql::IGqlContext* contextPtr, const QByteArray& viewAllPermissionId)
{
	if (IsCurrentUserAdmin(contextPtr)){
		return true;
	}

	if (contextPtr == nullptr || contextPtr->GetUserInfo() == nullptr || viewAllPermissionId.isEmpty()){
		return false;
	}

	return imtauth::HasPermission(imtservergql::GetUserPermissions(*contextPtr), viewAllPermissionId);
}


/**
Returns true if the change of the assignees from \a oldAssigneeIds to \a newAssigneeIds concerns other users
than the current one: somebody else is assigned or unassigned. Taking or giving back a ticket oneself is no such change.
*/
inline bool AreOtherAssigneesChanged(
		const imtgql::IGqlContext* contextPtr,
		const QByteArrayList& oldAssigneeIds,
		const QByteArrayList& newAssigneeIds)
{
	const QByteArray userId = (contextPtr != nullptr) ? contextPtr->GetUserId() : QByteArray();

	for (const QByteArray& assigneeId : newAssigneeIds){
		if (assigneeId != userId && !oldAssigneeIds.contains(assigneeId)){
			return true;
		}
	}

	for (const QByteArray& assigneeId : oldAssigneeIds){
		if (assigneeId != userId && !newAssigneeIds.contains(assigneeId)){
			return true;
		}
	}

	return false;
}


/**
Returns true if the current user may assign tickets to other users: an administrator or a holder of \a assignPermissionId.
An empty permission id keeps the earlier rule: whoever may edit the core fields of a ticket assigns it.
*/
inline bool CanAssignOthers(const imtgql::IGqlContext* contextPtr, const QByteArray& assignPermissionId)
{
	if (assignPermissionId.isEmpty() || IsCurrentUserAdmin(contextPtr)){
		return true;
	}

	if (contextPtr == nullptr || contextPtr->GetUserInfo() == nullptr){
		return false;
	}

	return imtauth::HasPermission(imtservergql::GetUserPermissions(*contextPtr), assignPermissionId);
}


/**
Returns true if the current user may set the schedule of tickets (start date, due date, planned effort):
an administrator or a holder of \a schedulePermissionId.
An empty permission id keeps the earlier rule: whoever may edit the core fields of a ticket schedules it.
*/
inline bool CanScheduleTickets(const imtgql::IGqlContext* contextPtr, const QByteArray& schedulePermissionId)
{
	if (schedulePermissionId.isEmpty() || IsCurrentUserAdmin(contextPtr)){
		return true;
	}

	if (contextPtr == nullptr || contextPtr->GetUserInfo() == nullptr){
		return false;
	}

	return imtauth::HasPermission(imtservergql::GetUserPermissions(*contextPtr), schedulePermissionId);
}


/**
Returns true if the ticket has no reporter yet. Such a ticket is a newly
created document that has not been saved; the authenticated user who is
editing it becomes its reporter on save, so it is fully accessible to them.
*/
inline bool IsUnclaimedTicket(
		const imtgql::IGqlContext* contextPtr,
		const imtdesk::ISupportTicket* ticketPtr)
{
	return ticketPtr != nullptr
			&& ticketPtr->GetReporterId().isEmpty()
			&& contextPtr != nullptr
			&& !contextPtr->GetUserId().isEmpty();
}


/**
Determines whether the current user is the reporter or an assignee of the
given ticket. Returns true if the user is related to the ticket in either
role; sets \a isReporter and \a isAssignee accordingly.
*/
inline bool IsCurrentUserRelatedToTicket(
		const imtgql::IGqlContext* contextPtr,
		const imtdesk::ISupportTicket* ticketPtr,
		bool& isReporter,
		bool& isAssignee)
{
	isReporter = false;
	isAssignee = false;

	if (contextPtr == nullptr || ticketPtr == nullptr){
		return false;
	}

	// The server of a product reports the tickets that came through it, for all its users
	if (IsTicketOfActingServer(contextPtr, ticketPtr)){
		isReporter = true;

		return true;
	}

	const QByteArray userId = contextPtr->GetUserId();
	if (userId.isEmpty()){
		return false;
	}

	if (ticketPtr->GetReporterId() == userId){
		isReporter = true;
	}

	if (ticketPtr->GetAssigneeIds().contains(userId)){
		isAssignee = true;
	}

	return isReporter || isAssignee;
}


/**
Returns true if the current user shares at least one group with the reporter
or an assignee of the ticket: the list shows the ticket by the same rule
(imtdeskdb::CSupportTicketDbDelegateComp::CreateVisibilityCondition()).
Requires a valid user collection (to look up the groups) and a user-group info provider.
*/
inline bool IsCurrentUserColleague(
		const imtgql::IGqlContext* contextPtr,
		const imtdesk::ISupportTicket& ticket,
		const imtbase::IObjectCollection* userCollectionPtr,
		const imtauth::IUserGroupInfoProvider* userGroupInfoProviderPtr)
{
	if (userCollectionPtr == nullptr || userGroupInfoProviderPtr == nullptr){
		return false;
	}

	if (contextPtr == nullptr){
		return false;
	}

	const imtauth::IUserInfo* userInfoPtr = contextPtr->GetUserInfo();
	if (userInfoPtr == nullptr){
		return false;
	}

	const QByteArrayList userGroups = userInfoPtr->GetGroups();
	if (userGroups.isEmpty()){
		return false;
	}

	QByteArrayList relatedUserIds = ticket.GetAssigneeIds();
	relatedUserIds.prepend(ticket.GetReporterId());
	for (const QByteArray& relatedUserId : std::as_const(relatedUserIds)){
		imtbase::IObjectCollection::DataPtr relatedDataPtr;
		if (relatedUserId.isEmpty() || !userCollectionPtr->GetObjectData(relatedUserId, relatedDataPtr)){
			continue;
		}

		const imtauth::IUserInfo* relatedInfoPtr = dynamic_cast<const imtauth::IUserInfo*>(relatedDataPtr.GetPtr());
		const QByteArrayList relatedGroups = relatedInfoPtr != nullptr ? relatedInfoPtr->GetGroups() : QByteArrayList();
		for (const QByteArray& groupId : relatedGroups){
			if (userGroups.contains(groupId)){
				return true;
			}
		}
	}

	return false;
}


/**
Returns true if the current user can see the given ticket: admin, reporter,
assignee, a user in the same group as the reporter or an assignee, or a holder of \a viewAllPermissionId.
*/
inline bool HasTicketVisibility(
		const imtgql::IGqlContext* contextPtr,
		const imtdesk::ISupportTicket* ticketPtr,
		const imtbase::IObjectCollection* userCollectionPtr,
		const imtauth::IUserGroupInfoProvider* userGroupInfoProviderPtr,
		const QByteArray& viewAllPermissionId = QByteArray())
{
	if (ticketPtr == nullptr){
		return false;
	}

	if (CanViewAllTickets(contextPtr, viewAllPermissionId)){
		return true;
	}

	if (IsUnclaimedTicket(contextPtr, ticketPtr)){
		return true;
	}

	bool isReporter = false;
	bool isAssignee = false;
	if (IsCurrentUserRelatedToTicket(contextPtr, ticketPtr, isReporter, isAssignee)){
		return true;
	}

	return IsCurrentUserColleague(contextPtr, *ticketPtr, userCollectionPtr, userGroupInfoProviderPtr);
}


/**
Returns true if the current user is allowed to edit the given ticket
(admin, reporter, or assignee).
*/
inline bool CanEditTicket(
		const imtgql::IGqlContext* contextPtr,
		const imtdesk::ISupportTicket* ticketPtr)
{
	if (ticketPtr == nullptr){
		return false;
	}

	if (IsCurrentUserAdmin(contextPtr)){
		return true;
	}

	if (IsUnclaimedTicket(contextPtr, ticketPtr)){
		return true;
	}

	bool isReporter = false;
	bool isAssignee = false;
	IsCurrentUserRelatedToTicket(contextPtr, ticketPtr, isReporter, isAssignee);
	return isReporter || isAssignee;
}


/**
Returns true if the current user is allowed to lock/unlock the given
ticket (admin or reporter).
*/
inline bool CanLockTicket(
		const imtgql::IGqlContext* contextPtr,
		const imtdesk::ISupportTicket* ticketPtr)
{
	if (ticketPtr == nullptr){
		return false;
	}

	if (IsCurrentUserAdmin(contextPtr)){
		return true;
	}

	if (IsUnclaimedTicket(contextPtr, ticketPtr)){
		return true;
	}

	bool isReporter = false;
	bool isAssignee = false;
	IsCurrentUserRelatedToTicket(contextPtr, ticketPtr, isReporter, isAssignee);
	return isReporter;
}


/**
Computes the access level for the current user on the given ticket:
- FullAccess: admin or reporter — can edit all fields, lock/unlock, comment
- LimitedAccess: assignee — can change status, comment, add context; core fields are read-only
- CommentOnly: same-group viewer — can view and leave comments, no field editing
- ViewOnly: fallback — pure read-only, no editing at all
*/
inline sdl::V1_0::imtdesk::TicketAccessLevel GetTicketAccessLevel(
		const imtgql::IGqlContext* contextPtr,
		const imtdesk::ISupportTicket* ticketPtr,
		const imtbase::IObjectCollection* userCollectionPtr,
		const imtauth::IUserGroupInfoProvider* userGroupInfoProviderPtr)
{
	if (ticketPtr == nullptr){
		return sdl::V1_0::imtdesk::TicketAccessLevel::ViewOnly;
	}

	if (IsCurrentUserAdmin(contextPtr)){
		return sdl::V1_0::imtdesk::TicketAccessLevel::FullAccess;
	}

	if (IsUnclaimedTicket(contextPtr, ticketPtr)){
		return sdl::V1_0::imtdesk::TicketAccessLevel::FullAccess;
	}

	bool isReporter = false;
	bool isAssignee = false;
	IsCurrentUserRelatedToTicket(contextPtr, ticketPtr, isReporter, isAssignee);

	if (isReporter){
		return sdl::V1_0::imtdesk::TicketAccessLevel::FullAccess;
	}

	if (isAssignee){
		return sdl::V1_0::imtdesk::TicketAccessLevel::LimitedAccess;
	}

	if (IsCurrentUserColleague(contextPtr, *ticketPtr, userCollectionPtr, userGroupInfoProviderPtr)){
		return sdl::V1_0::imtdesk::TicketAccessLevel::CommentOnly;
	}

	return sdl::V1_0::imtdesk::TicketAccessLevel::ViewOnly;
}


} // namespace imtdeskgql
