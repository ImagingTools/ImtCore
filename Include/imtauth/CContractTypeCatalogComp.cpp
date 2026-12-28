// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauth/CContractTypeCatalogComp.h>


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

void CContractTypeCatalogComp::OnComponentCreated()
{
	BaseClass::OnComponentCreated();

	// The separator of the records of the roles is never part of the id of a system type
	for (int i = 0; i < m_systemTypesCompPtr.GetCount(); ++i){
		const IContractTypeInfo* systemTypePtr = m_systemTypesCompPtr[i];
		if (systemTypePtr != nullptr && IsRolesRecordId(systemTypePtr->GetTypeId())){
			SendErrorMessage(0, QStringLiteral("The id of the system type '%1' contains '@': the roles the organizations set for it cannot be kept")
						.arg(QString::fromUtf8(systemTypePtr->GetTypeId())), "CContractTypeCatalogComp");
		}
	}
}


// public methods

// reimplemented (imtauth::IContractTypeCatalog)

ContractTypeInfoList CContractTypeCatalogComp::GetTypes(const QByteArray& tenantId, bool includeArchived, bool* isReadPtr) const
{
	ContractTypeInfoList ownTypes;
	QHash<QByteArray, IContractTypeInfoSharedPtr> rolesRecords;
	bool isRead = true;
	if (!tenantId.isEmpty()){
		for (const QByteArray& id : SelectIds(*m_typeCollectionCompPtr, ColumnEquals("OwnerTenantId", tenantId), QByteArrayList(), &isRead)){
			IContractTypeInfoUniquePtr typePtr = ReadStoredType(id);
			if (!typePtr.IsValid()){
				isRead = false;

				continue;
			}

			if (typePtr->GetOwnerTenantId() != tenantId){
				continue;
			}

			if (IsRolesRecordId(id)){
				rolesRecords.insert(id, IContractTypeInfoSharedPtr::CreateFromUnique(std::move(typePtr)));
			}
			else if (includeArchived || !typePtr->IsArchived()){
				ownTypes.append(IContractTypeInfoSharedPtr::CreateFromUnique(std::move(typePtr)));
			}
		}
	}

	ContractTypeInfoList retVal;
	for (int i = 0; i < m_systemTypesCompPtr.GetCount(); ++i){
		const IContractTypeInfo* systemTypePtr = m_systemTypesCompPtr[i];
		if (systemTypePtr == nullptr){
			continue;
		}

		const IContractTypeInfoSharedPtr recordPtr = rolesRecords.value(GetRolesRecordId(tenantId, systemTypePtr->GetTypeId()));
		IContractTypeInfoUniquePtr typePtr = CreateSystemTypeOfTenant(*systemTypePtr, recordPtr.GetPtr());
		if (typePtr.IsValid()){
			retVal.append(IContractTypeInfoSharedPtr::CreateFromUnique(std::move(typePtr)));
		}
	}

	retVal += ownTypes;

	if (isReadPtr != nullptr){
		*isReadPtr = isRead;
	}

	return retVal;
}


IContractTypeInfoUniquePtr CContractTypeCatalogComp::GetType(const QByteArray& typeId) const
{
	if (typeId.isEmpty()){
		return nullptr;
	}

	const IContractTypeInfo* systemTypePtr = FindSystemType(typeId);
	if (systemTypePtr != nullptr){
		return CopyType(*systemTypePtr);
	}

	// The roles an organization set for a system type are not a type
	if (IsRolesRecordId(typeId)){
		return nullptr;
	}

	return ReadStoredType(typeId);
}


IContractTypeInfoUniquePtr CContractTypeCatalogComp::GetTenantType(const QByteArray& tenantId, const QByteArray& typeId) const
{
	if (tenantId.isEmpty() || typeId.isEmpty() || IsRolesRecordId(typeId)){
		return nullptr;
	}

	const IContractTypeInfo* systemTypePtr = FindSystemType(typeId);
	if (systemTypePtr != nullptr){
		IContractTypeInfoUniquePtr recordPtr = ReadStoredType(GetRolesRecordId(tenantId, typeId));
		const bool isOwnRecord = recordPtr.IsValid() && recordPtr->GetOwnerTenantId() == tenantId;

		return CreateSystemTypeOfTenant(*systemTypePtr, isOwnRecord ? recordPtr.GetPtr() : nullptr);
	}

	IContractTypeInfoUniquePtr typePtr = ReadStoredType(typeId);
	if (!typePtr.IsValid() || typePtr->GetOwnerTenantId() != tenantId){
		return nullptr;
	}

	return typePtr;
}


