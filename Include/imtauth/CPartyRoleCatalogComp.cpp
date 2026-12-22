// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauth/CPartyRoleCatalogComp.h>


// Qt includes
#include <QtCore/QHash>
#include <QtCore/QUuid>

// ACF includes
#include <istd/CChangeNotifier.h>

// ImtCore includes
#include <imtauth/CollectionSelection.h>


namespace imtauth
{


using namespace CollectionSelection;


// protected methods

// reimplemented (icomp::CComponentBase)

void CPartyRoleCatalogComp::OnComponentCreated()
{
	BaseClass::OnComponentCreated();

	// The separator of the records of the templates is never part of the id of a system role
	for (int i = 0; i < m_systemRolesCompPtr.GetCount(); ++i){
		const IPartyRoleInfo* systemRolePtr = m_systemRolesCompPtr[i];
		if (systemRolePtr != nullptr && IsTemplateRecordId(systemRolePtr->GetRoleId())){
			SendErrorMessage(0, QStringLiteral("The id of the system role '%1' contains '@': its templates cannot be kept")
						.arg(QString::fromUtf8(systemRolePtr->GetRoleId())), "CPartyRoleCatalogComp");
		}
	}
}


// public methods

// reimplemented (imtauth::IPartyRoleCatalog)

PartyRoleInfoList CPartyRoleCatalogComp::GetRoles(const QByteArray& tenantId, bool includeArchived, bool* isReadPtr) const
{
	PartyRoleInfoList ownRoles;
	QHash<QByteArray, IPartyRoleInfoSharedPtr> templateRecords;
	bool isRead = true;
	if (!tenantId.isEmpty()){
		for (const QByteArray& id : SelectIds(*m_roleCollectionCompPtr, ColumnEquals("OwnerTenantId", tenantId), QByteArrayList(), &isRead)){
			IPartyRoleInfoUniquePtr rolePtr = ReadStoredRole(id);
			if (!rolePtr.IsValid()){
				isRead = false;

				continue;
			}

			if (rolePtr->GetOwnerTenantId() != tenantId){
				continue;
			}

			if (IsTemplateRecordId(id)){
				templateRecords.insert(id, IPartyRoleInfoSharedPtr::CreateFromUnique(std::move(rolePtr)));
			}
			else if (includeArchived || !rolePtr->IsArchived()){
				ownRoles.append(IPartyRoleInfoSharedPtr::CreateFromUnique(std::move(rolePtr)));
			}
		}
	}

	PartyRoleInfoList retVal;
	for (int i = 0; i < m_systemRolesCompPtr.GetCount(); ++i){
		const IPartyRoleInfo* systemRolePtr = m_systemRolesCompPtr[i];
		IPartyRoleInfoUniquePtr rolePtr = (systemRolePtr != nullptr) ? CopyRole(*systemRolePtr) : nullptr;
		if (!rolePtr.IsValid()){
			continue;
		}

		const IPartyRoleInfoSharedPtr templatePtr = templateRecords.value(GetTemplateRecordId(tenantId, rolePtr->GetRoleId()));
		if (templatePtr.IsValid()){
			rolePtr->SetTemplateProductId(templatePtr->GetTemplateProductId());
			rolePtr->SetGrantedRoleIds(templatePtr->GetGrantedRoleIds());
			rolePtr->SetTemplateAutoGiven(templatePtr->IsTemplateAutoGiven());
		}

		retVal.append(IPartyRoleInfoSharedPtr::CreateFromUnique(std::move(rolePtr)));
	}

	retVal += ownRoles;

	if (isReadPtr != nullptr){
		*isReadPtr = isRead;
	}

	return retVal;
}


IPartyRoleInfoUniquePtr CPartyRoleCatalogComp::GetRole(const QByteArray& roleId) const
{
	if (roleId.isEmpty()){
		return nullptr;
	}

	const IPartyRoleInfo* systemRolePtr = FindSystemRole(roleId);
	if (systemRolePtr != nullptr){
		return CopyRole(*systemRolePtr);
	}

	// The template of a system role is not a role
	if (IsTemplateRecordId(roleId)){
		return nullptr;
	}

	return ReadStoredRole(roleId);
}


IPartyRoleInfoUniquePtr CPartyRoleCatalogComp::GetTenantRole(const QByteArray& tenantId, const QByteArray& roleId) const
{
	if (tenantId.isEmpty() || roleId.isEmpty() || IsTemplateRecordId(roleId)){
		return nullptr;
	}

	const IPartyRoleInfo* systemRolePtr = FindSystemRole(roleId);
	if (systemRolePtr != nullptr){
		return CreateSystemRoleOfTenant(*systemRolePtr, tenantId);
	}

	IPartyRoleInfoUniquePtr rolePtr = ReadStoredRole(roleId);
	if (!rolePtr.IsValid() || rolePtr->GetOwnerTenantId() != tenantId){
		return nullptr;
	}

	return rolePtr;
}


bool CPartyRoleCatalogComp::SetRoleTemplate(
			const QByteArray& tenantId,
			const QByteArray& roleId,
			const QByteArray& productId,
			const QByteArrayList& grantedRoleIds,
			bool isAutoGiven,
			QString& errorMessage)
{
	QMutexLocker locker(&m_changeMutex);

	if (tenantId.isEmpty() || IsTemplateRecordId(roleId)){
		errorMessage = QStringLiteral("The role is not a role of the organization");

		return false;
	}

	IPartyRoleInfoUniquePtr rolePtr;
	bool isNew = false;
	const IPartyRoleInfo* systemRolePtr = FindSystemRole(roleId);
	if (systemRolePtr != nullptr){
		const QByteArray recordId = GetTemplateRecordId(tenantId, roleId);
		rolePtr = ReadStoredRole(recordId);
		isNew = !rolePtr.IsValid();
		if (isNew){
			rolePtr = CopyRole(*systemRolePtr);
			if (rolePtr.IsValid()){
				rolePtr->SetRoleId(recordId);
				rolePtr->SetOwnerTenantId(tenantId);
				rolePtr->SetArchived(false);
			}
		}
	}
	else{
		rolePtr = ReadStoredRole(roleId);
		if (rolePtr.IsValid() && rolePtr->GetOwnerTenantId() != tenantId){
			rolePtr.Reset();
		}
	}

	if (!rolePtr.IsValid()){
		errorMessage = QStringLiteral("The role is not a role of the organization");

		return false;
	}

	rolePtr->SetTemplateProductId(productId);
	rolePtr->SetGrantedRoleIds(grantedRoleIds);
	rolePtr->SetTemplateAutoGiven(isAutoGiven && !grantedRoleIds.isEmpty());
	if (!StoreRole(*rolePtr, isNew)){
		errorMessage = QStringLiteral("The template of the role could not be stored");

		return false;
	}

	return true;
}


QByteArray CPartyRoleCatalogComp::CreateRole(const IPartyRoleInfo& role, QString& errorMessage)
{
	QMutexLocker locker(&m_changeMutex);

	IPartyRoleInfoUniquePtr newRolePtr = CopyRole(role);
	if (!newRolePtr.IsValid()){
		errorMessage = QStringLiteral("The role could not be created");

		return QByteArray();
	}

	newRolePtr->SetRoleId(QUuid::createUuid().toByteArray(QUuid::WithoutBraces));
	newRolePtr->SetName(role.GetName().trimmed());
	newRolePtr->SetArchived(false);
	if (!CheckRole(*newRolePtr, errorMessage)){
		return QByteArray();
	}

	if (!StoreRole(*newRolePtr, true)){
		errorMessage = QStringLiteral("The role could not be stored");

		return QByteArray();
	}

	return newRolePtr->GetRoleId();
}


bool CPartyRoleCatalogComp::UpdateRole(const IPartyRoleInfo& role, QString& errorMessage)
{
	QMutexLocker locker(&m_changeMutex);

	IPartyRoleInfoUniquePtr storedRolePtr = IsTemplateRecordId(role.GetRoleId()) ? nullptr : ReadStoredRole(role.GetRoleId());
	IPartyRoleInfoUniquePtr changedRolePtr = CopyRole(role);
	if (!storedRolePtr.IsValid() || !changedRolePtr.IsValid() || storedRolePtr->GetOwnerTenantId() != role.GetOwnerTenantId()){
		errorMessage = QStringLiteral("The role is not a role of the organization");

		return false;
	}

	changedRolePtr->SetName(role.GetName().trimmed());
	changedRolePtr->SetArchived(storedRolePtr->IsArchived());
	if (!CheckRole(*changedRolePtr, errorMessage)){
		return false;
	}

	if (!StoreRole(*changedRolePtr, false)){
		errorMessage = QStringLiteral("The role could not be stored");

		return false;
	}

	return true;
}


bool CPartyRoleCatalogComp::SetRoleArchived(const QByteArray& tenantId, const QByteArray& roleId, bool isArchived, QString& errorMessage)
{
	QMutexLocker locker(&m_changeMutex);

	IPartyRoleInfoUniquePtr rolePtr = IsTemplateRecordId(roleId) ? nullptr : ReadStoredRole(roleId);
	if (!rolePtr.IsValid() || rolePtr->GetOwnerTenantId() != tenantId){
		errorMessage = QStringLiteral("The role is not a role of the organization");

		return false;
	}

	if (rolePtr->IsArchived() == isArchived){
		return true;
	}

	rolePtr->SetArchived(isArchived);
	if (!StoreRole(*rolePtr, false)){
		errorMessage = QStringLiteral("The role could not be stored");

		return false;
	}

	return true;
}


// private methods

QByteArray CPartyRoleCatalogComp::GetTemplateRecordId(const QByteArray& tenantId, const QByteArray& systemRoleId)
{
	return systemRoleId + '@' + tenantId;
}


bool CPartyRoleCatalogComp::IsTemplateRecordId(const QByteArray& id)
{
	return id.contains('@');
}


const IPartyRoleInfo* CPartyRoleCatalogComp::FindSystemRole(const QByteArray& roleId) const
{
	for (int i = 0; i < m_systemRolesCompPtr.GetCount(); ++i){
		const IPartyRoleInfo* systemRolePtr = m_systemRolesCompPtr[i];
		if (systemRolePtr != nullptr && systemRolePtr->GetRoleId() == roleId){
			return systemRolePtr;
		}
	}

	return nullptr;
}


IPartyRoleInfoUniquePtr CPartyRoleCatalogComp::CreateSystemRoleOfTenant(const IPartyRoleInfo& systemRole, const QByteArray& tenantId) const
{
	IPartyRoleInfoUniquePtr retVal = CopyRole(systemRole);
	if (!retVal.IsValid()){
		return nullptr;
	}

	IPartyRoleInfoUniquePtr templatePtr = ReadStoredRole(GetTemplateRecordId(tenantId, systemRole.GetRoleId()));
	if (templatePtr.IsValid() && templatePtr->GetOwnerTenantId() == tenantId){
		retVal->SetTemplateProductId(templatePtr->GetTemplateProductId());
		retVal->SetGrantedRoleIds(templatePtr->GetGrantedRoleIds());
		retVal->SetTemplateAutoGiven(templatePtr->IsTemplateAutoGiven());
	}

	return retVal;
}


IPartyRoleInfoUniquePtr CPartyRoleCatalogComp::CopyRole(const IPartyRoleInfo& role) const
{
	IPartyRoleInfoUniquePtr retVal = m_roleFactoryCompPtr.CreateInstance();
	if (!retVal.IsValid() || !retVal->CopyFrom(role)){
		return nullptr;
	}

	return retVal;
}


IPartyRoleInfoUniquePtr CPartyRoleCatalogComp::ReadStoredRole(const QByteArray& roleId) const
{
	imtbase::IObjectCollection::DataPtr dataPtr;
	if (roleId.isEmpty() || !m_roleCollectionCompPtr->GetObjectData(roleId, dataPtr)){
		return nullptr;
	}

	const IPartyRoleInfo* rolePtr = dynamic_cast<const IPartyRoleInfo*>(dataPtr.GetPtr());
	if (rolePtr == nullptr || rolePtr->GetRoleId() != roleId){
		return nullptr;
	}

	return CopyRole(*rolePtr);
}


bool CPartyRoleCatalogComp::StoreRole(const IPartyRoleInfo& role, bool isNew)
{
	istd::CChangeNotifier changeNotifier(this);

	if (isNew){
		return !m_roleCollectionCompPtr->InsertNewObject("PartyRole", role.GetName(), role.GetDescription(), &role, role.GetRoleId()).isEmpty();
	}

	return m_roleCollectionCompPtr->SetObjectData(role.GetRoleId(), role);
}


bool CPartyRoleCatalogComp::CheckRole(const IPartyRoleInfo& role, QString& errorMessage) const
{
	const QByteArray ownerTenantId = role.GetOwnerTenantId();
	if (ownerTenantId.isEmpty()){
		errorMessage = QStringLiteral("A role belongs to an organization");

		return false;
	}

	if (role.GetName().isEmpty()){
		errorMessage = QStringLiteral("A role needs a name");

		return false;
	}

	if ((role.GetApplicability() & IPartyRoleInfo::RA_ANY) == 0){
		errorMessage = QStringLiteral("A role is used for a party, for a link or for both");

		return false;
	}

	const QByteArray pairedRoleId = role.GetPairedRoleId();
	if (!pairedRoleId.isEmpty() && pairedRoleId != role.GetRoleId()){
		IPartyRoleInfoUniquePtr pairedRolePtr = GetRole(pairedRoleId);
		if (!pairedRolePtr.IsValid() || (!pairedRolePtr->GetOwnerTenantId().isEmpty() && pairedRolePtr->GetOwnerTenantId() != ownerTenantId)){
			errorMessage = QStringLiteral("The paired role is not available to the organization");

			return false;
		}
	}

	// The names of the roles an organization sees are unique, ignoring the case
	bool isRead = false;
	const PartyRoleInfoList roles = GetRoles(ownerTenantId, true, &isRead);
	if (!isRead){
		errorMessage = QStringLiteral("The roles of the organization could not be read");

		return false;
	}

	for (const IPartyRoleInfoSharedPtr& otherRolePtr : roles){
		if (otherRolePtr->GetRoleId() != role.GetRoleId() && otherRolePtr->GetName().compare(role.GetName(), Qt::CaseInsensitive) == 0){
			errorMessage = QStringLiteral("A role with this name already exists");

			return false;
		}
	}

	return true;
}


} // namespace imtauth


