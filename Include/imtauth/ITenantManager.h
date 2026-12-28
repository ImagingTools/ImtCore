// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ACF includes
#include <istd/IChangeable.h>

// ImtCore includes
#include <imtauth/ITenantInfo.h>


namespace imtauth
{


class ITenantManager: virtual public istd::IChangeable
{
public:
	virtual QByteArrayList GetTenantIds() const = 0;
	/**
		The organization, or an invalid pointer when there is none or it could not be read.
		\param isReadPtr [optional] False when the storage could not be read: an invalid pointer then says nothing.
			A remote storage that refuses the request (HTTP 403) has answered: there is no organization for its caller.
	*/
	virtual ITenantInfoUniquePtr GetTenant(const QByteArray& tenantId, bool* isReadPtr = nullptr) const = 0;
	/**
		Ids of the organizations the user owns or created.
		\param isReadPtr [optional] False when the storage could not be read completely, so the list may miss some.
	*/
	virtual QByteArrayList GetOwnedOrCreatedTenantIds(const QByteArray& userId, bool* isReadPtr = nullptr) const = 0;
	/**
		Ids of the direct sub-organizations of an organization.
		\param isReadPtr [optional] False when the storage could not be read completely, so the list may miss some.
	*/
	virtual QByteArrayList GetChildTenantIds(const QByteArray& tenantId, bool* isReadPtr = nullptr) const = 0;
	/**
		Ids of the organizations with the name, ignoring the case and the surrounding spaces.
	*/
	virtual QByteArrayList FindTenantIdsByName(const QString& tenantName) const = 0;
	virtual QByteArrayList GetTenantPermissions(const QByteArray& tenantId) const = 0;
	/**
		Create an organization. A sub-organization of \c parentTenantId gets the default scope reduced to the scope of its parent.
		\param creatorId The user who creates it and alone edits its permission scope; the owner when empty.
	*/
	virtual QByteArray CreateTenant(
				const QString& tenantName,
				const QString& description = QString(),
				const QByteArray& ownerId = QByteArray(),
				const QByteArray& creatorId = QByteArray(),
				const QByteArray& parentTenantId = QByteArray()) = 0;
	/**
		Create an independent organization that another one sets up for its partner. The scope is taken as given, the caller checks it.
		\param tenantId The ID of the new organization; generated when empty.
		\param ownerId The administrator of the partner. The owner counts as the creator too, so nobody of the other organization
			keeps a personal access to the new one.
		\param creatorTenantId The organization that sets it up and chooses its permission scope.
	*/
	virtual QByteArray CreatePartnerTenant(
				const QByteArray& tenantId,
				const QString& tenantName,
				const QString& description,
				const QByteArray& ownerId,
				const QByteArray& creatorTenantId,
				const QByteArrayList& permissions) = 0;

	/**
		Tell that the ID belonged to an organization that was removed. Such an ID is never given again, so a request that repeats
		it can only fail. An implementation that does not know the removed organizations names none.
		\param isReadPtr	[optional] False when the storage could not be read, so the answer is not known.
	*/
	virtual bool IsRemovedTenantId(const QByteArray& /*tenantId*/, bool* isReadPtr = nullptr) const
	{
		if (isReadPtr != nullptr){
			*isReadPtr = true;
		}

		return false;
	}

	virtual bool RemoveTenant(const QByteArray& tenantId) = 0;
	virtual bool UpdateTenant(const QByteArray& tenantId, const QString& tenantName, const QString& description, const QByteArray& ownerId = QByteArray(), bool updateOwner = false) = 0;
	virtual bool SetTenantActive(const QByteArray& tenantId, bool isActive) = 0;

	/**
		Set the permission scope of an organization and narrow the scopes of all its sub-organizations to it.
	*/
	virtual bool SetTenantPermissions(const QByteArray& tenantId, const QByteArrayList& permissions) = 0;

	/**
		Report a successful write of the organization itself separately from the result of the cascade.
		An implementation that stores everything together reports the same result for both.
	*/
	virtual bool SetTenantPermissionsWithStatus(const QByteArray& tenantId, const QByteArrayList& permissions, bool& rootStored)
	{
		rootStored = SetTenantPermissions(tenantId, permissions);

		return rootStored;
	}

	/**
		Get the System-Tenant ID.
		Returns the well-known System-Tenant ID constant.
	*/
	virtual QByteArray GetSystemTenantId() const = 0;

	/**
		Ensure the System-Tenant exists.
		Creates the System-Tenant if it does not already exist.
		Should be called during server bootstrap/initialization.
		\return true if the System-Tenant exists or was successfully created.
	*/
	virtual bool EnsureSystemTenant() = 0;

	/**
		Create the first organization of a server that has no organization besides the System-Tenant.
		A root organization that was removed is not created again.
		\param tenantId The ID of the root organization, the same in every call.
		\param isCreated True if this call created it.
		\return False if there is no root organization with this ID: the server has other organizations, it was removed,
			the organizations could not be read or stored, or the implementation does not support it (default).
	*/
	virtual bool EnsureRootTenant(
				const QByteArray& /*tenantId*/,
				const QString& /*tenantName*/,
				const QByteArray& /*ownerId*/,
				const QByteArrayList& /*permissions*/,
				bool& isCreated)
	{
		isCreated = false;

		return false;
	}
};


} // namespace imtauth