bool CContractTypeCatalogComp::SetTypeRoles(
			const QByteArray& tenantId,
			const QByteArray& typeId,
			const IContractInfo::RoleSlots& roleSlots,
			const QByteArray& starRoleId,
			QString& errorMessage)
{
	QMutexLocker locker(&m_changeMutex);

	const IContractTypeInfo* systemTypePtr = FindSystemType(typeId);
	if (tenantId.isEmpty() || systemTypePtr == nullptr){
		errorMessage = QStringLiteral("An organization sets its own roles of the parties for a system type only");

		return false;
	}

	const QByteArray recordId = GetRolesRecordId(tenantId, typeId);
	IContractTypeInfoUniquePtr storedRecordPtr = ReadStoredType(recordId);
	const bool isStored = storedRecordPtr.IsValid();

	// The roles of the system type need no record
	const QByteArray effectiveStarRoleId = (systemTypePtr->GetLinkScheme() == IContractTypeInfo::LS_STAR) ? starRoleId : systemTypePtr->GetStarRoleId();
	if (roleSlots == systemTypePtr->GetRoleSlots() && effectiveStarRoleId == systemTypePtr->GetStarRoleId()){
		istd::CChangeNotifier changeNotifier(this);

		if (isStored && !m_typeCollectionCompPtr->RemoveElements({recordId})){
			errorMessage = QStringLiteral("The roles of the parties could not be stored");

			return false;
		}

		return true;
	}

	IContractTypeInfoUniquePtr recordPtr = CopyType(*systemTypePtr);
	if (!recordPtr.IsValid()){
		errorMessage = QStringLiteral("The roles of the parties could not be stored");

		return false;
	}

	recordPtr->SetTypeId(recordId);
	recordPtr->SetOwnerTenantId(tenantId);
	recordPtr->SetArchived(false);
	recordPtr->SetRoleSlots(roleSlots);
	recordPtr->SetStarRoleId(effectiveStarRoleId);
	recordPtr->SetAllocationTemplates(IContractTypeInfo::AllocationTemplates());
	if (!CheckRoles(*recordPtr, tenantId, errorMessage)){
		return false;
	}

	if (!StoreType(*recordPtr, !isStored)){
		errorMessage = QStringLiteral("The roles of the parties could not be stored");

		return false;
	}

	return true;
}


bool CContractTypeCatalogComp::ResetTypeRoles(const QByteArray& tenantId, const QByteArray& typeId, QString& errorMessage)
{
	const IContractTypeInfo* systemTypePtr = FindSystemType(typeId);
	if (systemTypePtr == nullptr){
		errorMessage = QStringLiteral("An organization sets its own roles of the parties for a system type only");

		return false;
	}

	return SetTypeRoles(tenantId, typeId, systemTypePtr->GetRoleSlots(), systemTypePtr->GetStarRoleId(), errorMessage);
}


QByteArray CContractTypeCatalogComp::CreateType(const IContractTypeInfo& type, QString& errorMessage)
{
	QMutexLocker locker(&m_changeMutex);

	IContractTypeInfoUniquePtr newTypePtr = CopyType(type);
	if (!newTypePtr.IsValid()){
		errorMessage = QStringLiteral("The type could not be created");

		return QByteArray();
	}

	newTypePtr->SetTypeId(QUuid::createUuid().toByteArray(QUuid::WithoutBraces));
	newTypePtr->SetName(type.GetName().trimmed());
	newTypePtr->SetArchived(false);
	if (!CheckType(*newTypePtr, errorMessage)){
		return QByteArray();
	}

	if (!StoreType(*newTypePtr, true)){
		errorMessage = QStringLiteral("The type could not be stored");

		return QByteArray();
	}

	return newTypePtr->GetTypeId();
}


bool CContractTypeCatalogComp::UpdateType(const IContractTypeInfo& type, QString& errorMessage)
{
	QMutexLocker locker(&m_changeMutex);

	// The roles an organization set for a system type are changed as roles only
	IContractTypeInfoUniquePtr storedTypePtr = IsRolesRecordId(type.GetTypeId()) ? nullptr : ReadStoredType(type.GetTypeId());
	IContractTypeInfoUniquePtr changedTypePtr = CopyType(type);
	if (!storedTypePtr.IsValid() || !changedTypePtr.IsValid() || storedTypePtr->GetOwnerTenantId() != type.GetOwnerTenantId()){
		errorMessage = QStringLiteral("The type is not a type of the organization");

		return false;
	}

	changedTypePtr->SetName(type.GetName().trimmed());
	changedTypePtr->SetArchived(storedTypePtr->IsArchived());
	if (!CheckType(*changedTypePtr, errorMessage)){
		return false;
	}

	if (!StoreType(*changedTypePtr, false)){
		errorMessage = QStringLiteral("The type could not be stored");

		return false;
	}

	return true;
}


