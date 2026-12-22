// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtdeskgql/CTaskCollectionControllerComp.h>
#include <GeneratedFiles/imtdesksdl/SDL/1.0/CPP/ImtDesk.h>
#include <GeneratedFiles/imtdesksdl/SDL/1.0/CPP/DeskTasks.h>


// ACF includes
#include <istd/TDelPtr.h>
#include <iprm/CParamsSet.h>

// ImtCore includes
#include <imtauth/CUserGroupFilter.h>
#include <imtauth/imtauth.h>
#include <imtbase/IObjectCollectionIterator.h>
#include <imtdesk/ITask.h>
#include <imtdeskgql/TaskHelpers.h>
#include <imtdeskgql/TicketPermissions.h>
#include <imtdeskgql/imtdeskgql.h>



namespace imtdeskgql
{


// protected methods

// reimplemented (sdl::V1_0::imtdesk::CTaskCollectionControllerCompBase)

bool CTaskCollectionControllerComp::CreateRepresentationFromObject(
			const imtbase::IObjectCollectionIterator& objectCollectionIterator,
			const sdl::V1_0::imtdesk::CTasksListGqlRequest& /*listRequest*/,
			sdl::V1_0::imtdesk::CTaskItemData& representationObject,
			QString& errorMessage) const
{
	const QByteArray objectId = objectCollectionIterator.GetObjectId();

	imtbase::IObjectCollection::DataPtr dataPtr;
	const imtdesk::ITask* taskPtr = nullptr;
	if (objectCollectionIterator.GetObjectData(dataPtr)){
		taskPtr = dynamic_cast<const imtdesk::ITask*>(dataPtr.GetPtr());
	}

	if (taskPtr == nullptr){
		errorMessage = QStringLiteral("Unable to create representation from task '%1'").arg(QString::fromUtf8(objectId));
		SendErrorMessage(0, errorMessage, "CTaskCollectionControllerComp");

		return false;
	}

	representationObject.id = objectId;
	representationObject.typeId = objectCollectionIterator.GetObjectTypeId();
	representationObject.number = taskPtr->GetNumber();
	representationObject.title = taskPtr->GetTitle();
	representationObject.ticketId = taskPtr->GetTicketId();
	representationObject.projectId = taskPtr->GetProjectId();
	representationObject.assigneeId = taskPtr->GetAssigneeId();
	representationObject.assignee = taskPtr->GetAssigneeId().isEmpty()
				? QString()
				: imtauth::GetUserName(*m_userCollectionCompPtr, taskPtr->GetAssigneeId());
	representationObject.status = GetSdlTypeFromTaskStatus(taskPtr->GetStatus());
	representationObject.priority = GetSdlTypeFromPriorityType(GetTicketPriorityFromTaskPriority(taskPtr->GetPriority()));
	representationObject.startDate = taskPtr->GetStartDate();
	representationObject.dueDate = taskPtr->GetDueDate();
	representationObject.plannedEffort = taskPtr->GetPlannedEffort();

	return true;
}


void CTaskCollectionControllerComp::SetAdditionalFilters(
			const imtgql::CGqlRequest& gqlRequest,
			const imtgql::CGqlParamObject& /*viewParamsGql*/,
			iprm::CParamsSet* filterParamsPtr) const
{
	if (filterParamsPtr == nullptr){
		return;
	}

	const imtgql::IGqlContext* contextPtr = gqlRequest.GetRequestContext();
	const bool isServerRequest = !GetActingServerProductId(contextPtr).isEmpty();

	if (!isServerRequest){
		const QByteArray viewAllPermissionId = m_viewAllPermissionIdAttrPtr.IsValid() ? *m_viewAllPermissionIdAttrPtr : QByteArray();
		const QByteArray assignPermissionId = m_assignPermissionIdAttrPtr.IsValid() ? *m_assignPermissionIdAttrPtr : QByteArray();
		if (CanViewAllTickets(contextPtr, viewAllPermissionId)
					|| (!assignPermissionId.isEmpty() && CanViewAllTickets(contextPtr, assignPermissionId))){
			return;
		}
	}

	// Everyone else gets the visibility filter; without a user (the server of a product, an anonymous request) it selects nothing
	istd::TDelPtr<imtauth::CUserGroupFilter> groupFilterPtr(new imtauth::CUserGroupFilter());
	if (!isServerRequest && contextPtr != nullptr){
		groupFilterPtr->SetUserId(contextPtr->GetUserId());
	}

	filterParamsPtr->SetEditableParameter("GroupFilter", groupFilterPtr.PopPtr(), true);
}


} // namespace imtdeskgql


