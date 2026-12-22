// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ACF includes
#include <iser/ISerializable.h>

// Qt includes
#include <QtCore/QByteArrayList>

// ImtCore includes
#include <imtbase/TenantType.h>
#include <imtauth/IDocumentShareInfo.h>


namespace imtauth
{


/**
	Tenant filter mode: Include returns items belonging to the tenant,
	Exclude returns items NOT belonging to the tenant.
*/
enum TenantFilterMode
{
	TFM_INCLUDE = 0,
	TFM_EXCLUDE = 1
};


/**
	Which documents the filter selects with respect to document sharing.
	SS_OWN: documents of the tenant (default).
	SS_ALL: documents of the tenant and documents shared with it.
	SS_INCOMING: only documents shared with the tenant.
	SS_OUTGOING: only documents of the tenant shared with other tenants.
	SS_ACCESSIBLE: every document the tenant may access: its own, the ones of no tenant and the ones shared with it.
*/
enum SharingScope
{
	SS_OWN = 0,
	SS_ALL,
	SS_INCOMING,
	SS_OUTGOING,
	SS_ACCESSIBLE
};


/**
	Key of the pair of an owner organization and a contract under which documents are shared.
*/
inline QByteArray MakeShareKey(const QByteArray& ownerTenantId, const QByteArray& contractId)
{
	return ownerTenantId + '/' + contractId;
}


/**
	The owner of the keys of the personal documents of the users: no organization has this ID.
*/
inline const QByteArray s_userShareOwner = QByteArrayLiteral("@user");


/**
	Key of a contract with people under which its users give their personal documents: one key for all of them, however
	many they are. It selects only the shares of documents of a personal space.
*/
inline QByteArray MakeUserShareKey(const QByteArray& contractId)
{
	return MakeShareKey(s_userShareOwner, contractId);
}


class ITenantFilterParam: virtual public iser::ISerializable
{
public:
	virtual QByteArray GetTenantId() const = 0;
	virtual void SetTenantId(const QByteArray& tenantId) = 0;

	/**
		Kind of the tenant: an organization, or a user outside of any organization.
		A user filter without a tenant ID selects every personal space: everything not bound to an organization.
	*/
	virtual imtbase::TenantType GetTenantType() const = 0;
	virtual void SetTenantType(imtbase::TenantType tenantType) = 0;

	virtual TenantFilterMode GetFilterMode() const = 0;
	virtual void SetFilterMode(TenantFilterMode mode) = 0;

	virtual SharingScope GetSharingScope() const = 0;
	virtual void SetSharingScope(SharingScope scope) = 0;

	/**
		Lowest access level a share must grant to select a document shared with the tenant.
	*/
	virtual IDocumentShareInfo::AccessLevel GetMinimumAccessLevel() const = 0;
	virtual void SetMinimumAccessLevel(IDocumentShareInfo::AccessLevel accessLevel) = 0;

	/**
		Highest access level the filter gives to the system documents (imtbase::TT_SYSTEM) in the scopes \c SS_ALL and
		\c SS_ACCESSIBLE: \c DAL_VIEW for everyone, \c DAL_OWNER for the superuser. Below \c DAL_EDIT the removed system
		documents are not selected at all.
	*/
	virtual IDocumentShareInfo::AccessLevel GetSystemDocumentsAccessLevel() const = 0;
	virtual void SetSystemDocumentsAccessLevel(IDocumentShareInfo::AccessLevel accessLevel) = 0;

	/**
		Groups of the requesting user. A share restricted to target groups selects the document
		only for members of these groups, and only while the restriction is enabled.
	*/
	virtual QByteArrayList GetUserGroupIds() const = 0;
	virtual bool IsGroupRestrictionEnabled() const = 0;
	virtual void SetUserGroupIds(const QByteArrayList& groupIds, bool restrictionEnabled) = 0;

	/**
		Organizations whose shares are effective for the tenant, i.e. the ones it currently has an active relationship with.
		While the restriction is enabled a document shared by any other organization is not selected.
	*/
	virtual QByteArrayList GetShareOwnerTenantIds() const = 0;
	virtual bool IsShareOwnerRestrictionEnabled() const = 0;
	virtual void SetShareOwnerTenantIds(const QByteArrayList& tenantIds, bool restrictionEnabled) = 0;

	/**
		The pairs of an owner organization and a contract whose shares are effective for the tenant now,
		as "<ownerTenantId>/<contractId>" (\see imtauth::MakeShareKey).
		While the restriction is enabled a document shared under any other pair is not selected.
		It takes the place of the restriction by the share owners when both are enabled.
	*/
	virtual QByteArrayList GetEffectiveShareKeys() const = 0;
	virtual bool IsShareKeyRestrictionEnabled() const = 0;
	virtual void SetEffectiveShareKeys(const QByteArrayList& shareKeys, bool restrictionEnabled) = 0;

	/**
		The user may distribute the documents the tenant received: they see the ones not given to any group yet.
		Without the group restriction every received document is seen anyway.
	*/
	virtual bool IsShareDistributor() const = 0;
	virtual void SetShareDistributor(bool isDistributor) = 0;

	/**
		The pairs of an owner organization and a contract (\see MakeShareKey) whose shares following the decision of the tenant
		for the contract (IDocumentShareInfo::DDM_CONTRACT_DEFAULT) the user sees.
	*/
	virtual QByteArrayList GetDefaultDistributedShareKeys() const = 0;
	virtual void SetDefaultDistributedShareKeys(const QByteArrayList& shareKeys) = 0;

	/**
		Revision of the document shares (IDocumentShareManager::GetSharesRevision) the filter was made for.
		It is part of the filter, so a result cached for older shares is not reused.
	*/
	virtual int GetSharesRevision() const = 0;
	virtual void SetSharesRevision(int revision) = 0;
};


} // namespace imtauth
