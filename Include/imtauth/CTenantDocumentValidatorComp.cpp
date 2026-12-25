// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauth/CTenantDocumentValidatorComp.h>


// Qt includes
#include <QtCore/QSet>

// ACF includes
#include <iprm/CIdParam.h>
#include <iprm/CParamsSet.h>
#include <iprm/CTextParam.h>

// ImtCore includes
#include <imtauth/ITenantInfo.h>
#include <imtauth/imtauth.h>
#include <imtbase/IOperationContext.h>
#include <imtdoc/imtdoc.h>


namespace imtauth
{


namespace
{


bool HasSameScope(const QByteArrayList& currentPermissions, const QByteArrayList& newPermissions)
{
	return QSet<QByteArray>(currentPermissions.cbegin(), currentPermissions.cend()) == QSet<QByteArray>(newPermissions.cbegin(), newPermissions.cend());
}


bool CheckScopeLimit(
			const imtbase::IObjectCollection& tenants,
			const QByteArray& limitingTenantId,
			const QByteArrayList& permissions,
			bool isParent,
			QString& errorMessage)
{
	imtbase::IObjectCollection::DataPtr dataPtr;
	const ITenantInfo* limitingTenantPtr = tenants.GetObjectData(limitingTenantId, dataPtr) ? dynamic_cast<const ITenantInfo*>(dataPtr.GetPtr()) : nullptr;
	if (limitingTenantPtr == nullptr){
		errorMessage = isParent ? QStringLiteral("The parent organization does not exist")
					: QStringLiteral("The organization that set this one up could not be read. Try again.");
		return false;
	}

	const QByteArrayList allowed = limitingTenantPtr->GetTenantPermissions();
	for (const QByteArray& permission : permissions){
		if (!HasPermission(allowed, permission, false)){
			errorMessage = isParent ? QStringLiteral("Permission '%1' is not available to the parent organization").arg(QString::fromUtf8(permission))
						: QStringLiteral("Permission '%1' is not available to the organization that set this one up").arg(QString::fromUtf8(permission));
			return false;
		}
	}

	return true;
}


} // namespace


bool IsTenantPermissionScopeChangeAllowed(
			const QByteArray& creatorId,
			const QByteArray& ownerId,
			const QByteArray& parentTenantId,
			const QByteArray& creatorTenantId,
			const QByteArrayList& currentPermissions,
			const QByteArrayList& newPermissions,
			const QByteArray& userId,
			bool isSuperuser)
{
	if (HasSameScope(currentPermissions, newPermissions)){
		return true;
	}

	return IsTenantPermissionScopeEditor(creatorId, ownerId, parentTenantId, creatorTenantId, userId, isSuperuser);
}


bool CTenantDocumentValidatorComp::ValidateDocumentData(
			const istd::IChangeable& document,
			QString& errorMessage,
			const iprm::IParamsSet* validationParams,
			const imtbase::IOperationContext* operationContextPtr) const
{
	const QByteArray objectId = imtdoc::GetObjectIdFromParams(validationParams);

	const imtauth::ITenantInfo* tenantInfo = dynamic_cast<const imtauth::ITenantInfo*>(&document);
	if (tenantInfo == nullptr){
		errorMessage = QStringLiteral("Invalid document type for tenant validation");
		return false;
	}

	const QString tenantName = tenantInfo->GetTenantName().trimmed();
	if (tenantName.isEmpty()){
		errorMessage = QStringLiteral("Organization name must be specified");
		return false;
	}

	if (!m_tenantCollectionCompPtr.IsValid()){
		errorMessage = QStringLiteral("Tenant collection is not configured");
		return false;
	}

	const QByteArrayList documentPermissions = tenantInfo->GetTenantPermissions();
	const imtauth::ITenantInfo* storedTenantInfoPtr = nullptr;
	imtbase::IObjectCollection::DataPtr storedDataPtr;
	if (!objectId.isEmpty()){
		if (!m_tenantCollectionCompPtr->GetObjectData(objectId, storedDataPtr)){
			errorMessage = QStringLiteral("The stored organization could not be loaded");
			return false;
		}

		storedTenantInfoPtr = dynamic_cast<const imtauth::ITenantInfo*>(storedDataPtr.GetPtr());
		if (storedTenantInfoPtr == nullptr){
			errorMessage = QStringLiteral("Invalid stored organization for tenant validation");
			return false;
		}

		const QByteArrayList storedPermissionList = storedTenantInfoPtr->GetTenantPermissions();
		const QByteArray userId = operationContextPtr != nullptr ? operationContextPtr->GetOperationOwnerId().id : QByteArray();
		if (!IsTenantPermissionScopeChangeAllowed(
					storedTenantInfoPtr->GetCreatorId(),
					storedTenantInfoPtr->GetOwnerId(),
					storedTenantInfoPtr->GetParentTenantId(),
					storedTenantInfoPtr->GetCreatorTenantId(),
					storedPermissionList,
					documentPermissions,
					userId,
					IsSuperuser(userId))){
			errorMessage = QStringLiteral("Only the creator of the organization, the owner of a sub-organization or the superuser can change its permissions");
			return false;
		}

		// Undo and redo may restore an older scope. The stored creator bounds a change, even for the superuser.
		const QByteArray creatorTenantId = storedTenantInfoPtr->GetCreatorTenantId();
		if (!creatorTenantId.isEmpty() && !HasSameScope(storedPermissionList, documentPermissions)
					&& !CheckScopeLimit(*m_tenantCollectionCompPtr, creatorTenantId, documentPermissions, false, errorMessage)){
			return false;
		}
	}

	iprm::CParamsSet filterParams;

	iprm::CTextParam tenantNameParam;
	tenantNameParam.SetText(tenantName);
	filterParams.SetEditableParameter("TenantName", &tenantNameParam);

	iprm::CIdParam excludedTenantIdParam;
	if (!objectId.isEmpty()){
		excludedTenantIdParam.SetId(objectId);
		filterParams.SetEditableParameter("ExcludedTenantId", &excludedTenantIdParam);
	}

	const imtbase::ICollectionInfo::Ids foundIds = m_tenantCollectionCompPtr->GetElementIds(0, 1, &filterParams);
	if (!foundIds.isEmpty()){
		errorMessage = QStringLiteral("An organization with the same name already exists");
		return false;
	}

	// The parent may have been narrowed since the scope was edited
	const QByteArray parentTenantId = storedTenantInfoPtr != nullptr ? storedTenantInfoPtr->GetParentTenantId() : tenantInfo->GetParentTenantId();
	return parentTenantId.isEmpty() || CheckScopeLimit(*m_tenantCollectionCompPtr, parentTenantId, documentPermissions, true, errorMessage);
}


// private methods

bool CTenantDocumentValidatorComp::IsSuperuser(const QByteArray& userId) const
{
	if (userId.isEmpty() || !m_userCollectionCompPtr.IsValid()){
		return false;
	}

	imtbase::IObjectCollection::DataPtr userDataPtr;
	if (!m_userCollectionCompPtr->GetObjectData(userId, userDataPtr)){
		return false;
	}

	const IUserInfo* userInfoPtr = dynamic_cast<const IUserInfo*>(userDataPtr.GetPtr());

	return (userInfoPtr != nullptr) && userInfoPtr->IsAdmin();
}


} // namespace imtauth
