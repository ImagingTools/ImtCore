// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "ImtDeskGqlPck.h"


// ACF includes
#include <icomp/export.h>


namespace ImtDeskGqlPck
{


I_EXPORT_PACKAGE(
			"ImtDeskGqlPck",
			"Service Desk GraphQL controller component package",
			IM_PROJECT("\"ImagingTools Core Framework\"") IM_COMPANY("ImagingTools") "GraphQL");

I_EXPORT_COMPONENT(
			TicketCollectionController,
			"Ticket collection controller",
			"Ticket Collection Controller");

I_EXPORT_COMPONENT(
			TicketCollectionDocumentService,
			"Ticket collection document manager",
			"Ticket Collection Document Manager");

I_EXPORT_COMPONENT(
			EntityContextTicketsController,
			"Entity context tickets GraphQL controller",
			"Entity Context Tickets Controller");

I_EXPORT_COMPONENT(
			TicketNotificationProducer,
			"Sends the notifications of the tickets (new messages, new assignees) to the notification center",
			"Ticket Notification Producer");

I_EXPORT_COMPONENT(
			TaskCollectionController,
			"List of the tasks (TasksList) with the visibility of the current user",
			"Task Collection Controller");

I_EXPORT_COMPONENT(
			TaskController,
			"Tasks: a task, my tasks, the tasks of a ticket, creation and change; keeps the ticket in step with its tasks",
			"Task Controller Ticket");

I_EXPORT_COMPONENT(
			RemoteAttachmentStorage,
			"Ticket attachments kept by the support server, reached through its file endpoint",
			"Remote Attachment Storage");


} // namespace ImtDeskGqlPck
