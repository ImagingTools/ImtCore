// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauth/ContractState.h>


// Qt includes
#include <QtCore/QCryptographicHash>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QMap>

// STL includes
#include <algorithm>

// ImtCore includes
#include <imtauth/IContractProvider.h>


namespace imtauth
{


namespace
{


constexpr int s_expiringWindowDays = 30;


QString TimeText(const QDateTime& time)
{
	return time.isValid() ? time.toUTC().toString(Qt::ISODateWithMs) : QString();
}


QByteArrayList ToSortedList(const QSet<QByteArray>& values)
{
	QByteArrayList retVal(values.begin(), values.end());
	std::sort(retVal.begin(), retVal.end());

	return retVal;
}


/**
	What the initiator of an internal contract gives the groups at \c time.
*/
QSet<QByteArray> GetGroupPermissionsAt(const IContractInfo& contract, const QSet<QByteArray>& groupIds, const QDateTime& time)
{
	QSet<QByteArray> retVal;
	for (const IContractInfo::Allocation& allocation : contract.GetAllocations()){
		if (!groupIds.contains(allocation.granteeTenantId) || allocation.grantorTenantId != contract.GetInitiatorTenantId()
					|| !IsAllocationInForce(contract, allocation, time)){
			continue;
		}

		for (const QByteArray& permissionId : allocation.permissionIds){
			retVal.insert(permissionId);
		}
	}

	return retVal;
}


QDateTime EarlierOf(const QDateTime& first, const QDateTime& second)
{
	if (!first.isValid()){
		return second;
	}

	if (!second.isValid()){
		return first;
	}

	return (first < second) ? first : second;
}


bool HasPartyLeftBy(const IContractInfo::Party& party, const QDateTime& time)
{
	const QDateTime leaveTime = GetPartyLeaveTime(party);

	return leaveTime.isValid() && leaveTime <= time;
}


/**
	A contract signed by all parties still holds at \c time: two bound parties, one of their links, and the slots of its type.
*/
bool IsViableAt(const IContractInfo& contract, const QDateTime& time)
{
	const IContractInfo::Parties parties = contract.GetParties();
	QByteArrayList boundTenantIds;
	for (const IContractInfo::Party& party : parties){
		if (!HasPartyLeftBy(party, time)){
			boundTenantIds.append(party.tenantId);
		}
	}

	if (boundTenantIds.size() < 2){
		return false;
	}

	bool hasLink = false;
	for (const IContractInfo::Link& link : contract.GetLinks()){
		if (boundTenantIds.contains(link.tenantAId) && boundTenantIds.contains(link.tenantBId)){
			hasLink = true;

			break;
		}
	}

	if (!hasLink){
		return false;
	}

	for (const IContractInfo::RoleSlot& slot : contract.GetRoleSlots()){
		int count = 0;
		for (const IContractInfo::Party& party : parties){
			if (party.roleId == slot.roleId && boundTenantIds.contains(party.tenantId)){
				++count;
			}
		}

		if (count < slot.minCount){
			return false;
		}
	}

	return true;
}


/**
	The first time a party left and the contract no longer held, invalid when it holds for good.
*/
QDateTime GetBreakupTime(const IContractInfo& contract)
{
	QList<QDateTime> leaveTimes;
	for (const IContractInfo::Party& party : contract.GetParties()){
		const QDateTime leaveTime = GetPartyLeaveTime(party);
		if (leaveTime.isValid()){
			leaveTimes.append(leaveTime);
		}
	}

	std::sort(leaveTimes.begin(), leaveTimes.end());

	for (const QDateTime& leaveTime : leaveTimes){
		if (!IsViableAt(contract, leaveTime)){
			return leaveTime;
		}
	}

	return QDateTime();
}


struct ContractEnd
{
	QDateTime time;
	ContractState state = CS_ACTIVE;
};


/**
	The ends of a contract signed by all parties, each with the state it leads to, earliest first.
*/
QList<ContractEnd> GetContractEnds(const IContractInfo& contract, const QDateTime& now)
{
	QList<ContractEnd> retVal;
	if (!contract.GetSupersededBy().isEmpty() && contract.GetSupersededAt().isValid()){
		retVal.append({contract.GetSupersededAt(), CS_SUPERSEDED});
	}

	if (contract.GetTerminatedAt().isValid()){
		retVal.append({contract.GetTerminatedAt(), CS_TERMINATED});
	}

	const QDateTime breakupTime = GetBreakupTime(contract);
	if (breakupTime.isValid()){
		retVal.append({breakupTime, CS_TERMINATED});
	}

	const QDateTime periodEnd = GetContractPeriodEnd(contract, now);
	if (periodEnd.isValid()){
		retVal.append({periodEnd, CS_EXPIRED});
	}

	// A stable sort keeps the replacement before a termination at the same time
	std::stable_sort(retVal.begin(), retVal.end(), [](const ContractEnd& first, const ContractEnd& second){
		return first.time < second.time;
	});

	return retVal;
}


QJsonArray ToJsonArray(QByteArrayList values)
{
	std::sort(values.begin(), values.end());

	QJsonArray retVal;
	for (const QByteArray& value : values){
		retVal.append(QString::fromUtf8(value));
	}

	return retVal;
}


QJsonArray ToJsonArray(const QMap<QByteArray, QJsonObject>& items)
{
	QJsonArray retVal;
	for (const QJsonObject& item : items){
		retVal.append(item);
	}

	return retVal;
}


} // anonymous namespace


int FindContractParty(const IContractInfo::Parties& parties, const QByteArray& tenantId)
{
	for (int i = 0; i < parties.size(); ++i){
		if (parties[i].tenantId == tenantId){
			return i;
		}
	}

	return -1;
}


int FindContractLink(const IContractInfo::Links& links, const QByteArray& linkId)
{
	for (int i = 0; i < links.size(); ++i){
		if (links[i].linkId == linkId){
			return i;
		}
	}

	return -1;
}


int FindContractLinkOfPair(const IContractInfo::Links& links, const QByteArray& tenantId, const QByteArray& otherTenantId)
{
	for (int i = 0; i < links.size(); ++i){
		if (links[i].Connects(tenantId, otherTenantId)){
			return i;
		}
	}

	return -1;
}


QByteArrayList GetLinkedPartyRoleIds(const IContractInfo::Parties& parties, const IContractInfo::Link& link, const QByteArray& tenantId)
{
	QByteArrayList retVal;

	const bool isA = link.tenantAId == tenantId;
	if (!isA && link.tenantBId != tenantId){
		return retVal;
	}

	const QByteArray linkRoleId = isA ? link.roleBId : link.roleAId;
	if (!linkRoleId.isEmpty()){
		retVal.append(linkRoleId);
	}

	const int partyIndex = FindContractParty(parties, isA ? link.tenantBId : link.tenantAId);
	if (partyIndex >= 0 && !parties[partyIndex].roleId.isEmpty() && !retVal.contains(parties[partyIndex].roleId)){
		retVal.append(parties[partyIndex].roleId);
	}

	return retVal;
}


int FindContractAllocation(const IContractInfo::Allocations& allocations, const QByteArray& allocationId)
{
	for (int i = 0; i < allocations.size(); ++i){
		if (allocations[i].allocationId == allocationId){
			return i;
		}
	}

	return -1;
}


int FindTemplateAllocation(const IContractInfo::Allocations& allocations, const QByteArray& grantorTenantId, const QByteArray& granteeTenantId, const QByteArray& templateRoleId)
{
	for (int i = 0; i < allocations.size(); ++i){
		const IContractInfo::Allocation& allocation = allocations[i];
		if (allocation.grantorTenantId == grantorTenantId && allocation.granteeTenantId == granteeTenantId && allocation.templateRoleId == templateRoleId){
			return i;
		}
	}

	return -1;
}


int FindContractAttachment(const IContractInfo::Attachments& attachments, const QByteArray& attachmentId)
{
	for (int i = 0; i < attachments.size(); ++i){
		if (attachments[i].attachmentId == attachmentId){
			return i;
		}
	}

	return -1;
}


QByteArrayList GetContractPartyTenantIds(const IContractInfo& contract)
{
	QByteArrayList retVal;
	for (const IContractInfo::Party& party : contract.GetParties()){
		if (party.kind == IContractInfo::PK_ORGANIZATION){
			retVal.append(party.tenantId);
		}
	}

	return retVal;
}


QByteArrayList GetContractPartyGroupIds(const IContractInfo& contract)
{
	QByteArrayList retVal;
	for (const IContractInfo::Party& party : contract.GetParties()){
		if (party.kind == IContractInfo::PK_GROUP){
			retVal.append(party.tenantId);
		}
	}

	return retVal;
}


bool IsInternalContract(const IContractInfo& contract)
{
	for (const IContractInfo::Party& party : contract.GetParties()){
		if (party.kind == IContractInfo::PK_GROUP || party.kind == IContractInfo::PK_AUDIENCE){
			return true;
		}
	}

	return false;
}


QByteArray GetAudiencePartyId(const QByteArray& contractId)
{
	return QByteArrayLiteral("audience:") + contractId;
}


int FindAudienceParty(const IContractInfo& contract)
{
	const IContractInfo::Parties parties = contract.GetParties();
	for (int i = 0; i < parties.size(); ++i){
		if (parties[i].kind == IContractInfo::PK_AUDIENCE){
			return i;
		}
	}

	return -1;
}


QByteArrayList GetContractPeoplePartyIds(const IContractInfo& contract)
{
	QByteArrayList retVal;
	for (const IContractInfo::Party& party : contract.GetParties()){
		if (party.kind == IContractInfo::PK_GROUP || party.kind == IContractInfo::PK_AUDIENCE){
			retVal.append(party.tenantId);
		}
	}

	return retVal;
}


bool ShouldWithdrawGroupContractOffers(const IContractInfo& contract, const QDateTime& now)
{
	if (!IsInternalContract(contract) || !contract.IsPersonalAcceptanceRequired()){
		return false;
	}

	const auto state = ComputeContractState(contract, now).state;
	return state == CS_SUPERSEDED || state == CS_EXPIRED || state == CS_TERMINATED || state == CS_CANCELLED;
}


QByteArrayList GetMemberPermissions(
			const IContractInfo& contract,
			const QSet<QByteArray>& userGroupIds,
			ContractMemberAnswer answer,
			const QDateTime& now)
{
	if (!IsInternalContract(contract) || answer == CMA_DECLINED
				|| (contract.IsPersonalAcceptanceRequired() && answer != CMA_ACCEPTED)){
		return QByteArrayList();
	}

	// An answer belongs only to this contract, never to its replacement.
	return ToSortedList(GetGroupPermissionsAt(contract, userGroupIds, now));
}


bool ReadMemberAnswer(const IContractProvider& provider, const QByteArray& contractId, const QByteArray& userId, ContractMemberAnswer& answer)
{
	bool isRead = false;
	IContractMemberAcceptanceUniquePtr acceptancePtr = provider.GetMemberAcceptance(contractId, userId, &isRead);
	answer = !acceptancePtr.IsValid() ? CMA_PENDING : (acceptancePtr->IsAccepted() ? CMA_ACCEPTED : CMA_DECLINED);

	return isRead;
}


bool ReadMemberPermissions(
			const IContractProvider& provider,
			const IContractInfo& contract,
			const QByteArray& userId,
			const QSet<QByteArray>& userGroupIds,
			const QDateTime& now,
			QByteArrayList& permissionIds)
{
	ContractMemberAnswer answer = CMA_PENDING;
	if (contract.IsPersonalAcceptanceRequired() && !ReadMemberAnswer(provider, contract.GetContractId(), userId, answer)){
		permissionIds.clear();

		return false;
	}

	permissionIds = GetMemberPermissions(contract, userGroupIds, answer, now);

	return true;
}


QByteArrayList GetAudiencePermissions(
			const IContractInfo& contract,
			bool isAcceptanceRequired,
			ContractMemberAnswer answer,
			const QDateTime& now)
{
	const int audienceIndex = FindAudienceParty(contract);
	if (audienceIndex < 0 || answer == CMA_DECLINED || (isAcceptanceRequired && answer != CMA_ACCEPTED)){
		return QByteArrayList();
	}

	const IContractInfo::Party audience = contract.GetParties()[audienceIndex];
	if (!IsPartyBoundAt(contract, audience, now)){
		return QByteArrayList();
	}

	return ToSortedList(GetGroupPermissionsAt(contract, {audience.tenantId}, now));
}


bool IsTermsAttachment(const IContractInfo& contract, const IContractInfo::Attachment& attachment)
{
	const QDateTime signedAt = contract.GetSignedAt();

	return !signedAt.isValid() || (attachment.addedAt.isValid() && attachment.addedAt <= signedAt);
}


bool FindAllocationGroupIds(const IContractPartyPrivateInfo& privateInfo, const QByteArray& allocationId, QByteArrayList& groupIds)
{
	for (const IContractPartyPrivateInfo::AllocationGroups& entry : privateInfo.GetAllocationGroups()){
		if (entry.allocationId == allocationId){
			groupIds = entry.groupIds;

			return true;
		}
	}

	return false;
}


void SetAllocationGroupIds(IContractPartyPrivateInfo& privateInfo, const QByteArray& allocationId, const QByteArrayList& groupIds)
{
	IContractPartyPrivateInfo::AllocationGroupsList entries = privateInfo.GetAllocationGroups();
	bool isFound = false;
	for (IContractPartyPrivateInfo::AllocationGroups& entry : entries){
		if (entry.allocationId == allocationId){
			entry.groupIds = groupIds;
			isFound = true;

			break;
		}
	}

	if (!isFound){
		entries.append({allocationId, groupIds});
	}

	privateInfo.SetAllocationGroups(entries);
}


void RemoveAllocationGroupIds(IContractPartyPrivateInfo& privateInfo, const QByteArray& allocationId)
{
	IContractPartyPrivateInfo::AllocationGroupsList entries = privateInfo.GetAllocationGroups();
	for (int i = 0; i < entries.size(); ++i){
		if (entries[i].allocationId == allocationId){
			entries.removeAt(i);
			privateInfo.SetAllocationGroups(entries);

			return;
		}
	}
}


QByteArray GetOrganizationRecordId(const QByteArray& productId)
{
	return QByteArrayLiteral("@") + productId;
}


bool IsOrganizationRecordId(const QByteArray& contractId)
{
	return contractId.startsWith('@');
}


QByteArrayList GetReceivedGroupIds(
			const IContractPartyPrivateInfo& privateInfo,
			const IContractPartyPrivateInfo* organizationRecordPtr,
			const QByteArray& allocationId)
{
	QByteArrayList retVal;
	if (FindAllocationGroupIds(privateInfo, allocationId, retVal)){
		return retVal;
	}

	if (privateInfo.IsReceivedGroupsChosen()){
		return privateInfo.GetReceivedGroupIds();
	}

	return (organizationRecordPtr != nullptr) ? organizationRecordPtr->GetReceivedGroupIds() : QByteArrayList();
}


QDateTime GetContractEffectiveStart(const IContractInfo& contract)
{
	if (!contract.GetSignedAt().isValid()){
		return QDateTime();
	}

	return contract.GetEffectiveFrom().isValid() ? contract.GetEffectiveFrom() : contract.GetSignedAt();
}


QDateTime GetContractPeriodEnd(const IContractInfo& contract, const QDateTime& now)
{
	const QDateTime start = GetContractEffectiveStart(contract);
	if (!start.isValid()){
		return QDateTime();
	}

	QDateTime firstEnd = contract.GetValidUntil();
	if (!firstEnd.isValid() && contract.GetTermDays() > 0){
		firstEnd = start.addDays(contract.GetTermDays());
	}

	if (!firstEnd.isValid() || !contract.IsAutoRenew() || contract.GetRenewalPeriodDays() <= 0){
		return firstEnd;
	}

	QDateTime noticeTime;
	for (const IContractInfo::Party& party : contract.GetParties()){
		noticeTime = EarlierOf(noticeTime, party.nonRenewalNoticeAt);
	}

	// With a notice the contract ends at the first end the notice period allows, without one the period renews
	const bool hasNotice = noticeTime.isValid();
	const QDateTime limit = hasNotice ? noticeTime.addDays(contract.GetRenewalNoticeDays()) : now;
	if (hasNotice ? (limit <= firstEnd) : (limit < firstEnd)){
		return firstEnd;
	}

	const qint64 periodSeconds = qint64(contract.GetRenewalPeriodDays()) * 86400;
	const qint64 elapsedSeconds = firstEnd.secsTo(limit);
	qint64 periods = elapsedSeconds / periodSeconds;
	if (elapsedSeconds % periodSeconds != 0 || !hasNotice){
		++periods;
	}

	return firstEnd.addDays(periods * contract.GetRenewalPeriodDays());
}


QByteArray GetFrameworkId(const IContractInfo& contract)
{
	for (const IContractInfo::Reference& reference : contract.GetReferences()){
		if (reference.type == IContractInfo::RT_FRAMEWORK){
			return reference.contractId;
		}
	}

	return QByteArray();
}


QDateTime GetPartyLeaveTime(const IContractInfo::Party& party)
{
	const bool hasOwnTime = party.state == IContractInfo::PS_WITHDRAWN || party.state == IContractInfo::PS_NOTICE_GIVEN;

	return EarlierOf(party.frameworkEndAt, hasOwnTime ? party.withdrawAt : QDateTime());
}


bool IsPartyBoundAt(const IContractInfo& contract, const IContractInfo::Party& party, const QDateTime& time)
{
	if (!contract.GetSignedAt().isValid()){
		return false;
	}

	if (party.state != IContractInfo::PS_SIGNED && party.state != IContractInfo::PS_NOTICE_GIVEN && party.state != IContractInfo::PS_WITHDRAWN){
		return false;
	}

	return !HasPartyLeftBy(party, time);
}


QHash<QByteArray, QDateTime> GetPartyEnds(const IContractInfo& contract, const QDateTime& now)
{
	QDateTime contractEnd;
	const bool isRenewing = IsContractRenewing(contract);
	for (const ContractEnd& end : GetContractEnds(contract, now)){
		if (end.state != CS_SUPERSEDED && (end.state != CS_EXPIRED || !isRenewing)){
			contractEnd = EarlierOf(contractEnd, end.time);
		}
	}

	QHash<QByteArray, QDateTime> retVal;
	for (const IContractInfo::Party& party : contract.GetParties()){
		retVal.insert(party.tenantId, EarlierOf(GetPartyLeaveTime(party), contractEnd));
	}

	return retVal;
}


ContractStateInfo ComputeContractState(const IContractInfo& contract, const QDateTime& now)
{
	ContractStateInfo retVal;

	const IContractInfo::Parties parties = contract.GetParties();
	if (!contract.GetSignedAt().isValid()){
		bool isDeclined = false;
		bool isSigned = false;
		bool areChangesRequested = false;
		for (const IContractInfo::Party& party : parties){
			isDeclined = isDeclined || party.state == IContractInfo::PS_DECLINED;
			isSigned = isSigned || party.state == IContractInfo::PS_SIGNED || !party.signatures.isEmpty();
			areChangesRequested = areChangesRequested || party.state == IContractInfo::PS_CHANGES_REQUESTED;
		}

		if (contract.GetCancelledAt().isValid()){
			retVal.state = CS_CANCELLED;
			retVal.endedAt = contract.GetCancelledAt();
		}
		else if (!contract.GetSubmittedAt().isValid()){
			retVal.state = CS_DRAFT;
		}
		else if (isDeclined){
			retVal.state = CS_REJECTED;
		}
		else if (isSigned){
			retVal.state = CS_SIGNING;
		}
		else{
			retVal.state = CS_NEGOTIATION;
		}

		if (areChangesRequested){
			retVal.flags |= CSF_CHANGES_REQUESTED;
		}

		return retVal;
	}

	retVal.effectiveStart = GetContractEffectiveStart(contract);
	retVal.periodEnd = GetContractPeriodEnd(contract, now);

	const QList<ContractEnd> ends = GetContractEnds(contract, now);
	if (!ends.isEmpty() && ends.first().time <= now){
		retVal.state = ends.first().state;
		retVal.endedAt = ends.first().time;

		return retVal;
	}

	retVal.state = (now < retVal.effectiveStart) ? CS_SIGNED : CS_ACTIVE;

	// What ends the contract later: its termination, or a party leaving when the others no longer hold it
	QDateTime endsAt = contract.GetTerminatedAt();
	for (const IContractInfo::Party& party : parties){
		const QDateTime leaveTime = GetPartyLeaveTime(party);
		if (leaveTime.isValid() && leaveTime > now && !IsViableAt(contract, leaveTime)){
			endsAt = EarlierOf(endsAt, leaveTime);
		}
	}

	if (endsAt.isValid()){
		retVal.flags |= CSF_TERMINATING;
		retVal.endsAt = endsAt;
	}

	if (retVal.periodEnd.isValid()){
		const int windowDays = qMax(contract.GetRenewalNoticeDays(), s_expiringWindowDays);
		if (now.addDays(windowDays) >= retVal.periodEnd){
			retVal.flags |= CSF_EXPIRING;
		}
	}

	return retVal;
}


ContractStateSchedule GetContractStateSchedule(const IContractInfo& contract, const QDateTime& now)
{
	ContractStateSchedule retVal;
	if (!contract.GetSignedAt().isValid()){
		return retVal;
	}

	retVal.startsAt = GetContractEffectiveStart(contract);

	// Without a notice the period of a renewing contract moves with the time: its end never comes
	const bool isRenewing = IsContractRenewing(contract);
	for (const ContractEnd& end : GetContractEnds(contract, now)){
		if (isRenewing && end.state == CS_EXPIRED){
			continue;
		}

		retVal.endsAt = end.time;
		retVal.endState = end.state;

		break;
	}

	return retVal;
}


bool IsContractRenewing(const IContractInfo& contract)
{
	bool hasNotice = false;
	for (const IContractInfo::Party& party : contract.GetParties()){
		hasNotice = hasNotice || party.nonRenewalNoticeAt.isValid();
	}

	const bool hasFirstEnd = contract.GetValidUntil().isValid() || contract.GetTermDays() > 0;

	return hasFirstEnd && contract.IsAutoRenew() && contract.GetRenewalPeriodDays() > 0 && !hasNotice;
}


bool IsContractInForce(const IContractInfo& contract, const QDateTime& now)
{
	return ComputeContractState(contract, now).state == CS_ACTIVE;
}


bool IsLinkInForce(const IContractInfo& contract, const IContractInfo::Link& link, const QDateTime& now)
{
	if (!IsContractInForce(contract, now)){
		return false;
	}

	if ((link.validFrom.isValid() && now < link.validFrom) || (link.validUntil.isValid() && now >= link.validUntil)){
		return false;
	}

	const IContractInfo::Parties parties = contract.GetParties();
	const int partyAIndex = FindContractParty(parties, link.tenantAId);
	const int partyBIndex = FindContractParty(parties, link.tenantBId);

	return partyAIndex >= 0 && partyBIndex >= 0
				&& IsPartyBoundAt(contract, parties[partyAIndex], now)
				&& IsPartyBoundAt(contract, parties[partyBIndex], now);
}


bool IsAllocationInForce(const IContractInfo& contract, const IContractInfo::Allocation& allocation, const QDateTime& now)
{
	QDateTime validFrom;
	QDateTime validUntil;
	if (!IsContractInForce(contract, now) || !GetAllocationWindow(contract, allocation, validFrom, validUntil)){
		return false;
	}

	return !(validFrom.isValid() && now < validFrom) && !(validUntil.isValid() && now >= validUntil);
}


bool GetAllocationWindow(const IContractInfo& contract, const IContractInfo::Allocation& allocation, QDateTime& validFrom, QDateTime& validUntil)
{
	const IContractInfo::Links links = contract.GetLinks();
	const int linkIndex = FindContractLink(links, allocation.linkId);
	if (linkIndex < 0 || !links[linkIndex].Connects(allocation.grantorTenantId, allocation.granteeTenantId) || !contract.GetSignedAt().isValid()){
		return false;
	}

	const IContractInfo::Link& link = links[linkIndex];
	validFrom = link.validFrom;
	if (allocation.validFrom.isValid() && (!validFrom.isValid() || allocation.validFrom > validFrom)){
		validFrom = allocation.validFrom;
	}

	validUntil = EarlierOf(link.validUntil, allocation.validUntil);

	// Both parties of the link bound it, until one of them leaves
	const IContractInfo::Parties parties = contract.GetParties();
	for (const QByteArray& tenantId : {link.tenantAId, link.tenantBId}){
		const int partyIndex = FindContractParty(parties, tenantId);
		if (partyIndex < 0){
			return false;
		}

		const IContractInfo::Party& party = parties[partyIndex];
		if (party.state != IContractInfo::PS_SIGNED && party.state != IContractInfo::PS_NOTICE_GIVEN && party.state != IContractInfo::PS_WITHDRAWN){
			return false;
		}

		validUntil = EarlierOf(validUntil, GetPartyLeaveTime(party));
	}

	return true;
}


bool CanPartyGiveAllocations(const IContractInfo& contract, const QByteArray& tenantId, const QDateTime& now)
{
	const ContractState state = ComputeContractState(contract, now).state;
	if (state == CS_CANCELLED || state == CS_EXPIRED || state == CS_TERMINATED || state == CS_SUPERSEDED){
		return false;
	}

	const IContractInfo::Parties parties = contract.GetParties();
	const int partyIndex = FindContractParty(parties, tenantId);

	return partyIndex >= 0 && parties[partyIndex].state != IContractInfo::PS_DECLINED && parties[partyIndex].state != IContractInfo::PS_WITHDRAWN
				&& !HasPartyLeftBy(parties[partyIndex], now);
}


bool GetLinkPeriod(const IContractInfo& contract, const IContractInfo::Link& link, const QDateTime& now, RelationshipPeriod& period)
{
	if (!contract.GetSignedAt().isValid()){
		return false;
	}

	const ContractStateInfo stateInfo = ComputeContractState(contract, now);

	period.start = stateInfo.effectiveStart;
	if (link.validFrom.isValid() && link.validFrom > period.start){
		period.start = link.validFrom;
	}

	QDateTime end = stateInfo.endedAt;
	end = EarlierOf(end, (link.validUntil.isValid() && link.validUntil <= now) ? link.validUntil : QDateTime());

	for (const IContractInfo::Party& party : contract.GetParties()){
		if ((party.tenantId == link.tenantAId || party.tenantId == link.tenantBId) && HasPartyLeftBy(party, now)){
			end = EarlierOf(end, GetPartyLeaveTime(party));
		}
	}

	period.end = end;

	return true;
}


QByteArray ComputeContractContentHash(const IContractInfo& contract)
{
	QJsonObject root;
	root["name"] = contract.GetName();
	root["description"] = contract.GetDescription();
	root["terms"] = contract.GetTerms();
	root["typeId"] = QString::fromUtf8(contract.GetTypeId());
	root["effectiveFrom"] = TimeText(contract.GetEffectiveFrom());
	root["termDays"] = contract.GetTermDays();
	root["validUntil"] = TimeText(contract.GetValidUntil());
	root["autoRenew"] = contract.IsAutoRenew();
	root["renewalPeriodDays"] = contract.GetRenewalPeriodDays();
	root["renewalNoticeDays"] = contract.GetRenewalNoticeDays();
	root["terminationNoticeDays"] = contract.GetTerminationNoticeDays();

	// Only an internal contract has these terms: the hashes of the other contracts stay as they were
	const bool isInternal = IsInternalContract(contract);
	if (isInternal){
		root["personalAcceptanceRequired"] = contract.IsPersonalAcceptanceRequired();
		root["transitionPeriodDays"] = contract.GetTransitionPeriodDays();
	}

	QMap<QByteArray, QJsonObject> parties;
	for (const IContractInfo::Party& party : contract.GetParties()){
		QJsonObject item;
		item["tenantId"] = QString::fromUtf8(party.tenantId);
		item["roleId"] = QString::fromUtf8(party.roleId);
		if (isInternal){
			item["kind"] = int(party.kind);
		}

		parties.insert(party.tenantId, item);
	}

	QMap<QByteArray, QJsonObject> links;
	for (const IContractInfo::Link& link : contract.GetLinks()){
		QJsonObject item;
		item["linkId"] = QString::fromUtf8(link.linkId);
		item["tenantAId"] = QString::fromUtf8(link.tenantAId);
		item["tenantBId"] = QString::fromUtf8(link.tenantBId);
		item["roleAId"] = QString::fromUtf8(link.roleAId);
		item["roleBId"] = QString::fromUtf8(link.roleBId);
		item["validFrom"] = TimeText(link.validFrom);
		item["validUntil"] = TimeText(link.validUntil);
		item["isMessagingAllowed"] = link.isMessagingAllowed;
		item["isSharingAllowed"] = link.isSharingAllowed;
		links.insert(link.linkId, item);
	}

	QMap<QByteArray, QJsonObject> references;
	for (const IContractInfo::Reference& reference : contract.GetReferences()){
		QJsonObject item;
		item["contractId"] = QString::fromUtf8(reference.contractId);
		item["type"] = int(reference.type);
		references.insert(reference.contractId, item);
	}

	QByteArrayList attachmentHashes;
	for (const IContractInfo::Attachment& attachment : contract.GetAttachments()){
		if (!attachment.isReplaced && IsTermsAttachment(contract, attachment)){
			attachmentHashes.append(attachment.contentHash);
		}
	}

	QMap<QByteArray, QJsonObject> roleSlots;
	for (const IContractInfo::RoleSlot& slot : contract.GetRoleSlots()){
		QJsonObject item;
		item["roleId"] = QString::fromUtf8(slot.roleId);
		item["minCount"] = slot.minCount;
		item["maxCount"] = slot.maxCount;
		roleSlots.insert(slot.roleId, item);
	}

	root["parties"] = ToJsonArray(parties);
	root["links"] = ToJsonArray(links);
	root["references"] = ToJsonArray(references);
	root["roleSlots"] = ToJsonArray(roleSlots);
	root["attachments"] = ToJsonArray(attachmentHashes);

	// The keys of a JSON object are sorted, so equal terms give equal bytes
	const QByteArray canonical = QJsonDocument(root).toJson(QJsonDocument::Compact);

	return QCryptographicHash::hash(canonical, QCryptographicHash::Sha256).toHex();
}


} // namespace imtauth


