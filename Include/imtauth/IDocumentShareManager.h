// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QList>

// ACF includes
#include <istd/IChangeable.h>

// ImtCore includes
#include <imtauth/IDocumentShareInfo.h>
#include <imtauth/ITenantFilterParam.h>
#include <imtauth/ITenantRelationshipProvider.h>
#include <imtbase/TenantType.h>


namespace imtauth
{


typedef QList<IDocumentShareInfoSharedPtr> DocumentShares;


/**
	What the shares of a document are for an organization and its user.
*/
struct DocumentSharingInfo
{
	/// The highest level the effective shares give, DAL_NONE when none gives access
	IDocumentShareInfo::AccessLevel accessLevel = IDocumentShareInfo::DAL_NONE;
	/// The contracts of the shares: given by the organization, or giving the user access
	QByteArrayList contractIds;
	/// The organization the document was shared by, empty for an own document
	QByteArray ownerTenantId;
	QString ownerTenantName;
};


/**
	A request for a page of the shares of a tenant.
*/
struct DocumentShareListRequest
{
	QByteArray tenantId;
	/// The shares the tenant received; otherwise the ones it gave
	bool isIncoming = true;
	/// Empty: under every contract
	QByteArray contractId;
	/// Part of the name of the document or of the other organization
	QString text;
	int offset = 0;
	/// Negative: to the end
	int count = -1;
};


/**
	A page of the shares of a tenant.
*/
struct DocumentShareListPage
{
	DocumentShares shares;
	/// The number of all shares the request selects
	int totalCount = 0;
};


/**
	Interface for managing document shares between tenants.
	A document can be shared with a tenant only once; sharing it again updates the existing share.
	The owner of a share is an organization, sharing under a contract with another organization, or a user giving
	a document of the personal space (imtbase::TT_USER) to an organization under a contract with people of it that binds the user.
	Such a share is suspended while the user is not bound, and the organization decides who of it sees the documents
	of all its users under the contract at once (\see MakeUserShareKey).
	\ingroup Tenant
*/
class IDocumentShareManager: virtual public istd::IChangeable
{
public:
	/**
		A share was stored or removed. The change info CN_SHARED_ENTITIES tells the documents of the shares;
		without it, e.g. after the contracts changed, the access to any shared document may have changed.
	*/
	enum ChangeFlags
	{
		CF_DOCUMENT_SHARES_CHANGED = 0x5a4e0
	};

	/// QByteArrayList of the IDs of the documents whose shares changed
	static inline const QByteArray CN_SHARED_ENTITIES = QByteArrayLiteral("imtauth:IDocumentShareManager::SharedEntities");

	/**
		Share a document with the target tenant of \a shareInfo under its contract, or update the existing share
		of the document with this tenant under this contract (level, validity, message).
		The link of the owner and the target tenant in the contract must be in force and allow to share documents.
		Without a contract the share is made under the first contract of the two that allows it.
		A share the target tenant declined stays declined.
		The share ID, the status, the distribution and the tenant names of \a shareInfo are set by the manager,
		except the name of a user owner, which is taken from \a shareInfo.
		\param ownerTenantType The kind of the owner: an organization, or a user giving a document of the personal space.
		\return Share ID, empty if the share was refused.
	*/
	virtual QByteArray ShareDocument(
				const IDocumentShareInfo& shareInfo,
				QString* errorMessagePtr = nullptr,
				imtbase::TenantType ownerTenantType = imtbase::TT_ORGANIZATION) = 0;

	/**
		Share or update all the given shares as ShareDocument does, or none: when one is refused or cannot be stored,
		the shares made or changed before it are taken back.
		\return The share IDs in the order of \a shares, empty when the shares were not made.
	*/
	virtual QByteArrayList ShareDocuments(
				const DocumentShares& shares,
				QString* errorMessagePtr = nullptr,
				imtbase::TenantType ownerTenantType = imtbase::TT_ORGANIZATION) = 0;

	/**
		Check that the owner may share documents with the target tenant under the contract, as ShareDocument checks it,
		so that a request sharing many documents refuses before it shares any.
		\param contractId The contract, or empty for the first contract of the two allowing to share.
	*/
	virtual bool CanShare(
				const QByteArray& ownerTenantId,
				const QByteArray& targetTenantId,
				const QByteArray& contractId,
				QString* errorMessagePtr = nullptr,
				imtbase::TenantType ownerTenantType = imtbase::TT_ORGANIZATION) const = 0;

	/**
		Get the organizations the owner may share documents with now, each with the contracts it may share them under
		(RelatedTenantInfo::sharingContracts, never empty here). For a user: the organizations whose contracts with people bind it.
		\param isReadPtr Receives false if the contracts of the owner could not be read.
	*/
	virtual RelatedTenantInfos GetShareTargets(
				const QByteArray& ownerTenantId,
				bool* isReadPtr = nullptr,
				imtbase::TenantType ownerTenantType = imtbase::TT_ORGANIZATION) const = 0;

	/**
		Get the numbers and names of the contracts with people of the organization in force: the documents of their users
		come to the organization under them.
		\param isReadPtr Receives false if the contracts could not be read.
	*/
	virtual QList<ContractTitle> GetAudienceContractTitles(const QByteArray& tenantId, bool* isReadPtr = nullptr) const = 0;

	/**
		Remove shares. The documents stay untouched.
	*/
	virtual bool RemoveShares(const QByteArrayList& shareIds) = 0;

