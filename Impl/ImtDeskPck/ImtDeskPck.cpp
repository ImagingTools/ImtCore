// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "ImtDeskPck.h"


// ACF includes
#include <icomp/export.h>


namespace ImtDeskPck
{


I_EXPORT_PACKAGE(
			"ImtDeskPck",
			"Service Desk domain model component package",
			IM_PROJECT("\"ImagingTools Core Framework\"") IM_COMPANY("ImagingTools"));

I_EXPORT_COMPONENT(
			SupportTicket,
			"Support ticket component",
			"Support Ticket");

I_EXPORT_COMPONENT(
			Task,
			"Task: internal work with one assignee, watchers and a schedule, optionally done for a ticket",
			"Task Ticket Assignee Watcher");

I_EXPORT_COMPONENT(
			Label,
			"Label component",
			"Label");

I_EXPORT_COMPONENT(
			TicketAction,
			"Ticket action (history entry) component",
			"Ticket Action History");

I_EXPORT_COMPONENT(
			TicketDocumentNameProvider,
			"Ticket document name provider",
			"Ticket Document Name Provider");

I_EXPORT_COMPONENT(
			TicketDocumentValidator,
			"Checks that a ticket has a title before it is saved",
			"Ticket Document Validator");

I_EXPORT_COMPONENT(
			EntityTypeProvider,
			"Entity type provider",
			"Entity Type Provider");

I_EXPORT_COMPONENT(
			DelegatedEntityTypeProvider,
			"Delegated entity type provider",
			"Delegated Entity Type Provider");


} // namespace ImtDeskPck
