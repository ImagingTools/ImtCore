// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ImtCore includes
#include <imtbase/IObjectCollection.h>

// Generated includes
#include <GeneratedFiles/imtdesksdl/SDL/1.0/CPP/DeskTasks_fwd.h>


namespace imtdeskgql
{


/**
	List of the tasks (TasksList). An administrator and the holders of ViewAllPermissionId or AssignPermissionId see
	every task; another user sees the tasks the user is responsible for, created or watches; the server of a product sees none.
*/
class CTaskCollectionControllerComp: public sdl::V1_0::imtdesk::CTaskCollectionControllerCompBase
{
public:
	typedef sdl::V1_0::imtdesk::CTaskCollectionControllerCompBase BaseClass;

	I_BEGIN_COMPONENT(CTaskCollectionControllerComp);
		I_ASSIGN(m_userCollectionCompPtr, "UserCollection", "Collection of users", true, "UserCollection");
		I_ASSIGN(m_viewAllPermissionIdAttrPtr, "ViewAllPermissionId", "Permission allowing to see all tasks; empty - administrators only", false, "");
		I_ASSIGN(m_assignPermissionIdAttrPtr, "AssignPermissionId", "Permission of the dispatchers, who see all tasks; empty - administrators only", false, "");
	I_END_COMPONENT;

protected:
	// reimplemented (sdl::V1_0::imtdesk::CTaskCollectionControllerCompBase)
	virtual bool CreateRepresentationFromObject(
				const imtbase::IObjectCollectionIterator& objectCollectionIterator,
				const sdl::V1_0::imtdesk::CTasksListGqlRequest& listRequest,
				sdl::V1_0::imtdesk::CTaskItemData& representationObject,
				QString& errorMessage) const override;
	virtual void SetAdditionalFilters(
				const imtgql::CGqlRequest& gqlRequest,
				const imtgql::CGqlParamObject& viewParamsGql,
				iprm::CParamsSet* filterParamsPtr) const override;

private:
	I_REF(imtbase::IObjectCollection, m_userCollectionCompPtr);
	I_ATTR(QByteArray, m_viewAllPermissionIdAttrPtr);
	I_ATTR(QByteArray, m_assignPermissionIdAttrPtr);
};


} // namespace imtdeskgql