	/**
		Set the status of shares (accept or decline them on the target side).
		A document of a user accepted while the user is not bound by the contract becomes suspended, not active.
	*/
	virtual bool SetShareStatus(const QByteArrayList& shareIds, IDocumentShareInfo::ShareStatus status) = 0;

	/**
		Restrict a share to members of the given target tenant groups. An empty list gives it to every member.
	*/
	virtual bool SetShareTargetGroups(const QByteArray& shareId, const QByteArrayList& groupIds) = 0;
	/**
		Set who of the target tenant sees the documents of the shares: the decision of the target tenant.
		\param groupIds The groups for IDocumentShareInfo::DDM_GROUPS, ignored otherwise.
	*/
	virtual bool SetShareDistribution(const QByteArrayList& shareIds, IDocumentShareInfo::DistributionMode mode, const QByteArrayList& groupIds) = 0;

	/**
		Change the terms the owner gives in its shares: the access level, the validity and the message.
		The contract, the distribution and a refusal of the target tenant stay.
		\param validUntil An invalid time means no expiration.
	*/
	virtual bool UpdateShares(const QByteArrayList& shareIds, IDocumentShareInfo::AccessLevel accessLevel, const QDateTime& validUntil, const QString& message) = 0;

	/**
		Get a share by its ID. Returns an invalid pointer if the share does not exist.
	*/
	virtual IDocumentShareInfoUniquePtr GetShare(const QByteArray& shareId) const = 0;

	/**
		Get all shares of a document.
		\param isReadPtr [optional] False when the shares could not be read, so an empty or a partial result says nothing.
	*/
	virtual DocumentShares GetDocumentShares(const QByteArray& entityId, bool* isReadPtr = nullptr) const = 0;

	/**
		A page of the shares a tenant received or gave, selected, counted, ordered (the newest first) and cut
		by the database: only the shares of the page are read.
		\return False when the shares could not be read.
	*/
	virtual bool ListShares(const DocumentShareListRequest& request, DocumentShareListPage& page) const = 0;

	/**
		Organizations whose shares may be effective for the tenant: the ones linked with it now by a contract allowing to share.
		\see GetEffectiveShareKeys, which tells the contracts as well.
	*/
	virtual QByteArrayList GetShareOwnerTenantIds(const QByteArray& targetTenantId) const = 0;

	/**
		The pairs of an owner organization and a contract whose shares give the tenant access now (\see MakeShareKey):
		the link of the two in the contract, or in a contract replacing it, is in force and allows to share documents;
		and the contracts with people of the tenant in force, whose users give documents (\see MakeUserShareKey).
		Reading them suspends or resumes the documents of the users of a contract whose people changed.
		A share of a contract that ended grants nothing but stays.
		Empty when the contracts of the tenant cannot be read.
	*/
	virtual QByteArrayList GetEffectiveShareKeys(const QByteArray& targetTenantId) const = 0;

	/**
		The effective pairs of an owner organization and a contract (\see GetEffectiveShareKeys) whose shares following
		the decision of the target tenant for the contract (IDocumentShareInfo::DDM_CONTRACT_DEFAULT) the user of \a tenantFilter sees.
		A contract the target tenant decided nothing for follows the product.
		\param tenantFilter The tenant, the groups of the user, the group restriction and IsShareDistributor.
	*/
	virtual QByteArrayList GetDefaultDistributedShareKeys(const ITenantFilterParam& tenantFilter) const = 0;

	/**
		The highest level the effective shares of the document give the tenant and the user of \a tenantFilter,
		with respect to the distribution. DAL_NONE when no share gives access.
		\param tenantFilter The tenant, the groups of the user, the group restriction and IsShareDistributor.
	*/
	virtual IDocumentShareInfo::AccessLevel GetEffectiveAccessLevel(const QByteArray& entityId, const ITenantFilterParam& tenantFilter) const = 0;

	/**
		The shares of the document for the tenant and the user of \a tenantFilter, read once: the level of GetEffectiveAccessLevel,
		the contracts of the own shares or of the effective received ones, and the organization that shared it.
	*/
	virtual DocumentSharingInfo GetDocumentSharingInfo(const QByteArray& entityId, const ITenantFilterParam& tenantFilter) const = 0;

	/**
		Tell whether the share gives access now, as the owner or the target tenant of it sees it:
		the link of the two in its contract is in force and allows to share, the share is active and not expired.
		The distribution of the target tenant is not regarded.
		\param tenantType The kind of \a tenantId: a user sees the shares of the documents of its personal space.
	*/
	virtual bool IsShareEffective(
				const IDocumentShareInfo& share,
				const QByteArray& tenantId,
				imtbase::TenantType tenantType = imtbase::TT_ORGANIZATION) const = 0;

	/**
		Bind the given and received shares of a tenant made before the shares were bound to the contracts:
		a share gets the first contract of the two that allows to share, otherwise the first one not ended;
		a share of two organizations without such a contract grants nothing and is removed.
		Nothing changes when the contracts of the tenant cannot be read.
		The contracts are read anew on each call, so the shares follow the contracts as they are now:
		the documents of the users whose contracts with people changed are suspended or resumed.
		\return The number of the bound and removed shares.
	*/
	virtual int RemoveUnrelatedShares(const QByteArray& tenantId) = 0;

	/**
		Number that changes whenever a share is stored or removed.
		Results computed from the shares, e.g. cached document lists, are outdated once it changed.
	*/
	virtual int GetSharesRevision() const = 0;
};


} // namespace imtauth


