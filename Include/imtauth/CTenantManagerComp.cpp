// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauth/CTenantManagerComp.h>


// Qt includes
#include <QtCore/QDateTime>
#include <QtCore/QUuid>

// ACF includes
#include <istd/CChangeNotifier.h>
#include <iprm/CIdParam.h>
#include <iprm/CParamsSet.h>
#include <ilog/CMessageContainer.h>

// ImtCore includes
#include <imtauth/ITenantInfo.h>
#include <imtauth/imtauth.h>
#include <imtauth/TenantEvents.h>
#include <imtbase/imtbase.h>
#include <imtbase/CComplexCollectionFilter.h>
#include <imtauth/CollectionSelection.h>


namespace imtauth
{


// public methods

// reimplemented (imtauth::ITenantManager)

QByteArrayList CTenantManagerComp::GetTenantIds() const
{
	QByteArrayList result;

	if (!m_tenantCollectionCompPtr.IsValid()){
		SendErrorMessage(0, "Tenant collection not configured", "CTenantManagerComp");
		return result;
	}

	return m_tenantCollectionCompPtr->GetElementIds();
}


ITenantInfoUniquePtr CTenantManagerComp::GetTenant(const QByteArray& tenantId, bool* isReadPtr) const
{
	if (isReadPtr != nullptr){
		*isReadPtr = false;
	}

	if (!m_tenantCollectionCompPtr.IsValid() || !m_tenantFactoryCompPtr.IsValid()){
		SendErrorMessage(0, "Tenant collection or factory not configured", "CTenantManagerComp");
		return nullptr;
	}

	if (!imtbase::isValidUuid(tenantId)){
		SendErrorMessage(0, QStringLiteral("Invalid tenant id '%1'").arg(tenantId), QStringLiteral("CTenantManagerComp"));
		if (isReadPtr != nullptr){
			*isReadPtr = true;
		}
		return nullptr;
	}

	imtbase::IObjectCollection::DataPtr dataPtr;
	if (!m_tenantCollectionCompPtr->GetObjectData(tenantId, dataPtr)){
		// Only an organization the collection reports as absent is not there; a collection may ignore the filter
		if (isReadPtr != nullptr){
			bool isRead = false;
			const QByteArrayList ids = CollectionSelection::SelectIds(*m_tenantCollectionCompPtr, CollectionSelection::ColumnEquals("Id", tenantId), QByteArrayList(), &isRead);
			*isReadPtr = isRead && !ids.contains(tenantId);
		}
		return nullptr;
	}

	const ITenantInfo* tenantPtr = dynamic_cast<const ITenantInfo*>(dataPtr.GetPtr());
	if (tenantPtr == nullptr){
		return nullptr;
	}

	ITenantInfoUniquePtr clonedTenant = m_tenantFactoryCompPtr.CreateInstance();
	if (!clonedTenant.IsValid()){
		return nullptr;
	}

	if (!clonedTenant->CopyFrom(*tenantPtr)){
		return nullptr;
	}

	if (isReadPtr != nullptr){
		*isReadPtr = true;
	}

	return clonedTenant;
}


QByteArrayList CTenantManagerComp::GetOwnedOrCreatedTenantIds(const QByteArray& userId, bool* isReadPtr) const
{
	QByteArrayList retVal;
	if (isReadPtr != nullptr){
		*isReadPtr = m_tenantCollectionCompPtr.IsValid();
	}

	if (!m_tenantCollectionCompPtr.IsValid()){
		return retVal;
	}

	// A collection that does not know the filter returns every organization
	bool isRead = true;
	for (const QByteArray& candidateId : CollectionSelection::SelectIds(*m_tenantCollectionCompPtr, CollectionSelection::AnyColumnEquals("OwnerId", "CreatorId", userId), QByteArrayList(), &isRead)){
		ITenantInfoUniquePtr candidatePtr = GetTenant(candidateId);
		if (!candidatePtr.IsValid()){
			isRead = false;
		}
		else if (candidatePtr->GetOwnerId() == userId || candidatePtr->GetCreatorId() == userId){
			retVal.append(candidateId);
		}
	}

	if (isReadPtr != nullptr){
		*isReadPtr = isRead;
	}

	return retVal;
}


QByteArrayList CTenantManagerComp::GetChildTenantIds(const QByteArray& tenantId, bool* isReadPtr) const
{
	QByteArrayList retVal;
	if (isReadPtr != nullptr){
		*isReadPtr = m_tenantCollectionCompPtr.IsValid();
	}

	if (!m_tenantCollectionCompPtr.IsValid() || tenantId.isEmpty()){
		return retVal;
	}

	iprm::CIdParam parentTenantParam;
	parentTenantParam.SetId(tenantId);

	iprm::CParamsSet filterParams;
	filterParams.SetEditableParameter("ParentTenantId", &parentTenantParam);

	// A collection that does not know the filter returns every organization
	ilog::CMessageContainer readErrors;
	bool isRead = true;
	for (const QByteArray& candidateId : m_tenantCollectionCompPtr->GetElementIds(0, -1, &filterParams, &readErrors)){
		ITenantInfoUniquePtr candidatePtr = GetTenant(candidateId);
		if (!candidatePtr.IsValid()){
			isRead = false;
		}
		else if (candidatePtr->GetParentTenantId() == tenantId){
			retVal.append(candidateId);
		}
	}

	if (isReadPtr != nullptr){
		*isReadPtr = isRead && readErrors.GetWorstCategory() < istd::IInformationProvider::IC_ERROR;
	}

	return retVal;
}


QByteArrayList CTenantManagerComp::FindTenantIdsByName(const QString& tenantName) const
{
	QByteArrayList retVal;
	const QString name = tenantName.trimmed();
	if (!m_tenantCollectionCompPtr.IsValid() || name.isEmpty()){
		return retVal;
	}

	// The case-insensitive match of the database selects the candidates, the comparison below decides; SQLite ignores the case of ASCII letters only.
	// A semicolon does not reach a selection query unchanged and a backslash escapes in LIKE, so the candidates match the longest part without them.
	QString candidatePart;
	QString part;
	for (const QChar character : name + QChar(';')){
		if (character == QChar(';') || character == QChar('\\')){
			if (part.size() > candidatePart.size()){
				candidatePart = part;
			}
			part.clear();
		}
		else{
			part.append(character);
		}
	}

	imtbase::IComplexCollectionFilter::FilterExpression filterExpr;
	filterExpr.fieldFilters << imtbase::IComplexCollectionFilter::FieldFilter("Name", candidatePart, imtbase::IComplexCollectionFilter::FO_CONTAINS);

	imtbase::CComplexCollectionFilter complexFilter;
	complexFilter.SetFilterExpression(filterExpr);

	iprm::CParamsSet filterParams;
	if (!candidatePart.isEmpty()){
		filterParams.SetEditableParameter("ComplexFilter", &complexFilter);
	}

	for (const QByteArray& candidateId : m_tenantCollectionCompPtr->GetElementIds(0, -1, &filterParams)){
		ITenantInfoUniquePtr candidatePtr = GetTenant(candidateId);
		if (candidatePtr.IsValid() && candidatePtr->GetTenantName().trimmed().compare(name, Qt::CaseInsensitive) == 0){
			retVal.append(candidateId);
		}
	}

	return retVal;
}


QByteArrayList CTenantManagerComp::GetTenantPermissions(const QByteArray& tenantId) const
{
	ITenantInfoUniquePtr tenantPtr = GetTenant(tenantId);
	if (!tenantPtr.IsValid()){
		return QByteArrayList();
	}

	return tenantPtr->GetTenantPermissions();
}


QByteArray CTenantManagerComp::CreateTenant(
			const QString& tenantName,
			const QString& description,
			const QByteArray& ownerId,
			const QByteArray& creatorId,
			const QByteArray& parentTenantId)
{
	ITenantInfoUniquePtr tenantPtr = m_tenantFactoryCompPtr.IsValid() ? m_tenantFactoryCompPtr.CreateInstance() : ITenantInfoUniquePtr();
	if (!tenantPtr.IsValid()){
		SendErrorMessage(0, "Failed to create tenant object", "CTenantManagerComp");
		return QByteArray();
	}

	tenantPtr->SetTenantId(QUuid::createUuid().toByteArray(QUuid::WithoutBraces));
	tenantPtr->SetTenantName(tenantName);
	tenantPtr->SetTenantDescription(description);
	tenantPtr->SetOwnerId(ownerId);
	tenantPtr->SetCreatorId(creatorId.isEmpty() ? ownerId : creatorId);
	tenantPtr->SetParentTenantId(parentTenantId);

	// Grant the tenant a default set of permissions that its roles are allowed to
	// use. Roles created within a tenant context may only reference permissions
	// present in this set (see CRoleDocumentValidatorComp); without a default set
	// a fresh tenant could not grant its roles any RBAC permission at all.
	static const QByteArrayList defaultTenantPermissions = {
		QByteArrayLiteral("/Administration/Users/ViewPage"), QByteArrayLiteral("/Administration/Users/View"), QByteArrayLiteral("/Administration/Users/Edit/Add"),
		QByteArrayLiteral("/Administration/Users/Edit/Change"), QByteArrayLiteral("/Administration/Users/Edit/Remove"),
		QByteArrayLiteral("/Administration/Roles/ViewPage"), QByteArrayLiteral("/Administration/Roles/View"), QByteArrayLiteral("/Administration/Roles/Edit/Add"),
		QByteArrayLiteral("/Administration/Roles/Edit/Change"), QByteArrayLiteral("/Administration/Roles/Edit/Remove"),
		QByteArrayLiteral("/Administration/Groups/ViewPage"), QByteArrayLiteral("/Administration/Groups/View"), QByteArrayLiteral("/Administration/Groups/Edit/Add"),
		QByteArrayLiteral("/Administration/Groups/Edit/Change"), QByteArrayLiteral("/Administration/Groups/Edit/Remove"),
		QByteArrayLiteral("/Administration/Users/Revisions/View"), QByteArrayLiteral("/Administration/Roles/Revisions/View"), QByteArrayLiteral("/Administration/Groups/Revisions/View"),
		// The organization configures its AI assistant itself (page Administration/Assistant of the products that have it)
		QByteArrayLiteral("/Administration/Assistant/ViewPage"), QByteArrayLiteral("/Administration/Assistant/View"), QByteArrayLiteral("/Administration/Assistant/Edit"),
		// Roll back the change sets of other users (each user can roll back the own ones)
		QByteArrayLiteral("/Administration/Assistant/RollbackAny")
	};
	tenantPtr->SetTenantPermissions(parentTenantId.isEmpty()
				? defaultTenantPermissions
				: RestrictPermissions(defaultTenantPermissions, GetTenantPermissions(parentTenantId)));

	return InsertTenant(*tenantPtr);
}


QByteArray CTenantManagerComp::CreatePartnerTenant(
			const QByteArray& tenantId,
			const QString& tenantName,
			const QString& description,
			const QByteArray& ownerId,
			const QByteArray& creatorTenantId,
			const QByteArrayList& permissions)
{
	ITenantInfoUniquePtr tenantPtr = m_tenantFactoryCompPtr.IsValid() ? m_tenantFactoryCompPtr.CreateInstance() : ITenantInfoUniquePtr();
	if (!tenantPtr.IsValid()){
		SendErrorMessage(0, QStringLiteral("Failed to create tenant object"), QStringLiteral("CTenantManagerComp"));
		return QByteArray();
	}

	if (ownerId.isEmpty() || creatorTenantId.isEmpty()){
		SendErrorMessage(0, QStringLiteral("A partner organization needs an owner and the organization that sets it up"), QStringLiteral("CTenantManagerComp"));
		return QByteArray();
	}

	const QUuid id = tenantId.isEmpty() ? QUuid::createUuid() : QUuid(tenantId);
	if (id.isNull() || !m_tenantCollectionCompPtr.IsValid()){
		return QByteArray();
	}

	const QByteArray canonicalId = id.toByteArray(QUuid::WithoutBraces);
	if (canonicalId == GetSystemTenantId() || canonicalId == creatorTenantId){
		return QByteArray();
	}

	if (!tenantId.isEmpty()){
		bool isRead = false;
		if (IsRemovedTenantId(canonicalId, &isRead) || !isRead){
			return QByteArray();
		}
	}

	tenantPtr->SetTenantId(canonicalId);
	tenantPtr->SetTenantName(tenantName);
	tenantPtr->SetTenantDescription(description);
	tenantPtr->SetOwnerId(ownerId);
	tenantPtr->SetCreatorId(ownerId);
	tenantPtr->SetCreatorTenantId(creatorTenantId);
	tenantPtr->SetTenantPermissions(permissions);

	return InsertTenant(*tenantPtr);
}


bool CTenantManagerComp::IsRemovedTenantId(const QByteArray& tenantId, bool* isReadPtr) const
{
	bool isRead = false;
	bool& isReadResult = isReadPtr != nullptr ? *isReadPtr : isRead;
	isReadResult = false;

	const QUuid id(tenantId);
	if (id.isNull()){
		isReadResult = true;

		return false;
	}

	// The ID of an organization that is still there is taken, but not removed
	const QByteArray canonicalId = id.toByteArray(QUuid::WithoutBraces);
	const ITenantInfoUniquePtr tenantPtr = GetTenant(canonicalId, &isReadResult);
	if (!isReadResult || tenantPtr.IsValid()){
		return false;
	}

	iprm::CIdParam reservedIdParam;
	reservedIdParam.SetId(canonicalId);
	iprm::CParamsSet filterParams;
	filterParams.SetEditableParameter("ReservedTenantId", &reservedIdParam);

	// A collection without reserved IDs ignores the parameter and lists its organizations, and this one is not among them
	ilog::CMessageContainer readErrors;
	const QByteArrayList reservedIds = m_tenantCollectionCompPtr->GetElementIds(0, -1, &filterParams, &readErrors);
	if (readErrors.GetWorstCategory() >= istd::IInformationProvider::IC_ERROR){
		isReadResult = false;

		return false;
	}

	if (reservedIds.contains(canonicalId)){
		return true;
	}

	// Cover older databases and collections without a reservation table. A surviving partner still names its creator.
	const QByteArrayList partnerIds = CollectionSelection::SelectIds(
				*m_tenantCollectionCompPtr,
				CollectionSelection::ColumnEquals("CreatorTenantId", canonicalId),
				{QByteArrayLiteral("CreatorTenantId")},
				&isReadResult);
	for (const QByteArray& partnerId : partnerIds){
		const ITenantInfoUniquePtr partnerPtr = GetTenant(partnerId);
		if (!partnerPtr.IsValid()){
			isReadResult = false;

			return false;
		}

		if (QUuid(partnerPtr->GetCreatorTenantId()) == id){
			return true;
		}
	}

	return false;
}


bool CTenantManagerComp::RemoveTenant(const QByteArray& tenantId)
{
	if (!m_tenantCollectionCompPtr.IsValid()){
		SendErrorMessage(0, "Tenant collection not configured", "CTenantManagerComp");
		return false;
	}

	istd::CChangeNotifier changeNotifier(this);

	if (!m_tenantCollectionCompPtr->RemoveElements({tenantId})){
		SendErrorMessage(0, QStringLiteral("Failed to remove tenant '%1'").arg(tenantId), "CTenantManagerComp");
		return false;
	}

	SendInfoMessage(0, QStringLiteral("Removed tenant '%1'").arg(tenantId), "CTenantManagerComp");

	return true;
}


bool CTenantManagerComp::UpdateTenant(const QByteArray& tenantId, const QString& tenantName, const QString& description, const QByteArray& ownerId, bool updateOwner)
{
	if (!m_tenantCollectionCompPtr.IsValid()){
		SendErrorMessage(0, "Tenant collection not configured", "CTenantManagerComp");
		return false;
	}

	imtbase::IObjectCollection::DataPtr dataPtr;
	if (!m_tenantCollectionCompPtr->GetObjectData(tenantId, dataPtr)){
		SendErrorMessage(0, QStringLiteral("Tenant '%1' not found").arg(tenantId), "CTenantManagerComp");
		return false;
	}

	ITenantInfo* tenantPtr = dynamic_cast<ITenantInfo*>(dataPtr.GetPtr());
	if (tenantPtr == nullptr){
		SendErrorMessage(0, "Invalid tenant object", "CTenantManagerComp");
		return false;
	}

	istd::CChangeNotifier changeNotifier(this);

	const QByteArray previousOwnerId = tenantPtr->GetOwnerId();

	tenantPtr->SetTenantName(tenantName);
	tenantPtr->SetTenantDescription(description);
	if (updateOwner){
		tenantPtr->SetOwnerId(ownerId);
	}
	tenantPtr->SetUpdatedAt(QDateTime::currentDateTimeUtc().toString(Qt::ISODate));

	if (!m_tenantCollectionCompPtr->SetObjectData(tenantId, *tenantPtr)){
		SendErrorMessage(0, QStringLiteral("Failed to update tenant '%1'").arg(tenantId), "CTenantManagerComp");
		return false;
	}

	if (updateOwner && previousOwnerId != ownerId){
		TenantEvent::Publish(this, {
					{TenantEvent::s_type, TenantEvent::s_ownershipTransferred},
					{TenantEvent::s_tenantId, tenantId},
					{TenantEvent::s_previousOwnerId, previousOwnerId},
					{TenantEvent::s_ownerId, ownerId}});
	}

	SendInfoMessage(0, QStringLiteral("Updated tenant '%1'").arg(tenantId), "CTenantManagerComp");

	return true;
}


bool CTenantManagerComp::SetTenantActive(const QByteArray& tenantId, bool isActive)
{
	if (!m_tenantCollectionCompPtr.IsValid()){
		SendErrorMessage(0, "Tenant collection not configured", "CTenantManagerComp");
		return false;
	}

	imtbase::IObjectCollection::DataPtr dataPtr;
	if (!m_tenantCollectionCompPtr->GetObjectData(tenantId, dataPtr)){
		SendErrorMessage(0, QStringLiteral("Tenant '%1' not found").arg(tenantId), "CTenantManagerComp");
		return false;
	}

	ITenantInfo* tenantPtr = dynamic_cast<ITenantInfo*>(dataPtr.GetPtr());
	if (tenantPtr == nullptr){
		SendErrorMessage(0, "Invalid tenant object", "CTenantManagerComp");
		return false;
	}

	istd::CChangeNotifier changeNotifier(this);

	tenantPtr->SetActive(isActive);
	tenantPtr->SetUpdatedAt(QDateTime::currentDateTimeUtc().toString(Qt::ISODate));

	if (!m_tenantCollectionCompPtr->SetObjectData(tenantId, *tenantPtr)){
		SendErrorMessage(0, QStringLiteral("Failed to set tenant '%1' active state").arg(tenantId), "CTenantManagerComp");
		return false;
	}

	SendInfoMessage(0, QStringLiteral("Set tenant '%1' active=%2").arg(tenantId, QString::number(isActive)), QStringLiteral("CTenantManagerComp"));

	return true;
}


bool CTenantManagerComp::SetTenantPermissions(const QByteArray& tenantId, const QByteArrayList& permissions)
{
	bool rootStored = false;

	return SetTenantPermissionsWithStatus(tenantId, permissions, rootStored);
}


bool CTenantManagerComp::SetTenantPermissionsWithStatus(const QByteArray& tenantId, const QByteArrayList& permissions, bool& rootStored)
{
	rootStored = false;
	QSet<QByteArray> visitedTenantIds;

	ITenantInfoUniquePtr tenantPtr = GetTenant(tenantId);

	return tenantPtr.IsValid() && SetTenantPermissionsTree(*tenantPtr, permissions, visitedTenantIds, &rootStored);
}


bool CTenantManagerComp::EnsureSystemTenant()
{
	if (!m_tenantCollectionCompPtr.IsValid() || !m_tenantFactoryCompPtr.IsValid()){
		SendErrorMessage(0, "Tenant collection or factory not configured", "CTenantManagerComp");
		return false;
	}

	QByteArray systemTenantId = imtauth::GetSystemTenantId();

	// Check if System-Tenant already exists
	ITenantInfoUniquePtr existingTenant = GetTenant(systemTenantId);
	if (existingTenant.IsValid()){
		SendInfoMessage(0, "System-Tenant already exists", "CTenantManagerComp");
		return true;
	}

	// Create the System-Tenant
	istd::CChangeNotifier changeNotifier(this);

	ITenantInfoUniquePtr tenantPtr = m_tenantFactoryCompPtr.CreateInstance();
	if (!tenantPtr.IsValid()){
		SendErrorMessage(0, "Failed to create System-Tenant object", "CTenantManagerComp");
		return false;
	}

	QString now = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);

