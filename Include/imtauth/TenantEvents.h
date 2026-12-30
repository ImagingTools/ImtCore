// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QAtomicInteger>
#include <QtCore/QList>
#include <QtCore/QVariantMap>

// ACF includes
#include <istd/IChangeable.h>
#include <istd/CChangeNotifier.h>


namespace imtauth
{


/**
	Events the organization managers attach to their change notifications.
	A notification publisher reads what changed from them instead of comparing the whole state before and after.
*/
namespace TenantEvent
{


static const inline QByteArray s_keyPrefix = QByteArrayLiteral("TenantEvent:");

static const inline QString s_type = QStringLiteral("type");
static const inline QString s_tenantId = QStringLiteral("tenantId");
// The name of an organization that is no longer there to read it, or the new name of a renamed one
static const inline QString s_tenantName = QStringLiteral("tenantName");
static const inline QString s_userId = QStringLiteral("userId");
static const inline QString s_userName = QStringLiteral("userName");
static const inline QString s_membershipId = QStringLiteral("membershipId");
static const inline QString s_invitationId = QStringLiteral("invitationId");
static const inline QString s_invitedByUserId = QStringLiteral("invitedByUserId");
static const inline QString s_previousOwnerId = QStringLiteral("previousOwnerId");
static const inline QString s_ownerId = QStringLiteral("ownerId");
static const inline QString s_requestId = QStringLiteral("requestId");
static const inline QString s_connectionId = QStringLiteral("connectionId");
static const inline QString s_sourceTenantId = QStringLiteral("sourceTenantId");
static const inline QString s_targetTenantId = QStringLiteral("targetTenantId");
static const inline QString s_status = QStringLiteral("status");
static const inline QString s_previousStatus = QStringLiteral("previousStatus");

static const inline QString s_membershipAdded = QStringLiteral("MembershipAdded");
static const inline QString s_membershipRemoved = QStringLiteral("MembershipRemoved");
static const inline QString s_membershipPermissionsChanged = QStringLiteral("MembershipPermissionsChanged");
static const inline QString s_invitationSent = QStringLiteral("InvitationSent");
static const inline QString s_invitationStatusChanged = QStringLiteral("InvitationStatusChanged");
static const inline QString s_ownershipTransferred = QStringLiteral("OwnershipTransferred");
static const inline QString s_tenantRenamed = QStringLiteral("TenantRenamed");
static const inline QString s_connectionRequestCreated = QStringLiteral("ConnectionRequestCreated");
static const inline QString s_connectionRequestStatusChanged = QStringLiteral("ConnectionRequestStatusChanged");
static const inline QString s_connectionRemoved = QStringLiteral("ConnectionRemoved");
static const inline QString s_contractId = QStringLiteral("contractId");
static const inline QString s_contractInitiatorTenantId = QStringLiteral("contractInitiatorTenantId");
static const inline QString s_isInternalContract = QStringLiteral("isInternalContract");
// The product a contract is for
static const inline QString s_productId = QStringLiteral("productId");
// The organizations a contract event is for, a list of ids
static const inline QString s_recipientTenantIds = QStringLiteral("recipientTenantIds");
// Every change of a contract, for all its parties
static const inline QString s_contractChanged = QStringLiteral("ContractChanged");
static const inline QString s_contractInvitationReceived = QStringLiteral("ContractInvitationReceived");
// The terms of a sent contract changed: the parties review it again
static const inline QString s_contractTermsChanged = QStringLiteral("ContractTermsChanged");
static const inline QString s_contractPartyRemoved = QStringLiteral("ContractPartyRemoved");
static const inline QString s_contractChangesRequested = QStringLiteral("ContractChangesRequested");
static const inline QString s_contractSigned = QStringLiteral("ContractSigned");
static const inline QString s_contractDeclined = QStringLiteral("ContractDeclined");
static const inline QString s_contractConcluded = QStringLiteral("ContractConcluded");
static const inline QString s_contractCancelled = QStringLiteral("ContractCancelled");
static const inline QString s_contractNoticeGiven = QStringLiteral("ContractNoticeGiven");
static const inline QString s_contractNoticeRevoked = QStringLiteral("ContractNoticeRevoked");
static const inline QString s_contractRenewalStopped = QStringLiteral("ContractRenewalStopped");
static const inline QString s_contractWithdrawn = QStringLiteral("ContractWithdrawn");
static const inline QString s_contractPermissionsWithdrawn = QStringLiteral("ContractPermissionsWithdrawn");
static const inline QString s_contractPermissionsReceived = QStringLiteral("ContractPermissionsReceived");
static const inline QString s_contractSuperseded = QStringLiteral("ContractSuperseded");
static const inline QString s_contractReminder = QStringLiteral("ContractReminder");
static const inline QString s_contractDocumentsReceived = QStringLiteral("ContractDocumentsReceived");
static const inline QString s_contractDocumentSharesChanged = QStringLiteral("ContractDocumentSharesChanged");
static const inline QString s_contractDocumentSharesRevoked = QStringLiteral("ContractDocumentSharesRevoked");
static const inline QString s_contractDocumentSharesDeclined = QStringLiteral("ContractDocumentSharesDeclined");
// The users of the groups of an internal contract are asked to answer it: s_userIds
static const inline QString s_contractTermsOffered = QStringLiteral("ContractTermsOffered");
// A user answered an internal contract: s_userId, s_isAccepted
static const inline QString s_contractTermsAnswered = QStringLiteral("ContractTermsAnswered");
// The offers are checked again: of the contract s_contractId, else of those of s_tenantId (empty for all), narrowed to the
// ones that can concern s_userIds when it names users
static const inline QString s_contractAudienceChanged = QStringLiteral("ContractAudienceChanged");
// Users were taken out of the list of an internal contract: s_userIds, one portion of them
static const inline QString s_contractAudienceRemoved = QStringLiteral("ContractAudienceRemoved");
// Users of the list are bound by a contract in force without an answer: s_userIds, one portion of them
static const inline QString s_contractAudienceIncluded = QStringLiteral("ContractAudienceIncluded");
// The answer of a user: accepted, else refused
static const inline QString s_isAccepted = QStringLiteral("isAccepted");
// The users an event is for, a list of ids
static const inline QString s_userIds = QStringLiteral("userIds");
// The users are asked again: their earlier offer is replaced
static const inline QString s_isRepeated = QStringLiteral("isRepeated");
static const inline QString s_reminderKey = QStringLiteral("reminderKey");


/**
	Announce an event of the model; inside a change block of the model it joins the notification of that block.
*/
inline void PublishAll(istd::IChangeable* modelPtr, const QList<QVariantMap>& events)
{
	static QAtomicInteger<quint64> s_sequence;

	if (events.isEmpty()){
		return;
	}

	istd::IChangeable::ChangeSet changeSet(istd::IChangeable::CF_ANY);
	for (const QVariantMap& event : events){
		// The keys sort in the order the events happened
		const QByteArray key = s_keyPrefix + QByteArray::number(s_sequence.fetchAndAddOrdered(1)).rightJustified(20, '0');
		changeSet.SetChangeInfo(key, event);
	}

	istd::CChangeNotifier notifier(modelPtr, &changeSet);
}


inline void Publish(istd::IChangeable* modelPtr, const QVariantMap& event)
{
	PublishAll(modelPtr, {event});
}


/**
	The events announced by a change notification, in the order they happened.
*/
inline QList<QVariantMap> GetEvents(const istd::IChangeable::ChangeSet& changeSet)
{
	QList<QVariantMap> retVal;

	const istd::IChangeable::ChangeInfoMap& infoMap = changeSet.GetChangeInfoMap();
	for (auto it = infoMap.constBegin(); it != infoMap.constEnd(); ++it){
		if (it.key().startsWith(s_keyPrefix)){
			retVal.append(it.value().toMap());
		}
	}

	return retVal;
}


} // namespace TenantEvent


} // namespace imtauth


