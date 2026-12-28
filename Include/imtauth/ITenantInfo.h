// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ACF includes
#include <iser/IObject.h>
#include <idoc/IDocumentMetaInfo.h>
#include <istd/TSmartPtr.h>

// Qt includes
#include <QList>


namespace imtauth
{


/**
	Interface for describing a tenant.
	\ingroup Tenant
*/
/**
	Get the well-known System-Tenant ID.
	The System-Tenant is the root tenant that is automatically created at server startup.
	All users implicitly belong to the System-Tenant.
*/
inline const QByteArray& GetSystemTenantId()
{
	static const QByteArray s_id = QByteArrayLiteral("00000000-0000-0000-0000-000000000001");
	return s_id;
}

class ITenantInfo: virtual public iser::IObject
{
public:
	enum MetaInfoTypes
	{
		MIT_TENANT_ID = idoc::IDocumentMetaInfo::MIT_USER + 200,
		MIT_TENANT_NAME,
		MIT_TENANT_DESCRIPTION,
		MIT_TENANT_IS_ACTIVE,
		MIT_TENANT_OWNER_ID,
		MIT_PARENT_TENANT_ID
	};

	/**
		Get tenant ID.
	*/
	virtual QByteArray GetTenantId() const = 0;

	/**
		Set tenant ID.
	*/
	virtual void SetTenantId(const QByteArray& tenantId) = 0;

	/**
		Get tenant name.
	*/
	virtual QString GetTenantName() const = 0;

	/**
		Set tenant name.
	*/
	virtual void SetTenantName(const QString& name) = 0;

	/**
		Get tenant description.
	*/
	virtual QString GetTenantDescription() const = 0;

	/**
		Set tenant description.
	*/
	virtual void SetTenantDescription(const QString& description) = 0;

	/**
		Get owner user ID.
	*/
	virtual QByteArray GetOwnerId() const = 0;

	/**
		Set owner user ID.
	*/
	virtual void SetOwnerId(const QByteArray& ownerId) = 0;

	/**
		Get creator user ID.
		The creator is permanently assigned when the tenant is first saved.
	*/
	virtual QByteArray GetCreatorId() const = 0;

	/**
		Set creator user ID.
		Should only be called once (immutable after first assignment).
	*/
	virtual void SetCreatorId(const QByteArray& creatorId) = 0;

	/**
		Check if tenant is active.
	*/
	virtual bool IsActive() const = 0;

	/**
	  Set active state.
	*/
	virtual void SetActive(bool isActive) = 0;

	/**
		Get created at timestamp.
	*/
	virtual QString GetCreatedAt() const = 0;

	/**
		Set created at timestamp.
	*/
	virtual void SetCreatedAt(const QString& createdAt) = 0;

	/**
		Get updated at timestamp.
	*/
	virtual QString GetUpdatedAt() const = 0;

	/**
		Set updated at timestamp.
	*/
	virtual void SetUpdatedAt(const QString& updatedAt) = 0;


	/**
		Get the list of permissions available for this tenant.
	*/
	virtual QByteArrayList GetTenantPermissions() const = 0;

	/**
		Set the list of permissions available for this tenant.
	*/
	virtual void SetTenantPermissions(const QByteArrayList& permissions) = 0;

	/**
		Get parent tenant ID.
		Empty if this is a top-level tenant or the System-Tenant.
	*/
	virtual QByteArray GetParentTenantId() const = 0;

	/**
		Set parent tenant ID.
	*/
	virtual void SetParentTenantId(const QByteArray& parentTenantId) = 0;

	/**
		Get the ID of the organization that set this one up for its partner.
		Its administrators choose the permission scope instead of the creator user, and give nothing its own scope lacks then.
		Its scope narrowed later does not narrow this one.
		Empty for every other organization. The organization is independent, unlike a sub-organization.
	*/
	virtual QByteArray GetCreatorTenantId() const = 0;

	/**
		Set the ID of the organization that set this one up. It is stored with a new organization and never changes afterwards.
	*/
	virtual void SetCreatorTenantId(const QByteArray& creatorTenantId) = 0;

	/**
		Get the icon of the organization, a round PNG image as base64.
		Empty if the organization has no icon.
		\sa OrganizationIcon::CreateIcon
	*/
	virtual QByteArray GetTenantIcon() const = 0;

	/**
		Set the icon of the organization, a round PNG image as base64.
	*/
	virtual void SetTenantIcon(const QByteArray& icon) = 0;
};


typedef istd::TUniqueInterfacePtr<ITenantInfo> ITenantInfoUniquePtr;
typedef istd::TSharedInterfacePtr<ITenantInfo> ITenantInfoSharedPtr;


} // namespace imtauth