	tenantPtr->SetTenantId(systemTenantId);
	tenantPtr->SetTenantName(QStringLiteral("System"));
	tenantPtr->SetTenantDescription(QStringLiteral("Root system tenant"));
	tenantPtr->SetActive(true);
	tenantPtr->SetCreatedAt(now);
	tenantPtr->SetUpdatedAt(now);

	QByteArray retVal = m_tenantCollectionCompPtr->InsertNewObject("Tenant", QStringLiteral("System"), QStringLiteral("Root system tenant"), tenantPtr.GetPtr(), systemTenantId);
	if (retVal.isEmpty()){
		SendErrorMessage(0, "Failed to store System-Tenant in collection", "CTenantManagerComp");
		return false;
	}

	SendInfoMessage(0, "System-Tenant created successfully", "CTenantManagerComp");

	return true;
}


QByteArray CTenantManagerComp::GetSystemTenantId() const
{
	return imtauth::GetSystemTenantId();
}


bool CTenantManagerComp::EnsureRootTenant(
			const QByteArray& tenantId,
			const QString& tenantName,
			const QByteArray& ownerId,
			const QByteArrayList& permissions,
			bool& isCreated)
{
	isCreated = false;

	if (!m_tenantCollectionCompPtr.IsValid() || !m_tenantFactoryCompPtr.IsValid() || tenantName.isEmpty()){
		return false;
	}

	// A storage that could not be read says nothing about its organizations: nothing is created then
	bool isRead = false;
	const ITenantInfoUniquePtr existingPtr = GetTenant(tenantId, &isRead);
	if (existingPtr.IsValid()){
		// A partner may have been created with a supplied ID. It is never the root of a product.
		return existingPtr->GetParentTenantId().isEmpty() && existingPtr->GetCreatorTenantId().isEmpty();
	}

	if (!isRead){
		return false;
	}

	// The System-Tenant and one more are enough to know that the server is in use
	ilog::CMessageContainer readErrors;
	const QByteArrayList storedIds = m_tenantCollectionCompPtr->GetElementIds(0, 2, nullptr, &readErrors);
	if (readErrors.GetWorstCategory() >= istd::IInformationProvider::IC_ERROR){
		return false;
	}

	const QByteArray systemTenantId = GetSystemTenantId();
	for (const QByteArray& storedId : storedIds){
		if (storedId != systemTenantId){
			return false;
		}
	}

	if (IsRemovedTenantId(tenantId, &isRead) || !isRead){
		return false;
	}

	ITenantInfoUniquePtr tenantPtr = m_tenantFactoryCompPtr.CreateInstance();
	if (!tenantPtr.IsValid()){
		SendErrorMessage(0, QStringLiteral("Failed to create tenant object"), QStringLiteral("CTenantManagerComp"));

		return false;
	}

	tenantPtr->SetTenantId(tenantId);
	tenantPtr->SetTenantName(tenantName);
	tenantPtr->SetOwnerId(ownerId);
	tenantPtr->SetCreatorId(ownerId);
	tenantPtr->SetTenantPermissions(permissions);

	isCreated = !InsertTenant(*tenantPtr).isEmpty();

	return isCreated;
}


