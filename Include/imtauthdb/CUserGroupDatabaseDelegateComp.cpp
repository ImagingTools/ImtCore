// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauthdb/CUserGroupDatabaseDelegateComp.h>


// Qt includes
#include <QtCore/QSet>

// ACF includes
#include <iprm/IIdParam.h>
#include <iprm/TParamsPtr.h>

// ImtCore includes
#include <imtbase/imtbase.h>
#include <imtauth/IUserInfo.h>
#include <imtauth/IUserGroupInfo.h>
#include <imtauth/CUserGroupInfo.h>
#include <imtauth/CUserGroupFilter.h>
#include <imtauthdb/imtauthdb.h>
#include <imtdb/imtdb.h>


namespace imtauthdb
{


static const QString s_descriptionColumn = QStringLiteral("DocumentDescription");


// public methods

// reimplemented (imtdb::ISqlDatabaseObjectDelegate)

imtdb::IDatabaseObjectDelegate::NewObjectQuery CUserGroupDatabaseDelegateComp::CreateNewObjectQuery(
			const QByteArray& typeId,
			const QByteArray& proposedObjectId,
			const QString& objectName,
			const QString& objectDescription,
			const istd::IChangeable* valuePtr,
			const imtbase::IOperationContext* operationContextPtr) const
{
	auto groupInfoPtr = dynamic_cast<const imtauth::IUserGroupInfo*>(valuePtr);
	if (groupInfoPtr == nullptr){
		return NewObjectQuery();
	}

	// The searchable Name column must follow the group itself, whatever name the caller passed.
	const QString groupName = groupInfoPtr->GetName().isEmpty() ? objectName : groupInfoPtr->GetName();
	NewObjectQuery retVal = BaseClass::CreateNewObjectQuery(typeId, proposedObjectId, groupName, objectDescription, valuePtr, operationContextPtr);
	
	imtauth::IUserGroupInfo::UserIds userIds = imtauth::CUserGroupInfo::GetOwnUsers(*groupInfoPtr);
	for (const QByteArray& userId : userIds){
		imtbase::IObjectCollection::DataPtr dataPtr;
		if (m_userCollectionCompPtr->GetObjectData(userId, dataPtr)){
			auto userInfoPtr = dynamic_cast<imtauth::IUserInfo*>(dataPtr.GetPtr());
			if (userInfoPtr != nullptr){
				if (!userInfoPtr->GetGroups().contains(proposedObjectId)){
					userInfoPtr->AddToGroup(proposedObjectId);

					imtbase::COperationContext userOperationContext;
					AddReferenceOperation(userOperationContext, operationContextPtr, "AddGroup", "GroupId", QT_TRANSLATE_NOOP("Attribute", "Group"), QByteArray(), proposedObjectId);
					retVal.query += m_userDatabaseDelegateCompPtr->CreateUpdateObjectQuery(*m_userCollectionCompPtr, userId, *userInfoPtr, &userOperationContext, false);
				}
			}
		}
	}

	return retVal;
}


QByteArray CUserGroupDatabaseDelegateComp::CreateUpdateObjectQuery(
			const imtbase::IObjectCollection& collection,
			const QByteArray& objectId,
			const istd::IChangeable& object,
			const imtbase::IOperationContext* operationContextPtr,
			bool useExternDelegate) const
{
	QByteArray retVal = BaseClass::CreateUpdateObjectQuery(collection, objectId, object, operationContextPtr, useExternDelegate);

	const imtauth::IUserGroupInfo* oldGroupInfoPtr = nullptr;
	imtbase::IObjectCollection::DataPtr dataPtr;
	if (collection.GetObjectData(objectId, dataPtr)){
		oldGroupInfoPtr = dynamic_cast<const imtauth::IUserGroupInfo*>(dataPtr.GetPtr());
	}

	if (oldGroupInfoPtr == nullptr){
		return QByteArray();
	}

	auto newGroupInfoPtr = dynamic_cast<const imtauth::IUserGroupInfo*>(&object);
	if (newGroupInfoPtr == nullptr){
		return QByteArray();
	}

	if (!newGroupInfoPtr->GetName().isEmpty()){
		retVal += CreateRenameObjectQuery(collection, objectId, newGroupInfoPtr->GetName(), operationContextPtr);
	}
	
	if (useExternDelegate){
		imtauth::IUserGroupInfo::UserIds oldUserIds = imtauth::CUserGroupInfo::GetOwnUsers(*oldGroupInfoPtr);
		imtauth::IUserGroupInfo::UserIds newUserIds = imtauth::CUserGroupInfo::GetOwnUsers(*newGroupInfoPtr);
		const QSet<QByteArray> oldUserIdSet(oldUserIds.cbegin(), oldUserIds.cend());
		const QSet<QByteArray> newUserIdSet(newUserIds.cbegin(), newUserIds.cend());
		
		imtauth::IUserGroupInfo::UserIds addedUsers;
		imtauth::IUserGroupInfo::UserIds removedUsers;
		
		for (const QByteArray& userId : newUserIds){
			if (!oldUserIdSet.contains(userId)){
				addedUsers.append(userId);
			}
		}
		
		for (const QByteArray& userId : oldUserIds){
			if (!newUserIdSet.contains(userId)){
				removedUsers.append(userId);
			}
		}
		
		for (const QByteArray& userId : addedUsers){
			imtbase::IObjectCollection::DataPtr dataPtr;
			if (m_userCollectionCompPtr->GetObjectData(userId, dataPtr)){
				auto userInfoPtr = dynamic_cast<imtauth::IUserInfo*>(dataPtr.GetPtr());
				if (userInfoPtr != nullptr){
					if (!userInfoPtr->GetGroups().contains(objectId)){
						userInfoPtr->AddToGroup(objectId);

						imtbase::COperationContext userOperationContext;
						AddReferenceOperation(userOperationContext, operationContextPtr, "AddGroup", "GroupId", QT_TRANSLATE_NOOP("Attribute", "Group"), QByteArray(), objectId);
						retVal += m_userDatabaseDelegateCompPtr->CreateUpdateObjectQuery(*m_userCollectionCompPtr, userId, *userInfoPtr, &userOperationContext, false);
					}
				}
			}
		}
		
		for (const QByteArray& userId : removedUsers){
			imtbase::IObjectCollection::DataPtr dataPtr;
			if (m_userCollectionCompPtr->GetObjectData(userId, dataPtr)){
				auto userInfoPtr = dynamic_cast<imtauth::IUserInfo*>(dataPtr.GetPtr());
				if (userInfoPtr != nullptr){
					bool result = userInfoPtr->RemoveFromGroup(objectId);
					if (result){
						imtbase::COperationContext userOperationContext;
						AddReferenceOperation(userOperationContext, operationContextPtr, "RemoveGroup", "GroupId", QT_TRANSLATE_NOOP("Attribute", "Group"), objectId, QByteArray());
						retVal += m_userDatabaseDelegateCompPtr->CreateUpdateObjectQuery(*m_userCollectionCompPtr, userId, *userInfoPtr, &userOperationContext, false);
					}
				}
			}
		}
	}
	
	return retVal;
}


QByteArray CUserGroupDatabaseDelegateComp::CreateDeleteObjectsQuery(
			const imtbase::IObjectCollection& collection,
			const imtbase::ICollectionInfo::Ids& objectIds,
			const imtbase::IOperationContext* operationContextPtr) const
{
	QByteArray retVal = BaseClass::CreateDeleteObjectsQuery(collection, objectIds, operationContextPtr);
	if (retVal.isEmpty()){
		return retVal;
	}

	// Users and groups must not keep referencing the removed groups.
	const QByteArrayList groupIds(objectIds.cbegin(), objectIds.cend());

	iprm::CParamsSet userFilterParams;
	istd::TUniqueInterfacePtr<imtauth::CUserGroupFilter> groupFilterPtr = new imtauth::CUserGroupFilter();
	groupFilterPtr->SetGroupIds(groupIds);
	userFilterParams.SetEditableParameter(QByteArrayLiteral("GroupFilter"), groupFilterPtr.PopPtr(), true);

	retVal += CreateReferenceRemovalQuery<imtauth::IUserInfo>(
				*m_userCollectionCompPtr,
				*m_userDatabaseDelegateCompPtr,
				userFilterParams,
				imtbase::ICollectionInfo::Ids(),
				[&groupIds](imtauth::IUserInfo& userInfo){
					RemovedReferences removedReferences;
					for (const QByteArray& groupId : groupIds){
						if (userInfo.RemoveFromGroup(groupId)){
							removedReferences << RemovedReference{"RemoveGroup", "GroupId", QT_TRANSLATE_NOOP("Attribute", "Group"), groupId};
						}
					}
					return removedReferences;
				},
				operationContextPtr);

	iprm::CParamsSet groupFilterParams;
	SetFilterIds(groupFilterParams, s_parentFilterId, groupIds);

	retVal += CreateReferenceRemovalQuery<imtauth::IUserGroupInfo>(
				collection,
				*this,
				groupFilterParams,
				objectIds,
				[&groupIds](imtauth::IUserGroupInfo& groupInfo){
					RemovedReferences removedReferences;
					for (const QByteArray& groupId : groupIds){
						if (groupInfo.RemoveParentGroup(groupId)){
							removedReferences << RemovedReference{"RemoveParentGroup", "ParentGroupId", QT_TRANSLATE_NOOP("Attribute", "Parent Group"), groupId};
						}
					}
					return removedReferences;
				},
				operationContextPtr);

	return retVal;
}


bool CUserGroupDatabaseDelegateComp::SetCollectionItemMetaInfoFromRecord(const QSqlRecord& record, idoc::IDocumentMetaInfo& metaInfo) const
{
	if (!BaseClass::SetCollectionItemMetaInfoFromRecord(record, metaInfo)){
		return false;
	}

	if (record.contains(s_descriptionColumn)){
		metaInfo.SetMetaInfo(idoc::IDocumentMetaInfo::MIT_DESCRIPTION, record.value(s_descriptionColumn).toString());
	}

	return true;
}


// The description is stored only in the document, which holds the users of the group too: the database takes it out
QByteArray CUserGroupDatabaseDelegateComp::GetCustomColumnsQuery() const
{
	const QString value = IsSQLite() ? QStringLiteral(R"(json_extract(root."Document", '$.Description'))") : QStringLiteral(R"(root."Document"->>'Description')");

	return (value + QStringLiteral(R"( AS "%1")").arg(s_descriptionColumn)).toUtf8();
}


bool CUserGroupDatabaseDelegateComp::CreateCustomFilterConditions(const iprm::IParamsSet& filterParams, QStringList& conditions) const
{
	if (imtbase::HasParameterOfAnotherType<iprm::IIdParam>(filterParams, QByteArrayLiteral("ParentListFilter"))
				|| imtbase::HasParameterOfAnotherType<imtcol::IObjectIdFilter>(filterParams, s_roleFilterId)
				|| imtbase::HasParameterOfAnotherType<imtcol::IObjectIdFilter>(filterParams, s_parentFilterId))
	{
		return false;
	}

	const bool isSqlite = IsSQLite();

	const QByteArrayList roleIds = GetFilterIds(filterParams, s_roleFilterId);
	if (!roleIds.isEmpty()){
		conditions << CreateProductRolesContainAnyQuery(isSqlite, roleIds);
	}

	const QByteArrayList parentGroupIds = GetFilterIds(filterParams, s_parentFilterId);
	if (!parentGroupIds.isEmpty()){
		conditions << CreateArrayContainsAnyQuery(isSqlite, QStringLiteral("ParentGroups"), parentGroupIds);
	}

	iprm::TParamsPtr<iprm::IIdParam> idParamPtr(&filterParams, "ParentListFilter", false);
	if (idParamPtr.IsValid()){
		QByteArray targetId = idParamPtr->GetId();
		conditions << QStringLiteral(R"(
			NOT EXISTS (
				WITH RECURSIVE descendants AS (
					SELECT g."DocumentId"
					FROM "UserGroups" g
					WHERE g."DocumentId" = '%1'
					AND g."State" = 'Active'
				
					UNION ALL
					SELECT child."DocumentId"
					FROM "UserGroups" child
					JOIN descendants d
						ON coalesce(child."Document"->'ParentGroups', '[]'::jsonb)
							? (d."DocumentId")::text
					WHERE child."State" = 'Active'
				)
				SELECT 1
				FROM descendants d
				WHERE d."DocumentId" = root."DocumentId"
			)
					)").arg(imtdb::EscapeSql(QString::fromUtf8(targetId)));
	}

	return true;
}



} // namespace imtauthdb