bool CContractTypeCatalogComp::SetTypeArchived(const QByteArray& tenantId, const QByteArray& typeId, bool isArchived, QString& errorMessage)
{
	QMutexLocker locker(&m_changeMutex);

	IContractTypeInfoUniquePtr typePtr = IsRolesRecordId(typeId) ? nullptr : ReadStoredType(typeId);
	if (!typePtr.IsValid() || typePtr->GetOwnerTenantId() != tenantId){
		errorMessage = QStringLiteral("The type is not a type of the organization");

		return false;
	}

	if (typePtr->IsArchived() == isArchived){
		return true;
	}

	typePtr->SetArchived(isArchived);
	if (!StoreType(*typePtr, false)){
		errorMessage = QStringLiteral("The type could not be stored");

		return false;
	}

	return true;
}


// private methods

QByteArray CContractTypeCatalogComp::GetRolesRecordId(const QByteArray& tenantId, const QByteArray& systemTypeId)
{
	return systemTypeId + '@' + tenantId;
}


bool CContractTypeCatalogComp::IsRolesRecordId(const QByteArray& id)
{
	return id.contains('@');
}


const IContractTypeInfo* CContractTypeCatalogComp::FindSystemType(const QByteArray& typeId) const
{
	for (int i = 0; i < m_systemTypesCompPtr.GetCount(); ++i){
		const IContractTypeInfo* systemTypePtr = m_systemTypesCompPtr[i];
		if (systemTypePtr != nullptr && systemTypePtr->GetTypeId() == typeId){
			return systemTypePtr;
		}
	}

	return nullptr;
}


IContractTypeInfoUniquePtr CContractTypeCatalogComp::CreateSystemTypeOfTenant(const IContractTypeInfo& systemType, const IContractTypeInfo* recordPtr) const
{
	IContractTypeInfoUniquePtr retVal = CopyType(systemType);
	if (!retVal.IsValid() || recordPtr == nullptr){
		return retVal;
	}

	const IContractInfo::RoleSlots roleSlots = recordPtr->GetRoleSlots();
	retVal->SetRoleSlots(roleSlots);
	retVal->SetStarRoleId(recordPtr->GetStarRoleId());

	// The permissions the system type suggests between its roles stay between the roles the organization kept
	QByteArrayList slotRoleIds;
	for (const IContractInfo::RoleSlot& slot : roleSlots){
		slotRoleIds.append(slot.roleId);
	}

	IContractTypeInfo::AllocationTemplates allocationTemplates;
	for (const IContractTypeInfo::AllocationTemplate& allocationTemplate : systemType.GetAllocationTemplates()){
		if (slotRoleIds.contains(allocationTemplate.grantorRoleId) && slotRoleIds.contains(allocationTemplate.granteeRoleId)){
			allocationTemplates.append(allocationTemplate);
		}
	}

	retVal->SetAllocationTemplates(allocationTemplates);

	return retVal;
}


IContractTypeInfoUniquePtr CContractTypeCatalogComp::CopyType(const IContractTypeInfo& type) const
{
	IContractTypeInfoUniquePtr retVal = m_typeFactoryCompPtr.CreateInstance();
	if (!retVal.IsValid() || !retVal->CopyFrom(type)){
		return nullptr;
	}

	return retVal;
}


IContractTypeInfoUniquePtr CContractTypeCatalogComp::ReadStoredType(const QByteArray& typeId) const
{
	imtbase::IObjectCollection::DataPtr dataPtr;
	if (typeId.isEmpty() || !m_typeCollectionCompPtr->GetObjectData(typeId, dataPtr)){
		return nullptr;
	}

	const IContractTypeInfo* typePtr = dynamic_cast<const IContractTypeInfo*>(dataPtr.GetPtr());
	if (typePtr == nullptr || typePtr->GetTypeId() != typeId){
		return nullptr;
	}

	return CopyType(*typePtr);
}


bool CContractTypeCatalogComp::StoreType(const IContractTypeInfo& type, bool isNew)
{
	istd::CChangeNotifier changeNotifier(this);

	if (isNew){
		return !m_typeCollectionCompPtr->InsertNewObject("ContractType", type.GetName(), type.GetDescription(), &type, type.GetTypeId()).isEmpty();
	}

	return m_typeCollectionCompPtr->SetObjectData(type.GetTypeId(), type);
}


