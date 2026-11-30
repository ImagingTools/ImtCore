// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QDateTime>

// ImtCore includes
#include <imtdesk/ISupportTicket.h>
#include <imtgql/IGqlContext.h>
#include <iprm/IIdParam.h>

// Generated includes
#include <GeneratedFiles/imtdesksdl/SDL/1.0/CPP/TicketCollectionDocumentService_fwd.h>


/**
	\file imtdeskgql.h
	\brief Main header file for the imtdeskgql module - Service Desk GraphQL API Layer
*/

/**
	\namespace imtdeskgql
	\brief Service Desk GraphQL API Layer Module

	The \b imtdeskgql module bridges the imtdesk domain model with the GraphQL
	API defined in the ImtDesk SDL schema. It provides collection and object
	controller components that translate between C++ domain objects and
	SDL-generated GraphQL representation types.

	\section imtdeskgql_overview Overview

	- \b CTicketCollectionControllerComp — handles TicketsList / TicketItem queries,
	  TicketCreate and TicketUpdate mutations
	- \b CTicketCollectionDocumentServiceComp — handles GetTicketRepresentation query,
	  UpdateTicketFromRepresentation mutation for the document editor
	- \b CTaskCollectionControllerComp — handles the TasksList query
	- \b CTaskControllerComp — handles GetTask, MyTasks, TicketTasks queries and
	  CreateTask, UpdateTask mutations; a ticket follows its tasks (see TaskHelpers.h)

	\section imtdeskgql_related Related Modules
	- \b imtdesk — domain model
	- \b imtdeskdb — database persistence
	- \b imtdeskgui — QML user interface
*/
namespace imtdeskgql
{


inline imtdesk::ISupportTicket::TicketType GetTicketTypeFromSdlType(sdl::V1_0::imtdesk::TicketType sdlTicketType)
{
	switch(sdlTicketType){
	case sdl::V1_0::imtdesk::TicketType::AccessRequest:
		return imtdesk::ISupportTicket::TT_ACCESS_REQUEST;
	case sdl::V1_0::imtdesk::TicketType::SupportRequest:
		return imtdesk::ISupportTicket::TT_SUPPORT_REQUEST;
	case sdl::V1_0::imtdesk::TicketType::FeatureRequest:
		return imtdesk::ISupportTicket::TT_FEATURE_REQUEST;
	case sdl::V1_0::imtdesk::TicketType::BugReport:
		return imtdesk::ISupportTicket::TT_BUG_REPORT;
	}

	return imtdesk::ISupportTicket::TT_ACCESS_REQUEST;
}


inline sdl::V1_0::imtdesk::TicketType GetSdlTypeFromTicketType(imtdesk::ISupportTicket::TicketType ticketType)
{
	switch(ticketType){
	case imtdesk::ISupportTicket::TT_ACCESS_REQUEST:
		return sdl::V1_0::imtdesk::TicketType::AccessRequest;
	case imtdesk::ISupportTicket::TT_SUPPORT_REQUEST:
		return sdl::V1_0::imtdesk::TicketType::SupportRequest;
	case imtdesk::ISupportTicket::TT_FEATURE_REQUEST:
		return sdl::V1_0::imtdesk::TicketType::FeatureRequest;
	case imtdesk::ISupportTicket::TT_BUG_REPORT:
		return sdl::V1_0::imtdesk::TicketType::BugReport;
	}

	return sdl::V1_0::imtdesk::TicketType::AccessRequest;
}


inline imtdesk::ISupportTicket::TicketStatus GetStatusTypeFromSdlType(sdl::V1_0::imtdesk::TicketStatus sdlTicketStatus)
{
	switch(sdlTicketStatus){
	case sdl::V1_0::imtdesk::TicketStatus::Open:
		return imtdesk::ISupportTicket::TicketStatus::TS_OPEN;
	case sdl::V1_0::imtdesk::TicketStatus::Closed:
		return imtdesk::ISupportTicket::TicketStatus::TS_CLOSED;
	}

	return imtdesk::ISupportTicket::TicketStatus::TS_OPEN;
}


inline sdl::V1_0::imtdesk::TicketStatus GetSdlTypeFromStatusType(imtdesk::ISupportTicket::TicketStatus ticketStatus)
{
	switch (ticketStatus){
	case imtdesk::ISupportTicket::TS_OPEN:
		return sdl::V1_0::imtdesk::TicketStatus::Open;
	case imtdesk::ISupportTicket::TS_CLOSED:
		return sdl::V1_0::imtdesk::TicketStatus::Closed;
	}

	return sdl::V1_0::imtdesk::TicketStatus::Open;
}


inline imtdesk::ISupportTicket::StateReason GetStateReasonFromSdlType(sdl::V1_0::imtdesk::StateReason sdlStateReason)
{
	switch(sdlStateReason){
	case sdl::V1_0::imtdesk::StateReason::None:
		return imtdesk::ISupportTicket::StateReason::SR_NONE;
	case sdl::V1_0::imtdesk::StateReason::Completed:
		return imtdesk::ISupportTicket::StateReason::SR_COMPLETED;
	case sdl::V1_0::imtdesk::StateReason::NotPlanned:
		return imtdesk::ISupportTicket::StateReason::SR_NOT_PLANNED;
	case sdl::V1_0::imtdesk::StateReason::Reopened:
		return imtdesk::ISupportTicket::StateReason::SR_REOPENED;
	}

	return imtdesk::ISupportTicket::StateReason::SR_NONE;
}


inline sdl::V1_0::imtdesk::StateReason GetSdlTypeFromStateReason(imtdesk::ISupportTicket::StateReason stateReason)
{
	switch (stateReason){
	case imtdesk::ISupportTicket::SR_NONE:
		return sdl::V1_0::imtdesk::StateReason::None;
	case imtdesk::ISupportTicket::SR_COMPLETED:
		return sdl::V1_0::imtdesk::StateReason::Completed;
	case imtdesk::ISupportTicket::SR_NOT_PLANNED:
		return sdl::V1_0::imtdesk::StateReason::NotPlanned;
	case imtdesk::ISupportTicket::SR_REOPENED:
		return sdl::V1_0::imtdesk::StateReason::Reopened;
	}

	return sdl::V1_0::imtdesk::StateReason::None;
}


inline imtdesk::ISupportTicket::TicketPriority GetPriorityTypeFromSdlType(sdl::V1_0::imtdesk::TicketPriority sdlTicketPriority)
{
	switch (sdlTicketPriority){
	case sdl::V1_0::imtdesk::TicketPriority::Low:
		return imtdesk::ISupportTicket::TicketPriority::TP_LOW;
	case sdl::V1_0::imtdesk::TicketPriority::Medium:
		return imtdesk::ISupportTicket::TicketPriority::TP_MEDIUM;
	case sdl::V1_0::imtdesk::TicketPriority::High:
		return imtdesk::ISupportTicket::TicketPriority::TP_HIGH;
	case sdl::V1_0::imtdesk::TicketPriority::Critical:
		return imtdesk::ISupportTicket::TicketPriority::TP_CRITICAL;
	}

	return imtdesk::ISupportTicket::TicketPriority::TP_LOW;
}


inline sdl::V1_0::imtdesk::TicketPriority GetSdlTypeFromPriorityType(imtdesk::ISupportTicket::TicketPriority ticketPriority)
{
	switch (ticketPriority){
	case imtdesk::ISupportTicket::TP_LOW:
		return sdl::V1_0::imtdesk::TicketPriority::Low;
	case imtdesk::ISupportTicket::TP_MEDIUM:
		return sdl::V1_0::imtdesk::TicketPriority::Medium;
	case imtdesk::ISupportTicket::TP_HIGH:
		return sdl::V1_0::imtdesk::TicketPriority::High;
	case imtdesk::ISupportTicket::TP_CRITICAL:
		return sdl::V1_0::imtdesk::TicketPriority::Critical;
	}

	return sdl::V1_0::imtdesk::TicketPriority::Low;
}


inline imtdesk::ISupportTicket::WorkflowStatus GetWorkflowStatusFromSdlType(sdl::V1_0::imtdesk::TicketWorkflowStatus sdlStatus)
{
	switch (sdlStatus){
	case sdl::V1_0::imtdesk::TicketWorkflowStatus::New:
		return imtdesk::ISupportTicket::WS_NEW;
	case sdl::V1_0::imtdesk::TicketWorkflowStatus::Triaged:
		return imtdesk::ISupportTicket::WS_TRIAGED;
	case sdl::V1_0::imtdesk::TicketWorkflowStatus::Assigned:
		return imtdesk::ISupportTicket::WS_ASSIGNED;
	case sdl::V1_0::imtdesk::TicketWorkflowStatus::InProgress:
		return imtdesk::ISupportTicket::WS_IN_PROGRESS;
	case sdl::V1_0::imtdesk::TicketWorkflowStatus::OnHold:
		return imtdesk::ISupportTicket::WS_ON_HOLD;
	case sdl::V1_0::imtdesk::TicketWorkflowStatus::Resolved:
		return imtdesk::ISupportTicket::WS_RESOLVED;
	case sdl::V1_0::imtdesk::TicketWorkflowStatus::Closed:
		return imtdesk::ISupportTicket::WS_CLOSED;
	case sdl::V1_0::imtdesk::TicketWorkflowStatus::Rejected:
		return imtdesk::ISupportTicket::WS_REJECTED;
	}

	return imtdesk::ISupportTicket::WS_NEW;
}


inline sdl::V1_0::imtdesk::TicketWorkflowStatus GetSdlTypeFromWorkflowStatus(imtdesk::ISupportTicket::WorkflowStatus status)
{
	switch (status){
	case imtdesk::ISupportTicket::WS_NEW:
		return sdl::V1_0::imtdesk::TicketWorkflowStatus::New;
	case imtdesk::ISupportTicket::WS_TRIAGED:
		return sdl::V1_0::imtdesk::TicketWorkflowStatus::Triaged;
	case imtdesk::ISupportTicket::WS_ASSIGNED:
		return sdl::V1_0::imtdesk::TicketWorkflowStatus::Assigned;
	case imtdesk::ISupportTicket::WS_IN_PROGRESS:
		return sdl::V1_0::imtdesk::TicketWorkflowStatus::InProgress;
	case imtdesk::ISupportTicket::WS_ON_HOLD:
		return sdl::V1_0::imtdesk::TicketWorkflowStatus::OnHold;
	case imtdesk::ISupportTicket::WS_RESOLVED:
		return sdl::V1_0::imtdesk::TicketWorkflowStatus::Resolved;
	case imtdesk::ISupportTicket::WS_CLOSED:
		return sdl::V1_0::imtdesk::TicketWorkflowStatus::Closed;
	case imtdesk::ISupportTicket::WS_REJECTED:
		return sdl::V1_0::imtdesk::TicketWorkflowStatus::Rejected;
	}

	return sdl::V1_0::imtdesk::TicketWorkflowStatus::New;
}


inline imtdesk::ISupportTicket::SourceKind GetSourceKindFromSdlType(sdl::V1_0::imtdesk::TicketSourceKind sdlSourceKind)
{
	switch (sdlSourceKind){
	case sdl::V1_0::imtdesk::TicketSourceKind::Internal:
		return imtdesk::ISupportTicket::SK_INTERNAL;
	case sdl::V1_0::imtdesk::TicketSourceKind::External:
		return imtdesk::ISupportTicket::SK_EXTERNAL;
	}

	return imtdesk::ISupportTicket::SK_INTERNAL;
}


inline sdl::V1_0::imtdesk::TicketSourceKind GetSdlTypeFromSourceKind(imtdesk::ISupportTicket::SourceKind sourceKind)
{
	switch (sourceKind){
	case imtdesk::ISupportTicket::SK_INTERNAL:
		return sdl::V1_0::imtdesk::TicketSourceKind::Internal;
	case imtdesk::ISupportTicket::SK_EXTERNAL:
		return sdl::V1_0::imtdesk::TicketSourceKind::External;
	}

	return sdl::V1_0::imtdesk::TicketSourceKind::Internal;
}


/**
	Sets the workflow status and keeps the legacy Open/Closed status, state reason
	and resolution/closing timestamps consistent with it.
*/
inline void ApplyWorkflowStatus(imtdesk::ISupportTicket& ticket, imtdesk::ISupportTicket::WorkflowStatus workflowStatus, const QString& nowUtc)
{
	const imtdesk::ISupportTicket::WorkflowStatus previousStatus = ticket.GetWorkflowStatus();
	ticket.SetWorkflowStatus(workflowStatus);

	switch (workflowStatus){
	case imtdesk::ISupportTicket::WS_RESOLVED:
		ticket.SetStatus(imtdesk::ISupportTicket::TS_OPEN);
		if (ticket.GetResolvedAt().isEmpty()){
			ticket.SetResolvedAt(nowUtc);
		}
		break;
	case imtdesk::ISupportTicket::WS_CLOSED:
		ticket.SetStatus(imtdesk::ISupportTicket::TS_CLOSED);
		ticket.SetStateReason(imtdesk::ISupportTicket::SR_COMPLETED);
		if (ticket.GetResolvedAt().isEmpty()){
			ticket.SetResolvedAt(nowUtc);
		}
		if (ticket.GetClosedAt().isEmpty()){
			ticket.SetClosedAt(nowUtc);
		}
		break;
	case imtdesk::ISupportTicket::WS_REJECTED:
		ticket.SetStatus(imtdesk::ISupportTicket::TS_CLOSED);
		ticket.SetStateReason(imtdesk::ISupportTicket::SR_NOT_PLANNED);
		if (ticket.GetClosedAt().isEmpty()){
			ticket.SetClosedAt(nowUtc);
		}
		break;
	default:
		ticket.SetStatus(imtdesk::ISupportTicket::TS_OPEN);
		if (previousStatus == imtdesk::ISupportTicket::WS_RESOLVED
					|| previousStatus == imtdesk::ISupportTicket::WS_CLOSED
					|| previousStatus == imtdesk::ISupportTicket::WS_REJECTED){
			ticket.SetStateReason(imtdesk::ISupportTicket::SR_REOPENED);
			ticket.SetResolvedAt(QString());
			ticket.SetClosedAt(QString());
		}
		break;
	}
}


/**
	Derives the workflow status after a client changed only the legacy Open/Closed status.
*/
inline void SyncWorkflowStatusFromLegacyStatus(imtdesk::ISupportTicket& ticket)
{
	const imtdesk::ISupportTicket::WorkflowStatus workflowStatus = ticket.GetWorkflowStatus();
	const bool isTerminal = workflowStatus == imtdesk::ISupportTicket::WS_CLOSED
				|| workflowStatus == imtdesk::ISupportTicket::WS_REJECTED;

	if (ticket.GetStatus() == imtdesk::ISupportTicket::TS_CLOSED && !isTerminal){
		ticket.SetWorkflowStatus(ticket.GetStateReason() == imtdesk::ISupportTicket::SR_NOT_PLANNED
					? imtdesk::ISupportTicket::WS_REJECTED
					: imtdesk::ISupportTicket::WS_CLOSED);
	}
	else if (ticket.GetStatus() == imtdesk::ISupportTicket::TS_OPEN && isTerminal){
		ticket.SetWorkflowStatus(ticket.GetAssigneeIds().isEmpty()
					? imtdesk::ISupportTicket::WS_NEW
					: imtdesk::ISupportTicket::WS_IN_PROGRESS);
	}
}


/**
	Marks a new ticket as external when the server of another product created it on behalf of its user.
*/
inline void ApplyTicketSource(imtdesk::ISupportTicket& ticket, const imtgql::IGqlContext* contextPtr)
{
	const QByteArray sourceProductId = (contextPtr != nullptr) ? contextPtr->GetServerProductId() : QByteArray();
	ticket.SetSourceKind(sourceProductId.isEmpty() ? imtdesk::ISupportTicket::SK_INTERNAL : imtdesk::ISupportTicket::SK_EXTERNAL);
	ticket.SetConnectorId(sourceProductId);

	// The server of an installed product names it: <ProductId>-<ClientId>
	if (!sourceProductId.isEmpty()){
		ticket.SetInstalledProductId(sourceProductId);
	}
}


/**
	Gives a new task (or a ticket that still stands in for one) the default schedule:
	it starts when it was created and is due one day later. Dates already set are kept.
	\tparam ScheduledObject	ITask or ISupportTicket: Get/SetStartDate, Get/SetDueDate, GetCreatedAt
*/
template <class ScheduledObject>
void ApplyDefaultSchedule(ScheduledObject& object)
{
	QDateTime startDate = QDateTime::fromString(object.GetStartDate(), Qt::ISODateWithMs);
	if (!startDate.isValid()){
		startDate = QDateTime::fromString(object.GetCreatedAt(), Qt::ISODateWithMs);
		if (!startDate.isValid()){
			startDate = QDateTime::currentDateTimeUtc();
		}

		object.SetStartDate(startDate.toUTC().toString(Qt::ISODateWithMs));
	}

	if (!QDateTime::fromString(object.GetDueDate(), Qt::ISODateWithMs).isValid()){
		object.SetDueDate(startDate.addDays(1).toUTC().toString(Qt::ISODateWithMs));
	}
}


/**
	Simple IIdParam implementation for passing ID-based filters to
	CreateObjectCollectionIterator (e.g. TicketId, ConversationId).
*/
class CIdParam: virtual public iprm::IIdParam
{
public:
	CIdParam(const QByteArray& id = QByteArray()) : m_id(id) {}

	// reimplemented (iprm::IIdParam)
	virtual QByteArray GetId() const override { return m_id; }
	virtual void SetId(const QByteArray& id) override { m_id = id; }

	// reimplemented (iser::ISerializable)
	virtual bool Serialize(iser::IArchive& /*archive*/) override { return true; }

private:
	QByteArray m_id;
};


} // namespace imtdeskgql