// private methods

QByteArray CTenantManagerComp::InsertTenant(ITenantInfo& tenant)
{
	if (!m_tenantCollectionCompPtr.IsValid()){
		SendErrorMessage(0, QStringLiteral("Tenant collection not configured"), QStringLiteral("CTenantManagerComp"));
		return QByteArray();
	}

	const QString now = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
	tenant.SetActive(true);
	tenant.SetCreatedAt(now);
	tenant.SetUpdatedAt(now);

	istd::CChangeNotifier changeNotifier(this);

	const QByteArray tenantId = tenant.GetTenantId();
	const QByteArray storedId = m_tenantCollectionCompPtr->InsertNewObject(
				QByteArrayLiteral("Tenant"),
				tenant.GetTenantName(),
				tenant.GetTenantDescription(),
				&tenant,
				tenantId);
	if (storedId.isEmpty()){
		SendErrorMessage(0, QStringLiteral("Failed to store tenant in collection"), QStringLiteral("CTenantManagerComp"));
		return QByteArray();
	}

	SendInfoMessage(0, QStringLiteral("Created tenant '%1' (id: %2)").arg(tenant.GetTenantName(), tenantId), QStringLiteral("CTenantManagerComp"));

	return tenantId;
}


bool CTenantManagerComp::SetTenantPermissionsTree(ITenantInfo& tenant, const QByteArrayList& permissions, QSet<QByteArray>& visitedTenantIds, bool* storedPtr)
{
	const QByteArray tenantId = tenant.GetTenantId();
	visitedTenantIds.insert(tenantId);

	istd::CChangeNotifier changeNotifier(this);

	if (tenant.GetTenantPermissions() != permissions){
		tenant.SetTenantPermissions(permissions);
		tenant.SetUpdatedAt(QDateTime::currentDateTimeUtc().toString(Qt::ISODate));

		if (!m_tenantCollectionCompPtr->SetObjectData(tenantId, tenant)){
			SendErrorMessage(0, QStringLiteral("Failed to set the permissions of tenant '%1'").arg(QString::fromUtf8(tenantId)), "CTenantManagerComp");
			return false;
		}
	}

	if (storedPtr != nullptr){
		*storedPtr = true;
	}

	// Even an unchanged root may have a descendant left to repair after a failed cascade.
	bool isRead = false;
	const QByteArrayList children = GetChildTenantIds(tenantId, &isRead);
	if (!isRead){
		return false;
	}

	bool retVal = true;
	for (const QByteArray& childTenantId : children){
		if (visitedTenantIds.contains(childTenantId)){
			continue;
		}

		ITenantInfoUniquePtr childPtr = GetTenant(childTenantId);
		if (!childPtr.IsValid() || childPtr->GetParentTenantId() != tenantId){
			retVal = false;

			continue;
		}

		const QByteArrayList restrictedPermissions = RestrictPermissions(childPtr->GetTenantPermissions(), permissions);
		retVal = SetTenantPermissionsTree(*childPtr, restrictedPermissions, visitedTenantIds) && retVal;
	}

	return retVal;
}


} // namespace imtauth
