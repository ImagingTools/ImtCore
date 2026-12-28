// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ACF includes
#include <istd/IChangeable.h>

// Qt includes
#include <QtCore/QByteArray>
#include <QtCore/QByteArrayList>
#include <QtCore/QSet>


namespace imtauth
{


/**
	Interface for managing tenant-entity bindings.
	Provides add/remove/query operations for the TenantEntityBindings table
	without exposing internal collection mechanics.

	\ingroup TenantMembership
*/
class ITenantEntityBindingManager: virtual public istd::IChangeable
{
public:
	/**
		Add a binding between a tenant and an entity.
		Idempotent — duplicate bindings are ignored.
		\return true if binding was added (or already existed).
	*/
	virtual bool AddBinding(const QByteArray& tenantId, const QByteArray& entityType, const QByteArray& entityId) = 0;

	/**
		Remove all bindings for a given tenant + entity.
		\return true if removal succeeded (or no binding existed).
	*/
	virtual bool RemoveBinding(const QByteArray& tenantId, const QByteArray& entityType, const QByteArray& entityId) = 0;

	/**
		Remove all bindings for a given entity across all tenants.
		\return true if removal succeeded.
	*/
	virtual bool RemoveAllBindingsForEntity(const QByteArray& entityType, const QByteArray& entityId) = 0;

	/**
		Remove all bindings for a given tenant + entity type.
		\return true if removal succeeded.
	*/
	virtual bool RemoveAllBindingsForTenant(const QByteArray& tenantId, const QByteArray& entityType) = 0;

	/**
		Check if a binding exists.
		\param isReadPtr [optional] False when the bindings could not be read, so false says nothing.
	*/
	virtual bool HasBinding(const QByteArray& tenantId, const QByteArray& entityType, const QByteArray& entityId, bool* isReadPtr = nullptr) const = 0;

	/**
		Get which of the entities are bound to the tenant, or to any organization if \a tenantId is empty
		(\see HasOrganizationBinding), all at once.
		\return False when the bindings could not be read, so a missing entity says nothing.
	*/
	virtual bool FindBoundEntityIds(
				const QByteArray& tenantId,
				const QByteArray& entityType,
				const QByteArrayList& entityIds,
				QSet<QByteArray>& boundIds) const = 0;

	/**
		Get all entity IDs of a given type bound to a tenant.
	*/
	virtual QByteArrayList GetEntityIds(const QByteArray& tenantId, const QByteArray& entityType) const = 0;

	/**
		Get the tenants an entity is bound to.
	*/
	virtual QByteArrayList GetTenantIds(const QByteArray& entityType, const QByteArray& entityId) const = 0;

	/**
		Returns true if the entity is bound to an organization, i.e. it does not belong to the space outside of organizations.
		A binding to a user (imtbase::TT_USER) is not an organization binding.
		\param isReadPtr [optional] False when the bindings could not be read, so false says nothing.
	*/
	virtual bool HasOrganizationBinding(const QByteArray& entityType, const QByteArray& entityId, bool* isReadPtr = nullptr) const = 0;
};


} // namespace imtauth
