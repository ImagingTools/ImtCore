// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QByteArrayList>
#include <QtCore/QDateTime>
#include <QtCore/QList>

// ACF includes
#include <iser/IObject.h>
#include <istd/TSmartPtr.h>

// ImtCore includes
#include <imtauth/IContractInfo.h>


namespace imtauth
{


/**
	What only one party of a contract sees: its own records, and the groups it gives the received permissions to.
	\ingroup Tenant
*/
class IContractPartyPrivateInfo: virtual public iser::IObject
{
public:
	/**
		The groups of the party that get the permissions of an allocation.
	*/
	struct AllocationGroups
	{
		QByteArray allocationId;
		QByteArrayList groupIds;

		bool operator==(const AllocationGroups& other) const;
		bool operator!=(const AllocationGroups& other) const;
	};

	typedef QList<AllocationGroups> AllocationGroupsList;

	virtual QByteArray GetContractId() const = 0;
	virtual void SetContractId(const QByteArray& value) = 0;

	virtual QByteArray GetTenantId() const = 0;
	virtual void SetTenantId(const QByteArray& value) = 0;

	virtual QString GetInternalNumber() const = 0;
	virtual void SetInternalNumber(const QString& value) = 0;

	virtual QByteArray GetResponsibleUserId() const = 0;
	virtual void SetResponsibleUserId(const QByteArray& value) = 0;

	virtual QString GetNotes() const = 0;
	virtual void SetNotes(const QString& value) = 0;

	/**
		Attachments only this party sees
	*/
	virtual IContractInfo::Attachments GetAttachments() const = 0;
	virtual void SetAttachments(const IContractInfo::Attachments& value) = 0;

	/**
		The groups the party chose for single allocations; no groups is nobody.
		An allocation without an entry follows the received groups of the contract.
	*/
	virtual AllocationGroupsList GetAllocationGroups() const = 0;
	virtual void SetAllocationGroups(const AllocationGroupsList& value) = 0;

	/**
		Whether the party chose the groups getting what the other parties give it in the contract;
		if not, the groups it chose for all its contracts of the product get it.
	*/
	virtual bool IsReceivedGroupsChosen() const = 0;
	virtual void SetReceivedGroupsChosen(bool value) = 0;

	/**
		The groups getting what the other parties give the party, when chosen; no groups is nobody.
	*/
	virtual QByteArrayList GetReceivedGroupIds() const = 0;
	virtual void SetReceivedGroupIds(const QByteArrayList& value) = 0;

	/**
		The party is reminded of the deadlines so many days before, 0 is never
	*/
	virtual int GetReminderDays() const = 0;
	virtual void SetReminderDays(int value) = 0;

	/**
		Who of the party sees a document an other party shares with it under the contract, unless the party
		decided it for the share itself: a value of IDocumentShareInfo::DistributionMode except DDM_CONTRACT_DEFAULT,
		or -1 when the party has not decided it, so the product decides.
	*/
	virtual int GetDocumentDistributionMode() const = 0;
	virtual void SetDocumentDistributionMode(int value) = 0;

	/**
		The groups seeing the received documents with IDocumentShareInfo::DDM_GROUPS.
	*/
	virtual QByteArrayList GetDocumentGroupIds() const = 0;
	virtual void SetDocumentGroupIds(const QByteArrayList& value) = 0;

	virtual QDateTime GetUpdatedAt() const = 0;
	virtual void SetUpdatedAt(const QDateTime& value) = 0;
};


typedef istd::TUniqueInterfacePtr<IContractPartyPrivateInfo> IContractPartyPrivateInfoUniquePtr;
typedef istd::TSharedInterfacePtr<IContractPartyPrivateInfo> IContractPartyPrivateInfoSharedPtr;
typedef QList<IContractPartyPrivateInfoSharedPtr> ContractPartyPrivateInfoList;


} // namespace imtauth


