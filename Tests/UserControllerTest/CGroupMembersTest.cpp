// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "CGroupMembersTest.h"


// ACF includes
#include <itest/CStandardTestExecutor.h>

// ImtCore includes
#include <imtbase/CCollectionInfo.h>
#include <imtauth/CUserGroupInfo.h>
#include <imtauth/IUserGroupInfoProvider.h>
#include <imtauthgql/CAssignmentCollector.h>

// Generated includes
#include <GeneratedFiles/imtauthsdl/SDL/1.0/CPP/Groups.h>


namespace
{


/**
	Provides the group "Department" with the user "anna".
*/
class CDepartmentProvider: virtual public imtauth::IUserGroupInfoProvider
{
public:
	// reimplemented (imtauth::IUserGroupInfoProvider)
	virtual const imtbase::ICollectionInfo& GetUserGroupList() const override
	{
		return m_list;
	}

	virtual imtauth::IUserGroupInfoSharedPtr GetUserGroup(const QByteArray& groupId, const iprm::IParamsSet* /*paramsPtr*/) const override
	{
		imtauth::IUserGroupInfoSharedPtr retVal;
		if (groupId == QByteArrayLiteral("Department")){
			imtauth::CIdentifiableUserGroupInfo* departmentPtr = new imtauth::CIdentifiableUserGroupInfo;
			retVal.SetPtr(departmentPtr);
			departmentPtr->SetObjectUuid(groupId);
			departmentPtr->SetName(QStringLiteral("Department"));
			departmentPtr->SetUsers({QByteArrayLiteral("anna")});
		}

		return retVal;
	}

private:
	imtbase::CCollectionInfo m_list;
};


} // namespace


/**
	The representation is written back by the editor: users of the parent group in it became members by the next change.
*/
void CGroupMembersTest::testCollectGroup_UsersOfTheParentGroupAreNoMembers()
{
	CDepartmentProvider provider;

	imtauth::CIdentifiableUserGroupInfo team;
	team.SetUserGroupProvider(&provider);
	team.SetObjectUuid(QByteArrayLiteral("Team"));
	team.SetName(QStringLiteral("Team"));
	team.SetUsers({QByteArrayLiteral("bert")});
	team.AddParentGroup(QByteArrayLiteral("Department"));

	imtauthgql::CAssignmentCollector collector;
	collector.CollectGroup(team, team.GetObjectUuid(), QByteArray());

	sdl::V1_0::imtauth::CGroupData representation;
	collector.FillGroup(representation);

	QCOMPARE(imtauthgql::CAssignmentCollector::GetDirectIds(representation.parentGroups), QByteArrayList({QByteArrayLiteral("Department")}));
	QCOMPARE(imtauthgql::CAssignmentCollector::GetDirectIds(representation.users), QByteArrayList({QByteArrayLiteral("bert")}));
}


I_ADD_TEST(CGroupMembersTest);