bool CContractTypeCatalogComp::CheckType(const IContractTypeInfo& type, QString& errorMessage) const
{
	const QByteArray ownerTenantId = type.GetOwnerTenantId();
	if (ownerTenantId.isEmpty()){
		errorMessage = QStringLiteral("A type belongs to an organization");

		return false;
	}

	if (type.GetName().isEmpty()){
		errorMessage = QStringLiteral("Enter the name of the type");

		return false;
	}

	if (type.GetTermDays() < 0 || type.GetRenewalPeriodDays() < 0 || type.GetRenewalNoticeDays() < 0
				|| type.GetTerminationNoticeDays() < 0){
		errorMessage = QStringLiteral("The periods of a type cannot be negative");

		return false;
	}

	if (type.IsAutoRenew() && type.GetRenewalPeriodDays() <= 0){
		errorMessage = QStringLiteral("Enter the renewal period: the contracts of this type are renewed automatically");

		return false;
	}

	// The renewal of a shorter period could never be stopped in time
	if (type.IsAutoRenew() && type.GetRenewalNoticeDays() >= type.GetRenewalPeriodDays()){
		errorMessage = QStringLiteral("The renewal must be stopped fewer days before the end than the renewal period (%1 days)").arg(type.GetRenewalPeriodDays());

		return false;
	}

	if (!CheckRoles(type, ownerTenantId, errorMessage)){
		return false;
	}

	QByteArrayList slotRoleIds;
	for (const IContractInfo::RoleSlot& slot : type.GetRoleSlots()){
		slotRoleIds.append(slot.roleId);
	}

	for (const IContractTypeInfo::AllocationTemplate& allocationTemplate : type.GetAllocationTemplates()){
		if (!slotRoleIds.contains(allocationTemplate.grantorRoleId) || !slotRoleIds.contains(allocationTemplate.granteeRoleId)
					|| allocationTemplate.productId.isEmpty() || allocationTemplate.permissionIds.isEmpty()){
			errorMessage = QStringLiteral("A template of permissions links two roles of the type and names a product and permissions");

			return false;
		}
	}

	bool isRead = false;
	const ContractTypeInfoList types = GetTypes(ownerTenantId, true, &isRead);
	if (!isRead){
		errorMessage = QStringLiteral("The types of the organization could not be read");

		return false;
	}

	for (const IContractTypeInfoSharedPtr& otherTypePtr : types){
		if (otherTypePtr->GetTypeId() != type.GetTypeId() && otherTypePtr->GetName().compare(type.GetName(), Qt::CaseInsensitive) == 0){
			errorMessage = QStringLiteral("A type with this name already exists");

			return false;
		}
	}

	return true;
}


bool CContractTypeCatalogComp::CheckRoles(const IContractTypeInfo& type, const QByteArray& tenantId, QString& errorMessage) const
{
	QByteArrayList slotRoleIds;
	for (const IContractInfo::RoleSlot& slot : type.GetRoleSlots()){
		if (slotRoleIds.contains(slot.roleId)){
			errorMessage = QStringLiteral("A role can be added to a type only once");

			return false;
		}

		slotRoleIds.append(slot.roleId);

		if (!IsRoleAvailable(slot.roleId, tenantId)){
			errorMessage = QStringLiteral("The role '%1' is not available to the organization").arg(QString::fromUtf8(slot.roleId));

			return false;
		}

		if (slot.minCount < 0 || slot.maxCount < 0 || (slot.maxCount > 0 && slot.maxCount < slot.minCount)){
			errorMessage = QStringLiteral("The slot of the role '%1' has wrong limits").arg(QString::fromUtf8(slot.roleId));

			return false;
		}
	}

	if (type.GetLinkScheme() == IContractTypeInfo::LS_STAR && !slotRoleIds.contains(type.GetStarRoleId())){
		errorMessage = QStringLiteral("The central role must be one of the roles of the type");

		return false;
	}

	return true;
}


bool CContractTypeCatalogComp::IsRoleAvailable(const QByteArray& roleId, const QByteArray& tenantId) const
{
	IPartyRoleInfoUniquePtr rolePtr = m_roleCatalogCompPtr->GetRole(roleId);
	if (!rolePtr.IsValid()){
		return false;
	}

	return (rolePtr->GetOwnerTenantId().isEmpty() || rolePtr->GetOwnerTenantId() == tenantId) && (rolePtr->GetApplicability() & IPartyRoleInfo::RA_PARTY) != 0;
}


} // namespace imtauth


