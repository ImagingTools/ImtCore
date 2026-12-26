// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtdeskgql/CTicketCollectionControllerComp.h>
#include <GeneratedFiles/imtdesksdl/SDL/1.0/CPP/ImtDesk.h>


// Qt includes
#include <QtCore/QUuid>

// ACF includes
#include <istd/TDelPtr.h>
#include <iprm/CIdParam.h>
#include <iprm/CParamsSet.h>

// ImtCore includes
#include <imtauth/CUserGroupFilter.h>
#include <imtdesk/ISupportTicket.h>
#include <imtdeskgql/imtdeskgql.h>
#include <imtdeskgql/TicketPermissions.h>
#include <imtbase/IObjectCollectionIterator.h>
#include <imtauth/imtauth.h>
#include <imtbase/imtbase.h>
#include <imtcol/CObjectIdFilter.h>


namespace imtdeskgql
{


bool CTicketCollectionControllerComp::CreateRepresentationFromObject(
			const imtbase::IObjectCollectionIterator& objectCollectionIterator,
			const sdl::V1_0::imtdesk::CTicketsListGqlRequest& /*listRequest*/,
			sdl::V1_0::imtdesk::CTicketItemData& representationObject,
			QString& errorMessage) const
{
	if (!m_objectCollectionCompPtr.IsValid()){
		errorMessage = QStringLiteral("Ticket collection is not set");
		SendErrorMessage(0, errorMessage, "CTicketCollectionControllerComp");
		return false;
	}

	const QByteArray objectId = objectCollectionIterator.GetObjectId();

	imtbase::IObjectCollection::DataPtr dataPtr;
	const imtdesk::ISupportTicket* ticketPtr = nullptr;
	if (objectCollectionIterator.GetObjectData(dataPtr)){
		ticketPtr = dynamic_cast<const imtdesk::ISupportTicket*>(dataPtr.GetPtr());
	}

	if (ticketPtr == nullptr){
		errorMessage = QStringLiteral("Unable to create representation from ticket '%1'").arg(objectId);
		SendErrorMessage(0, errorMessage, "CTicketCollectionControllerComp");
		return false;
	}

	representationObject.id = objectId;
	representationObject.typeId = objectCollectionIterator.GetObjectTypeId();
	representationObject.title = ticketPtr->GetTitle();

	imtdesk::ISupportTicket::TicketStatus ticketStatus = ticketPtr->GetStatus();
	switch (ticketStatus){
	case imtdesk::ISupportTicket::TS_OPEN:
		representationObject.status = sdl::V1_0::imtdesk::TicketStatus::Open;
		break;
	case imtdesk::ISupportTicket::TS_CLOSED:
		representationObject.status = sdl::V1_0::imtdesk::TicketStatus::Closed;
		break;
	default:
		break;
	}

	imtdesk::ISupportTicket::TicketPriority ticketPriority = ticketPtr->GetPriority();
	switch (ticketPriority){
	case imtdesk::ISupportTicket::TP_LOW:
		representationObject.priority = sdl::V1_0::imtdesk::TicketPriority::Low;
		break;
	case imtdesk::ISupportTicket::TP_MEDIUM:
		representationObject.priority = sdl::V1_0::imtdesk::TicketPriority::Medium;
		break;
	case imtdesk::ISupportTicket::TP_HIGH:
		representationObject.priority = sdl::V1_0::imtdesk::TicketPriority::High;
		break;
	case imtdesk::ISupportTicket::TP_CRITICAL:
		representationObject.priority = sdl::V1_0::imtdesk::TicketPriority::Critical;
		break;
	}

	QByteArrayList assigneeIds = ticketPtr->GetAssigneeIds();
	QStringList assigneeNames;
	for (const QByteArray& userId : std::as_const(assigneeIds)){
		assigneeNames << imtauth::GetUserName(*m_userCollectionCompPtr, userId);
	}
	representationObject.assignee = assigneeNames.join(';');

	representationObject.number = ticketPtr->GetNumber();
	representationObject.createdAt = ticketPtr->GetCreatedAt();
	representationObject.workflowStatus = imtdeskgql::GetSdlTypeFromWorkflowStatus(ticketPtr->GetWorkflowStatus());
	representationObject.startDate = ticketPtr->GetStartDate();
	representationObject.dueDate = ticketPtr->GetDueDate();
	representationObject.sourceKind = imtdeskgql::GetSdlTypeFromSourceKind(ticketPtr->GetSourceKind());
	representationObject.projectId = ticketPtr->GetProjectId();
	representationObject.installedProductId = ticketPtr->GetInstalledProductId();

	return true;
}


void CTicketCollectionControllerComp::SetAdditionalFilters(
			const imtgql::CGqlRequest& gqlRequest,
			const imtgql::CGqlParamObject& /*viewParamsGql*/,
			iprm::CParamsSet* filterParamsPtr) const
{
	if (filterParamsPtr == nullptr){
		return;
	}

	const imtgql::IGqlContext* gqlContextPtr = gqlRequest.GetRequestContext();
	const imtauth::IUserInfo* userInfoPtr = (gqlContextPtr != nullptr) ? gqlContextPtr->GetUserInfo() : nullptr;

	// Only a resolved administrator may see the collection unfiltered. Everyone
	// else - including a request that carries no context or no resolved user, i.e.
	// an unauthenticated caller - gets the visibility filter. Leaving the filter
	// out for a missing user meant an anonymous request was served every ticket in
	// the system while an authenticated user without permissions correctly saw
	// none. An empty user id makes CSupportTicketDbDelegateComp emit "WHERE 1=0".
	if (userInfoPtr != nullptr && userInfoPtr->IsAdmin()){
		return;
	}

	// The server of a product sees the tickets that came through it. It has no user here, so the group filter
	// alone selects nothing: a collection that does not know the filter of the source fails closed
	const QByteArray serverProductId = GetActingServerProductId(gqlContextPtr);

	// A user holding the permission sees the tickets of everyone, as an administrator does
	const QByteArray viewAllPermissionId = m_viewAllPermissionIdAttrPtr.IsValid() ? *m_viewAllPermissionIdAttrPtr : QByteArray();
	if (serverProductId.isEmpty() && CanViewAllTickets(gqlContextPtr, viewAllPermissionId)){
		return;
	}

	istd::TDelPtr<imtauth::CUserGroupFilter> groupFilter = new imtauth::CUserGroupFilter();
	if (!serverProductId.isEmpty()){
		istd::TDelPtr<iprm::CIdParam> connectorFilter = new iprm::CIdParam();
		connectorFilter->SetId(serverProductId);
		filterParamsPtr->SetEditableParameter("ConnectorFilter", connectorFilter.PopPtr(), true);
	}
	else{
		if (gqlContextPtr != nullptr){
			groupFilter->SetUserId(gqlContextPtr->GetUserId());
		}
		if (userInfoPtr != nullptr){
			groupFilter->SetGroupIds(userInfoPtr->GetGroups());
		}
	}
	filterParamsPtr->SetEditableParameter("GroupFilter", groupFilter.PopPtr(), true);
}


// reimplemented (imtservergql::CObjectCollectionControllerCompBase)

bool CTicketCollectionControllerComp::CheckObjectAccess(
			const imtgql::CGqlRequest& gqlRequest,
			const QByteArrayList& objectIds,
			imtauth::IDocumentShareInfo::AccessLevel accessLevel,
			QString& errorMessage) const
{
	if (!BaseClass::CheckObjectAccess(gqlRequest, objectIds, accessLevel, errorMessage)){
		return false;
	}

	QByteArrayList ticketIds = imtbase::UniqueIds(objectIds);
	ticketIds.removeAll(QByteArray());
	if (ticketIds.isEmpty()){
		return true;
	}

	// A ticket belongs to persons, not to an organization: only the tickets of the user's own list are accessible
	imtcol::CObjectIdFilter ticketIdFilter;
	ticketIdFilter.SetObjectIds(ticketIds);

	iprm::CParamsSet filterParams;
	SetAdditionalFilters(gqlRequest, imtgql::CGqlParamObject(), &filterParams);
	filterParams.SetEditableParameter(imtcol::IObjectIdFilter::PARAM_ID, &ticketIdFilter);

	if (m_objectCollectionCompPtr->GetElementsCount(&filterParams) == ticketIds.size()){
		return true;
	}

	errorMessage = ticketIds.size() > 1
				? QStringLiteral("Some of the tickets do not exist or you do not have access to them.")
				: QStringLiteral("The ticket does not exist or you do not have access to it.");

	return false;
}


} // namespace imtdeskgql


