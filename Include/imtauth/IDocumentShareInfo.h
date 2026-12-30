// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QByteArrayList>
#include <QtCore/QDateTime>
#include <QtCore/QString>

// ACF includes
#include <iser/IObject.h>
#include <istd/TSmartPtr.h>

#undef GetMessage


namespace imtauth
{


/**
	A document of one tenant (owner) made available to another tenant (target) under a contract of the two.
	The document itself stays in the owner tenant; the share only grants access to it.
	One document may be shared with the same tenant under several contracts, the highest effective level counts.
	Users of the target tenant see it within their own permissions, capped by the access level,
	as far as the distribution chosen by the target tenant lets them.
	\ingroup Tenant
*/
class IDocumentShareInfo: virtual public iser::IObject
{
public:
	/**
		Access a tenant has to a document. A higher level includes the lower ones.
	*/
	enum AccessLevel
	{
		DAL_NONE = 0,
		DAL_VIEW,
		DAL_EDIT,
		DAL_OWNER
	};

	/**
		Lifecycle status of a share. Only active shares give the target tenant access to the document.
	*/
	enum ShareStatus
	{
		DSS_PENDING = 0,
		DSS_ACTIVE,
		DSS_DECLINED,
		/**
			A document a user gave from the personal space while the user is not bound by the contract with people
			it was given under: it comes back to active once the user is bound again.
		*/
		DSS_SUSPENDED
	};

	/**
		Who of the target tenant sees the document: the decision of the target tenant, not of the owner.
	*/
	enum DistributionMode
	{
		/// Only the members allowed to distribute the received documents, so that they can give them to their groups
		DDM_UNDISTRIBUTED = 0,
		/// Every member of the target tenant
		DDM_ALL_MEMBERS,
		/// The members of the target groups
		DDM_GROUPS,
		/// As the target tenant decided for the contract of the share (\see IContractPartyPrivateInfo::GetDocumentDistributionMode)
		DDM_CONTRACT_DEFAULT
	};

	virtual QByteArray GetShareId() const = 0;
	virtual void SetShareId(const QByteArray& shareId) = 0;

	virtual QByteArray GetCollectionId() const = 0;
	virtual void SetCollectionId(const QByteArray& collectionId) = 0;

	virtual QByteArray GetEntityId() const = 0;
	virtual void SetEntityId(const QByteArray& entityId) = 0;

	virtual QString GetEntityName() const = 0;
	virtual void SetEntityName(const QString& entityName) = 0;

	virtual QByteArray GetOwnerTenantId() const = 0;
	virtual void SetOwnerTenantId(const QByteArray& tenantId) = 0;

	virtual QString GetOwnerTenantName() const = 0;
	virtual void SetOwnerTenantName(const QString& tenantName) = 0;

	virtual QByteArray GetTargetTenantId() const = 0;
	virtual void SetTargetTenantId(const QByteArray& tenantId) = 0;

	virtual QString GetTargetTenantName() const = 0;
	virtual void SetTargetTenantName(const QString& tenantName) = 0;

	/**
		Groups of the target tenant seeing the document, used by DDM_GROUPS.
	*/
	virtual QByteArrayList GetTargetGroupIds() const = 0;
	virtual void SetTargetGroupIds(const QByteArrayList& groupIds) = 0;

	virtual DistributionMode GetDistributionMode() const = 0;
	virtual void SetDistributionMode(DistributionMode mode) = 0;

	/**
		The contract the share is made under. The share gives access while the link of the two in this contract
		is in force and allows to share documents; it stays when the contract ends.
		Empty only for a share made before the shares were bound to the contracts.
	*/
	virtual QByteArray GetContractId() const = 0;
	virtual void SetContractId(const QByteArray& contractId) = 0;

	virtual AccessLevel GetAccessLevel() const = 0;
	virtual void SetAccessLevel(AccessLevel accessLevel) = 0;

	virtual ShareStatus GetStatus() const = 0;
	virtual void SetStatus(ShareStatus status) = 0;

	/**
		End of the validity. An invalid time means no expiration.
	*/
	virtual QDateTime GetValidUntil() const = 0;
	virtual void SetValidUntil(const QDateTime& validUntil) = 0;

	virtual QString GetMessage() const = 0;
	virtual void SetMessage(const QString& message) = 0;

	virtual QByteArray GetCreatedByUserId() const = 0;
	virtual void SetCreatedByUserId(const QByteArray& userId) = 0;

	virtual QDateTime GetCreatedAt() const = 0;
	virtual void SetCreatedAt(const QDateTime& createdAt) = 0;

	virtual QDateTime GetUpdatedAt() const = 0;
	virtual void SetUpdatedAt(const QDateTime& updatedAt) = 0;
};


/**
	Names of the distribution modes in the GraphQL API: Undistributed, AllMembers, Groups and ContractDefault.
*/
inline QString DistributionModeToString(int mode)
{
	switch (mode){
	case IDocumentShareInfo::DDM_UNDISTRIBUTED:
		return QStringLiteral("Undistributed");
	case IDocumentShareInfo::DDM_ALL_MEMBERS:
		return QStringLiteral("AllMembers");
	case IDocumentShareInfo::DDM_GROUPS:
		return QStringLiteral("Groups");
	case IDocumentShareInfo::DDM_CONTRACT_DEFAULT:
		return QStringLiteral("ContractDefault");
	}

	return QString();
}


/**
	\return -1 for an unknown name.
*/
inline int DistributionModeFromString(const QString& name)
{
	for (int mode = IDocumentShareInfo::DDM_UNDISTRIBUTED; mode <= IDocumentShareInfo::DDM_CONTRACT_DEFAULT; ++mode){
		if (DistributionModeToString(mode) == name){
			return mode;
		}
	}

	return -1;
}


typedef istd::TUniqueInterfacePtr<IDocumentShareInfo> IDocumentShareInfoUniquePtr;
typedef istd::TSharedInterfacePtr<IDocumentShareInfo> IDocumentShareInfoSharedPtr;


} // namespace imtauth


