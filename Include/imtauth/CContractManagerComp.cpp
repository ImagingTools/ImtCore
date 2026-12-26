// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauth/CContractManagerComp.h>


// Qt includes
#include <QtCore/QCoreApplication>
#include <QtCore/QHash>
#include <QtCore/QSet>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonObject>
#include <QtCore/QUuid>

// STL includes
#include <algorithm>
#include <utility>

// ACF includes
#include <ilog/CMessageContainer.h>
#include <iprm/CParamsSet.h>
#include <iprm/CTextParam.h>
#include <istd/CChangeNotifier.h>

// ImtCore includes
#include <imtauth/CollectionSelection.h>
#include <imtauth/IDocumentShareInfo.h>
#include <imtauth/IRole.h>
#include <imtauth/CProductPermissionSnapshot.h>
#include <imtauth/ContractState.h>
#include <imtauth/TenantEvents.h>
#include <imtauth/IUserGroupInfo.h>
#include <imtauth/imtauth.h>
#include <imtbase/CComplexCollectionFilter.h>


namespace imtauth
{


namespace
{


static const QByteArray s_groupEntityType = QByteArrayLiteral("UserGroups");
static const QByteArray s_partyFilterParamId = QByteArrayLiteral("PartyTenantId");
static const QByteArray s_frameworkFilterParamId = QByteArrayLiteral("FrameworkIds");
static const QByteArray s_pendingEndsFilterParamId = QByteArrayLiteral("PendingEndsOnly");
static const QByteArray s_statesFilterParamId = QByteArrayLiteral("ContractStates");
static const QByteArray s_granteesFilterParamId = QByteArrayLiteral("GranteeTenantIds");
static const QByteArray s_grantorFilterParamId = QByteArrayLiteral("GrantorTenantId");
static const QByteArray s_audienceTenantFilterParamId = QByteArrayLiteral("AudienceTenantId");
static const QByteArray s_offeringFilterParamId = QByteArrayLiteral("OfferingOnly");
static const QByteArray s_offeringUsersFilterParamId = QByteArrayLiteral("OfferingUserIds");
static const QByteArray s_initiatorsFilterParamId = QByteArrayLiteral("InitiatorTenantIds");
static const QByteArray s_partiesFilterParamId = QByteArrayLiteral("PartyTenantIds");
static const QByteArray s_lastNumberFilterParamId = QByteArrayLiteral("LastNumberPrefix");
static const QByteArray s_endingFilterParamId = QByteArrayLiteral("EndingWithinDays");
static const QByteArray s_timeChangesFilterParamId = QByteArrayLiteral("TimeChangesWithin");
static const QByteArray s_endedOffersFilterParamId = QByteArrayLiteral("EndedOffersOnly");


QByteArray CreateId()
{
	return QUuid::createUuid().toByteArray(QUuid::WithoutBraces);
}


QByteArray GetPrivateInfoKey(const QByteArray& contractId, const QByteArray& tenantId)
{
	return contractId + '.' + tenantId;
}


/// Contracts under a framework contract changed at once: other changes of contracts wait meanwhile
constexpr int s_frameworkPortionSize = 50;
/// Seconds until a framework contract is tried again after a contract under it could not be changed; doubled with each failure
constexpr int s_firstFrameworkRetryInterval = 60;
constexpr int s_maxFrameworkRetryInterval = 6 * 60 * 60;


QString FormatDate(const QDateTime& time)
{
	return time.toLocalTime().date().toString(QStringLiteral("dd.MM.yyyy"));
}


/**
	Whether the time alone changes the contract after its last change and not later than \c to. What the last change
	brought itself, the start of a contract in force at once for example, was announced with it.
*/
bool IsChangedByTimeUntil(const IContractInfo& contract, const QDateTime& from, const QDateTime& to)
{
	const QDateTime after = qMax(from, contract.GetUpdatedAt());
	const auto isWithin = [&](const QDateTime& time){
		return time.isValid() && time > after && time <= to;
	};

	const ContractStateSchedule schedule = GetContractStateSchedule(contract, after);
	if (isWithin(schedule.startsAt) || isWithin(schedule.endsAt)){
		return true;
	}

	const IContractInfo::Allocations allocations = contract.GetAllocations();

	return std::any_of(allocations.cbegin(), allocations.cend(), [&](const IContractInfo::Allocation& allocation){
		QDateTime validFrom;
		QDateTime validUntil;

		return GetAllocationWindow(contract, allocation, validFrom, validUntil) && (isWithin(validFrom) || isWithin(validUntil));
	});
}


/**
	Whether the framework ends for the party before the contract under it does. Both ending on the same later day is no
	reason for a notice: the framework is signed a moment earlier.
*/
bool IsFrameworkEndEarlier(const QDateTime& frameworkEnd, const QDateTime& partyEnd, const QDateTime& now)
{
	if (!frameworkEnd.isValid()){
		return false;
	}

	if (!partyEnd.isValid()){
		return true;
	}

	return (frameworkEnd <= now) ? (frameworkEnd < partyEnd) : (frameworkEnd.date() < partyEnd.date());
}


/// The end of the contract itself, without its framework contract and the notices of the parties
QDateTime GetOwnEnd(const IContractInfo& contract, const QDateTime& now)
{
	const QDateTime terminatedAt = contract.GetTerminatedAt();
	const QDateTime periodEnd = IsContractRenewing(contract) ? QDateTime() : GetContractPeriodEnd(contract, now);

	return (!terminatedAt.isValid() || (periodEnd.isValid() && periodEnd < terminatedAt)) ? periodEnd : terminatedAt;
}


/**
	Set the end that the framework contract has now for the party; without an end before the one of the contract itself
	the party stays. An own notice of the party is not touched: the earlier of both counts.
	\param ownEnd	GetOwnEnd of the contract
*/
void SetFrameworkEnd(IContractInfo::Party& party, const QDateTime& frameworkEnd, const QDateTime& ownEnd, const QDateTime& now)
{
	party.frameworkEndAt = IsFrameworkEndEarlier(frameworkEnd, ownEnd, now) ? frameworkEnd : QDateTime();
}


bool IsConcludedState(ContractState state)
{
	return state == CS_SIGNED || state == CS_ACTIVE;
}


bool IsNegotiatedState(ContractState state)
{
	return state == CS_NEGOTIATION || state == CS_SIGNING;
}


bool IsUnknownChannel(IContractInfo::PartyChannel channel)
{
	return channel == IContractInfo::PC_CONNECTION_CODE || channel == IContractInfo::PC_DIRECTORY;
}


/**
	Whether a list of the organization may show the contract: its own, or a sent one it is a party of.
*/
bool IsListedFor(const IContractInfo& contract, const QByteArray& tenantId)
{
	if (contract.GetInitiatorTenantId() == tenantId){
		return true;
	}

	if (!contract.GetSubmittedAt().isValid()){
		return false;
	}

	for (const IContractInfo::Party& party : contract.GetParties()){
		if (party.kind == IContractInfo::PK_ORGANIZATION && party.tenantId == tenantId){
			return true;
		}
	}

	return false;
}


QByteArrayList GetGranteeTenantIds(const IContractInfo& contract, const QByteArray& grantorTenantId)
{
	QByteArrayList retVal;
	for (const IContractInfo::Allocation& allocation : contract.GetAllocations()){
		if (allocation.grantorTenantId == grantorTenantId && !retVal.contains(allocation.granteeTenantId)){
			retVal.append(allocation.granteeTenantId);
		}
	}

	return retVal;
}


/**
	A contract under a framework gives no more than the framework does: the frameworks come before the contracts under them.
*/
void SortFrameworksFirst(ContractInfoList& contracts)
{
	QHash<QByteArray, QByteArray> frameworkIds;
	for (const IContractInfoSharedPtr& contractPtr : std::as_const(contracts)){
		if (!contractPtr.IsValid()){
			continue;
		}

		for (const IContractInfo::Reference& reference : contractPtr->GetReferences()){
			if (reference.type == IContractInfo::RT_FRAMEWORK){
				frameworkIds.insert(contractPtr->GetContractId(), reference.contractId);
			}
		}
	}

	if (frameworkIds.isEmpty()){
		return;
	}

	// Bounded by the size of the list: references looping must not hang
	QHash<QByteArray, int> depths;
	for (const IContractInfoSharedPtr& contractPtr : std::as_const(contracts)){
		if (!contractPtr.IsValid()){
			continue;
		}

		int depth = 0;
		QByteArray contractId = contractPtr->GetContractId();
		while (frameworkIds.contains(contractId) && depth < contracts.size()){
			contractId = frameworkIds.value(contractId);
			++depth;
		}

		depths.insert(contractPtr->GetContractId(), depth);
	}

	std::stable_sort(contracts.begin(), contracts.end(), [&depths](const IContractInfoSharedPtr& first, const IContractInfoSharedPtr& second){
		return depths.value(first.IsValid() ? first->GetContractId() : QByteArray()) < depths.value(second.IsValid() ? second->GetContractId() : QByteArray());
	});
}


} // anonymous namespace


// reimplemented (imtauth::IContractProvider)

IContractInfoUniquePtr CContractManagerComp::GetContract(const QByteArray& contractId) const
{
	return ReadContract(contractId);
}


ContractInfoList CContractManagerComp::GetContractsOfParty(const QByteArray& tenantId, const QByteArray& productId, bool* isReadPtr) const
{
	ContractInfoList retVal;
	if (isReadPtr != nullptr){
		*isReadPtr = false;
	}

	if (tenantId.isEmpty()){
		return retVal;
	}

	QByteArrayList contractIds;
	bool isCached = false;
	quint64 generation = 0;
	{
		QMutexLocker locker(&m_cacheMutex);
		generation = m_cacheGeneration;
		const QByteArray cacheKey = tenantId + ":" + productId;
		const QByteArrayList* cachedIdsPtr = m_partyContractIdsCache.object(cacheKey);
		if (cachedIdsPtr != nullptr){
			contractIds = *cachedIdsPtr;
			isCached = true;
		}
	}

	bool isRead = true;
	if (!isCached){
		iprm::CTextParam partyParam;
		partyParam.SetText(QString::fromUtf8(tenantId));
		iprm::CParamsSet filterParams;
		filterParams.SetEditableParameter(s_partyFilterParamId, &partyParam);
		iprm::CTextParam productParam;
		productParam.SetText(QString::fromUtf8(productId));
		filterParams.SetEditableParameter("ProductId", &productParam);

		ilog::CMessageContainer readErrors;
		contractIds = m_contractCollectionCompPtr->GetElementIds(0, -1, &filterParams, &readErrors);
		isRead = readErrors.GetWorstCategory() < istd::IInformationProvider::IC_ERROR;
	}

	QByteArrayList partyContractIds;
	std::vector<IContractInfoUniquePtr> contracts = ReadContracts(contractIds, isRead);
	for (qsizetype index = 0; index < contractIds.size(); ++index){
		const QByteArray& contractId = contractIds[index];
		IContractInfoUniquePtr& contractPtr = contracts[size_t(index)];
		if (!contractPtr.IsValid()){
			continue;
		}

		// A collection that does not know the filter gives every contract
		if (FindContractParty(contractPtr->GetParties(), tenantId) < 0
				|| (!productId.isEmpty() && contractPtr->GetProductId() != productId)){
			continue;
		}

		partyContractIds.append(contractId);

		// The draft is the business of its initiator
		if (contractPtr->GetSubmittedAt().isValid() || contractPtr->GetInitiatorTenantId() == tenantId){
			retVal.append(IContractInfoSharedPtr::CreateFromUnique(std::move(contractPtr)));
		}
	}

	if (isRead && !isCached){
		QMutexLocker locker(&m_cacheMutex);
		if (m_cacheGeneration == generation){
			m_partyContractIdsCache.insert(tenantId + ":" + productId, new QByteArrayList(partyContractIds), qMax<qsizetype>(1, partyContractIds.size()));
		}
	}

	if (isReadPtr != nullptr){
		*isReadPtr = isRead;
	}

	return retVal;
}


ContractInfoList CContractManagerComp::GetUnendedContractsOfParty(const QByteArray& tenantId, const QByteArray& productId, bool* isReadPtr) const
{
	if (isReadPtr != nullptr){
		*isReadPtr = false;
	}

	if (tenantId.isEmpty() || productId.isEmpty()){
		return ContractInfoList();
	}

	iprm::CTextParam partyParam;
	partyParam.SetText(QString::fromUtf8(tenantId));
	iprm::CTextParam productParam;
	productParam.SetText(QString::fromUtf8(productId));
	iprm::CParamsSet filterParams;
	filterParams.SetEditableParameter(s_partyFilterParamId, &partyParam);
	filterParams.SetEditableParameter("ProductId", &productParam);

	// Every state but the ended ones, as CanPartyGiveAllocations
	bool isRead = false;
	const ContractInfoList contracts = ReadContractsInStates(
				{CS_DRAFT, CS_NEGOTIATION, CS_SIGNING, CS_REJECTED, CS_SIGNED, CS_ACTIVE}, filterParams, &isRead);

	// A collection that does not know the filter gives every contract
	ContractInfoList retVal;
	for (const IContractInfoSharedPtr& contractPtr : contracts){
		if (FindContractParty(contractPtr->GetParties(), tenantId) >= 0 && contractPtr->GetProductId() == productId
					&& (contractPtr->GetSubmittedAt().isValid() || contractPtr->GetInitiatorTenantId() == tenantId)){
			retVal.append(contractPtr);
		}
	}

	if (isReadPtr != nullptr){
		*isReadPtr = isRead;
	}

	return retVal;
}


ContractInfoList CContractManagerComp::GetContractsEndingWithin(int days, QByteArray& cursor, int count, bool* isReadPtr) const
{
	iprm::CTextParam daysParam;
	daysParam.SetText(QString::number(days));
	iprm::CParamsSet filterParams;
	filterParams.SetEditableParameter(s_endingFilterParamId, &daysParam);

	// The stored state of one that started since is the signed one
	return ReadContractsInStates({CS_SIGNED, CS_ACTIVE}, filterParams, isReadPtr, &cursor, qMax(1, count));
}


QByteArrayList CContractManagerComp::GetOfferingContractIds(
			const QByteArrayList& initiatorTenantIds,
			const QByteArrayList& userIds,
			bool* isReadPtr) const
{
	iprm::CTextParam offeringParam;
	offeringParam.SetText(QStringLiteral("1"));
	iprm::CTextParam initiatorsParam;
	initiatorsParam.SetText(QString::fromUtf8(initiatorTenantIds.join(',')));
	iprm::CTextParam usersParam;
	usersParam.SetText(userIds.join(','));
	iprm::CTextParam statesParam;
	statesParam.SetText(QStringLiteral("%1,%2").arg(int(CS_SIGNED)).arg(int(CS_ACTIVE)));
	iprm::CParamsSet filterParams;
	filterParams.SetEditableParameter(s_offeringFilterParamId, &offeringParam);
	filterParams.SetEditableParameter(s_statesFilterParamId, &statesParam);
	if (!initiatorTenantIds.isEmpty()){
		filterParams.SetEditableParameter(s_initiatorsFilterParamId, &initiatorsParam);
	}

	if (!userIds.isEmpty()){
		filterParams.SetEditableParameter(s_offeringUsersFilterParamId, &usersParam);
	}

	ilog::CMessageContainer readErrors;
	const QByteArrayList retVal = m_contractCollectionCompPtr->GetElementIds(0, -1, &filterParams, &readErrors);
	if (isReadPtr != nullptr){
		*isReadPtr = readErrors.GetWorstCategory() < istd::IInformationProvider::IC_ERROR;
	}

	return retVal;
}


ContractInfoList CContractManagerComp::GetOfferingContracts(const QByteArrayList& initiatorTenantIds, const QByteArrayList& partyIds, bool* isReadPtr) const
{
	iprm::CTextParam offeringParam;
	offeringParam.SetText(QStringLiteral("1"));
	iprm::CTextParam initiatorsParam;
	initiatorsParam.SetText(QString::fromUtf8(initiatorTenantIds.join(',')));
	iprm::CTextParam partiesParam;
	partiesParam.SetText(QString::fromUtf8(partyIds.join(',')));
	iprm::CParamsSet filterParams;
	filterParams.SetEditableParameter(s_offeringFilterParamId, &offeringParam);
	if (!initiatorTenantIds.isEmpty()){
		filterParams.SetEditableParameter(s_initiatorsFilterParamId, &initiatorsParam);
	}

	if (!partyIds.isEmpty()){
		filterParams.SetEditableParameter(s_partiesFilterParamId, &partiesParam);
	}

	// A collection that does not know the filter gives more: only the offering contracts of the request count
	ContractInfoList retVal;
	for (const IContractInfoSharedPtr& contractPtr : ReadContractsInStates({CS_SIGNED, CS_ACTIVE}, filterParams, isReadPtr)){
		if (!IsInternalContract(*contractPtr) || (!contractPtr->IsPersonalAcceptanceRequired() && FindAudienceParty(*contractPtr) < 0)
					|| (!initiatorTenantIds.isEmpty() && !initiatorTenantIds.contains(contractPtr->GetInitiatorTenantId()))){
			continue;
		}

		bool isOfParty = partyIds.isEmpty();
		for (const IContractInfo::Party& party : contractPtr->GetParties()){
			isOfParty = isOfParty || partyIds.contains(party.tenantId);
		}

		if (isOfParty){
			retVal.append(contractPtr);
		}
	}

	return retVal;
}


ContractInfoList CContractManagerComp::ReadContractsInStates(
			const QList<int>& states,
			iprm::CParamsSet& filterParams,
			bool* isReadPtr,
			QByteArray* cursorPtr,
			int count) const
{
	QStringList stateTexts;
	for (int state : states){
		stateTexts.append(QString::number(state));
	}

	iprm::CTextParam statesParam;
	statesParam.SetText(stateTexts.join(QLatin1Char(',')));
	filterParams.SetEditableParameter(s_statesFilterParamId, &statesParam);

	// A portion by the IDs after the cursor: the portions stay whole while contracts change between them
	imtbase::CComplexCollectionFilter portionFilter;
	if (cursorPtr != nullptr){
		imtbase::IComplexCollectionFilter::FieldMetaInfo ascending;
		ascending.flags = imtbase::IComplexCollectionFilter::SO_SORT;
		ascending.sortingOrder = imtbase::IComplexCollectionFilter::SO_ASC;
		portionFilter.SetFields({imtbase::IComplexCollectionFilter::FieldInfo(QByteArrayLiteral("Id"), ascending)});
		if (!cursorPtr->isEmpty()){
			imtbase::IComplexCollectionFilter::FilterExpression after;
			after.fieldFilters << imtbase::IComplexCollectionFilter::FieldFilter(
						QByteArrayLiteral("Id"), QString::fromUtf8(*cursorPtr), imtbase::IComplexCollectionFilter::FO_GREATER);
			portionFilter.SetFilterExpression(after);
		}

		filterParams.SetEditableParameter("ComplexFilter", &portionFilter);
	}

	const int portionSize = (cursorPtr != nullptr) ? qMax(1, count) : -1;
	ilog::CMessageContainer readErrors;
	const QByteArrayList contractIds = m_contractCollectionCompPtr->GetElementIds(0, portionSize, &filterParams, &readErrors);
	bool isRead = readErrors.GetWorstCategory() < istd::IInformationProvider::IC_ERROR;
	if (cursorPtr != nullptr){
		*cursorPtr = (isRead && contractIds.size() >= portionSize) ? contractIds.last() : QByteArray();
	}

	const QDateTime now = QDateTime::currentDateTimeUtc();
	ContractInfoList retVal;
	std::vector<IContractInfoUniquePtr> contracts = ReadContracts(contractIds, isRead);
	for (qsizetype index = 0; index < contractIds.size(); ++index){
		const QByteArray& contractId = contractIds[index];
		IContractInfoUniquePtr& contractPtr = contracts[size_t(index)];
		if (!contractPtr.IsValid()){
			continue;
		}

		// The stored state is the one of the last change: time may have ended the contract since
		if (states.contains(ComputeContractState(*contractPtr, now).state)){
			retVal.append(IContractInfoSharedPtr::CreateFromUnique(std::move(contractPtr)));
		}
	}

	if (isReadPtr != nullptr){
		*isReadPtr = isRead;
	}

	return retVal;
}

bool CContractManagerComp::ListContracts(const ContractListRequest& request, ContractListPage& page) const
{
	page = ContractListPage();
	if (request.tenantId.isEmpty() || request.tenantId.contains(',')){
		return false;
	}

	QByteArrayList groupIds;
	if (!request.memberUserId.isEmpty() && !ReadMemberGroupIds(request.memberUserId, request.tenantId, groupIds)){
		return false;
	}

	iprm::CParamsSet filterParams;
	iprm::CTextParam tenantParam;
	tenantParam.SetText(QString::fromUtf8(request.tenantId));
	filterParams.SetEditableParameter("ListTenantId", &tenantParam);
	iprm::CTextParam organizationParam;
	organizationParam.SetText(request.includeOrganization ? QStringLiteral("1") : QStringLiteral("0"));
	filterParams.SetEditableParameter("ListOrganization", &organizationParam);
	iprm::CTextParam groupsParam;
	groupsParam.SetText(QString::fromUtf8(groupIds.join(',')));
	filterParams.SetEditableParameter("ListGroupIds", &groupsParam);

	// The contracts addressing the user: it need not be a member, e.g. a user the organization created
	QSet<QByteArray> audienceContractIds;
	iprm::CTextParam audienceUserParam;
	if (!request.memberUserId.isEmpty()){
		UserAudienceEntries audienceEntries;
		if (!m_contractAudienceCompPtr->GetUserAudiences(request.memberUserId, audienceEntries)){
			return false;
		}

		for (const UserAudienceEntry& entry : std::as_const(audienceEntries)){
			audienceContractIds.insert(entry.contractId);
		}

		audienceUserParam.SetText(QString::fromUtf8(request.memberUserId));
		filterParams.SetEditableParameter("ListAudienceUserId", &audienceUserParam);
	}
	iprm::CTextParam textParam;
	textParam.SetText(request.text);
	filterParams.SetEditableParameter("ListText", &textParam);
	iprm::CTextParam sentOnlyParam;
	sentOnlyParam.SetText(request.sentOnly ? QStringLiteral("1") : QStringLiteral("0"));
	filterParams.SetEditableParameter("ListSentOnly", &sentOnlyParam);
	iprm::CTextParam excludedParam;
	excludedParam.SetText(QString::fromUtf8(request.excludedContractId));
	filterParams.SetEditableParameter("ListExcludedId", &excludedParam);
	iprm::CTextParam partyParam;
	partyParam.SetText(QString::fromUtf8(request.counterpartyId));
	filterParams.SetEditableParameter("ListPartyId", &partyParam);
	iprm::CTextParam productParam;
	productParam.SetText(QString::fromUtf8(request.productId));
	filterParams.SetEditableParameter("ProductId", &productParam);

	// The most recently changed first; the ID keeps the order of the pages stable
	imtbase::IComplexCollectionFilter::FieldMetaInfo descending;
	descending.flags = imtbase::IComplexCollectionFilter::SO_SORT;
	descending.sortingOrder = imtbase::IComplexCollectionFilter::SO_DESC;
	imtbase::IComplexCollectionFilter::FieldMetaInfo ascending;
	ascending.flags = imtbase::IComplexCollectionFilter::SO_SORT;
	ascending.sortingOrder = imtbase::IComplexCollectionFilter::SO_ASC;
	imtbase::CComplexCollectionFilter sortFilter;
	sortFilter.SetFields({
				imtbase::IComplexCollectionFilter::FieldInfo(QByteArrayLiteral("UpdatedAt"), descending),
				imtbase::IComplexCollectionFilter::FieldInfo(QByteArrayLiteral("Id"), ascending)});
	filterParams.SetEditableParameter("ComplexFilter", &sortFilter);

	ilog::CMessageContainer readErrors;
	page.totalCount = m_contractCollectionCompPtr->GetElementsCount(&filterParams, &readErrors);
	const QByteArrayList contractIds = (request.count == 0)
				? QByteArrayList()
				: m_contractCollectionCompPtr->GetElementIds(qMax(0, request.offset), request.count, &filterParams, &readErrors);
	bool isRead = readErrors.GetWorstCategory() < istd::IInformationProvider::IC_ERROR && page.totalCount >= 0;

	const QSet<QByteArray> groupSet(groupIds.begin(), groupIds.end());
	const QDateTime now = QDateTime::currentDateTimeUtc();
	std::vector<IContractInfoUniquePtr> contracts = ReadContracts(contractIds, isRead);
	for (qsizetype index = 0; index < contractIds.size(); ++index){
		const QByteArray& contractId = contractIds[index];
		IContractInfoUniquePtr& contractPtr = contracts[size_t(index)];
		if (!contractPtr.IsValid()){
			continue;
		}

		// A collection that does not know the list filter gives every contract: one of another organization is never shown
		if (!IsListedFor(*contractPtr, request.tenantId)){
			continue;
		}

		// The selection by the stored state is wider than now: a contract that ended since is no longer binding
		if ((!groupSet.isEmpty() || audienceContractIds.contains(contractId)) && contractPtr->GetInitiatorTenantId() == request.tenantId
					&& IsInternalContract(*contractPtr) && IsConcludedState(ComputeContractState(*contractPtr, now).state)){
			for (const IContractInfo::Party& party : contractPtr->GetParties()){
				const bool isOfUser = (party.kind == IContractInfo::PK_GROUP && groupSet.contains(party.tenantId))
							|| (party.kind == IContractInfo::PK_AUDIENCE && audienceContractIds.contains(contractId));
				if (isOfUser && IsPartyBoundAt(*contractPtr, party, now)){
					page.memberContractIds.insert(contractId);
				}
			}
		}

		page.contracts.append(IContractInfoSharedPtr::CreateFromUnique(std::move(contractPtr)));
	}

	return isRead;
}



bool CContractManagerComp::ReadMemberGroupIds(const QByteArray& userId, const QByteArray& tenantId, QByteArrayList& groupIds) const
{
	groupIds.clear();

	bool isRead = true;
	ITenantMembershipUniquePtr membershipPtr = m_membershipManagerCompPtr->FindMembership(userId, tenantId, &isRead);
	if (!isRead){
		return false;
	}

	if (!membershipPtr.IsValid() || !membershipPtr->IsActive()){
		return true;
	}

	QSet<QByteArray> userGroupIds;
	if (!ReadUserGroupIds(*m_userCollectionCompPtr, *m_groupCollectionCompPtr, userId, userGroupIds)){
		return false;
	}

	for (const QByteArray& groupId : std::as_const(userGroupIds)){
		// An ID is a list item of the filter: one with a separator cannot be a group of a contract
		if (!groupId.isEmpty() && !groupId.contains(',')){
			groupIds.append(groupId);
		}
	}

	std::sort(groupIds.begin(), groupIds.end());

	return true;
}


bool CContractManagerComp::ListUserContracts(const UserContractListRequest& request, UserContractPage& page) const
{
	page = UserContractPage();
	if (request.userId.isEmpty()){
		return false;
	}

	// The groups of the user in every organization, with their parents; the provider keeps the organizations it belongs to
	QSet<QByteArray> userGroupIds;
	if (!ReadUserGroupIds(*m_userCollectionCompPtr, *m_groupCollectionCompPtr, request.userId, userGroupIds) && userGroupIds.isEmpty()){
		return false;
	}

	UserContractListRequest userRequest = request;
	userRequest.groupIds = QByteArrayList(userGroupIds.cbegin(), userGroupIds.cend());
	std::sort(userRequest.groupIds.begin(), userRequest.groupIds.end());

	return m_userContractProviderCompPtr->ListUserContracts(userRequest, page);
}


ContractInfoList CContractManagerComp::GetContractsGivingTo(
			const QByteArrayList& granteeTenantIds,
			const QByteArray& grantorTenantId,
			const QByteArray& productId,
			bool* isReadPtr) const
{
	ContractInfoList retVal;
	if (isReadPtr != nullptr){
		*isReadPtr = !productId.isEmpty();
	}

	QByteArrayList grantees;
	for (const QByteArray& granteeId : granteeTenantIds){
		// An ID is a list item of the filter: one with a separator cannot be a grantee
		if (!granteeId.isEmpty() && !granteeId.contains(',') && !grantees.contains(granteeId)){
			grantees.append(granteeId);
		}
	}

	if (grantees.isEmpty() || productId.isEmpty()){
		return retVal;
	}

	std::sort(grantees.begin(), grantees.end());
	const QByteArray cacheKey = grantees.join(',') + '|' + grantorTenantId + '|' + productId;

	QByteArrayList contractIds;
	bool isCached = false;
	quint64 generation = 0;
	{
		QMutexLocker locker(&m_cacheMutex);
		generation = m_contractGeneration;
		const GrantContractIds* cachedPtr = m_grantContractIdsCache.object(cacheKey);
		if (cachedPtr != nullptr && cachedPtr->generation == generation){
			contractIds = cachedPtr->contractIds;
			isCached = true;
		}
	}

	bool isRead = true;
	if (!isCached){
		iprm::CTextParam granteesParam;
		granteesParam.SetText(QString::fromUtf8(grantees.join(',')));
		iprm::CTextParam grantorParam;
		grantorParam.SetText(QString::fromUtf8(grantorTenantId));
		iprm::CTextParam productParam;
		productParam.SetText(QString::fromUtf8(productId));
		iprm::CParamsSet filterParams;
		filterParams.SetEditableParameter(s_granteesFilterParamId, &granteesParam);
		filterParams.SetEditableParameter(s_grantorFilterParamId, &grantorParam);
		filterParams.SetEditableParameter("ProductId", &productParam);

		ilog::CMessageContainer readErrors;
		contractIds = m_contractCollectionCompPtr->GetElementIds(0, -1, &filterParams, &readErrors);
		isRead = readErrors.GetWorstCategory() < istd::IInformationProvider::IC_ERROR;
		if (isRead){
			QMutexLocker locker(&m_cacheMutex);
			if (m_contractGeneration == generation){
				m_grantContractIdsCache.insert(cacheKey, new GrantContractIds{generation, contractIds});
			}
		}
	}

	const QSet<QByteArray> granteeSet(grantees.begin(), grantees.end());
	std::vector<IContractInfoUniquePtr> contracts = ReadContracts(contractIds, isRead);
	for (qsizetype index = 0; index < contractIds.size(); ++index){
		const QByteArray& contractId = contractIds[index];
		IContractInfoUniquePtr& contractPtr = contracts[size_t(index)];
		if (!contractPtr.IsValid()){
			continue;
		}

		// A collection that does not know the filter gives every contract: only a real allocation counts
		bool isGiving = false;
		for (const IContractInfo::Allocation& allocation : contractPtr->GetAllocations()){
			isGiving = isGiving || (granteeSet.contains(allocation.granteeTenantId)
						&& (grantorTenantId.isEmpty() || allocation.grantorTenantId == grantorTenantId));
		}

		if (isGiving && contractPtr->GetProductId() == productId && contractPtr->GetSubmittedAt().isValid()){
			retVal.append(IContractInfoSharedPtr::CreateFromUnique(std::move(contractPtr)));
		}
	}

	if (isReadPtr != nullptr){
		*isReadPtr = isRead;
	}

	return retVal;
}


ContractInfoList CContractManagerComp::GetAudienceContracts(const QByteArray& tenantId, const QByteArray& productId, bool* isReadPtr) const
{
	ContractInfoList retVal;
	if (isReadPtr != nullptr){
		*isReadPtr = false;
	}

	if (tenantId.isEmpty() || productId.isEmpty()){
		return retVal;
	}

	iprm::CTextParam audienceParam;
	audienceParam.SetText(QString::fromUtf8(tenantId));
	iprm::CTextParam productParam;
	productParam.SetText(QString::fromUtf8(productId));
	iprm::CParamsSet filterParams;
	filterParams.SetEditableParameter(s_audienceTenantFilterParamId, &audienceParam);
	filterParams.SetEditableParameter("ProductId", &productParam);

	ilog::CMessageContainer readErrors;
	const QByteArrayList contractIds = m_contractCollectionCompPtr->GetElementIds(0, -1, &filterParams, &readErrors);
	bool isRead = readErrors.GetWorstCategory() < istd::IInformationProvider::IC_ERROR;

	const QDateTime now = QDateTime::currentDateTimeUtc();
	std::vector<IContractInfoUniquePtr> contracts = ReadContracts(contractIds, isRead);
	for (qsizetype index = 0; index < contractIds.size(); ++index){
		const QByteArray& contractId = contractIds[index];
		IContractInfoUniquePtr& contractPtr = contracts[size_t(index)];
		if (!contractPtr.IsValid()){
			continue;
		}

		// A collection that does not know the filter gives every contract
		if (contractPtr->GetInitiatorTenantId() != tenantId || contractPtr->GetProductId() != productId || FindAudienceParty(*contractPtr) < 0
					|| !IsConcludedState(ComputeContractState(*contractPtr, now).state)){
			continue;
		}

		retVal.append(IContractInfoSharedPtr::CreateFromUnique(std::move(contractPtr)));
	}

	if (isReadPtr != nullptr){
		*isReadPtr = isRead;
	}

	return retVal;
}


QByteArrayList CContractManagerComp::GetEndedGroupContractIds(bool* isReadPtr) const
{
	// The state at this moment comes from the schedule of the rows: an end reached by a date has no mutation
	iprm::CTextParam endedParam;
	endedParam.SetText(QStringLiteral("1"));
	iprm::CParamsSet filterParams;
	filterParams.SetEditableParameter(s_endedOffersFilterParamId, &endedParam);

	ilog::CMessageContainer readErrors;
	const QByteArrayList contractIds = m_contractCollectionCompPtr->GetElementIds(0, -1, &filterParams, &readErrors);
	if (isReadPtr != nullptr){
		*isReadPtr = readErrors.GetWorstCategory() < istd::IInformationProvider::IC_ERROR;
	}

	return contractIds;
}


IContractPartyPrivateInfoUniquePtr CContractManagerComp::GetPrivateInfo(const QByteArray& contractId, const QByteArray& tenantId) const
{
	return ReadPrivateInfo(contractId, tenantId);
}


bool CContractManagerComp::ListEvents(const ContractEventListRequest& request, ContractEventPage& page) const
{
	return m_journalCompPtr->ListEvents(request, page);
}


IContractMemberAcceptanceUniquePtr CContractManagerComp::GetMemberAcceptance(const QByteArray& contractId, const QByteArray& userId, bool* isReadPtr) const
{
	if (isReadPtr != nullptr){
		*isReadPtr = false;
	}

	if (contractId.isEmpty() || userId.isEmpty()){
		return nullptr;
	}

	const QByteArray key = GetPrivateInfoKey(contractId, userId);
	IContractMemberAcceptanceSharedPtr storedPtr;
	quint64 generation = 0;
	bool isCached = false;
	{
		QMutexLocker locker(&m_cacheMutex);
		generation = m_cacheGeneration;
		const IContractMemberAcceptanceSharedPtr* cachedPtr = m_acceptanceCache.object(key);
		if (cachedPtr != nullptr){
			storedPtr = *cachedPtr;
			isCached = true;
		}
	}

	if (!isCached){
		imtbase::IObjectCollection::DataPtr dataPtr;
		if (m_acceptanceCollectionCompPtr->GetObjectData(key, dataPtr)){
			IContractMemberAcceptanceUniquePtr readPtr = m_acceptanceFactoryCompPtr.CreateInstance();
			const IContractMemberAcceptance* readAcceptancePtr = dynamic_cast<const IContractMemberAcceptance*>(dataPtr.GetPtr());
			if (!readPtr.IsValid() || readAcceptancePtr == nullptr || !readPtr->CopyFrom(*readAcceptancePtr)){
				return nullptr;
			}

			storedPtr = IContractMemberAcceptanceSharedPtr::CreateFromUnique(std::move(readPtr));
		}
		else{
			// No answer, or an answer that could not be read: only the answer of this user is looked for, a contract may have
			// tens of thousands of them
			CollectionSelection::FilterExpression answerFilter = CollectionSelection::ColumnEquals("ContractId", contractId);
			answerFilter.fieldFilters << CollectionSelection::FieldFilter("UserId", QString::fromUtf8(userId));
			bool isRead = true;
			const QByteArrayList ids = CollectionSelection::SelectIds(*m_acceptanceCollectionCompPtr, answerFilter, QByteArrayList(), &isRead);
			if (!isRead || ids.contains(key)){
				return nullptr;
			}
		}

		QMutexLocker locker(&m_cacheMutex);
		if (m_cacheGeneration == generation){
			m_acceptanceCache.insert(key, new IContractMemberAcceptanceSharedPtr(storedPtr));
		}
	}

	if (isReadPtr != nullptr){
		*isReadPtr = true;
	}

	if (!storedPtr.IsValid()){
		return nullptr;
	}

	IContractMemberAcceptanceUniquePtr retVal = m_acceptanceFactoryCompPtr.CreateInstance();
	if (!retVal.IsValid() || !retVal->CopyFrom(*storedPtr)){
		if (isReadPtr != nullptr){
			*isReadPtr = false;
		}

		return nullptr;
	}

	return retVal;
}


ContractMemberAcceptanceList CContractManagerComp::GetMemberAcceptances(const QByteArray& contractId, const QByteArrayList& userIds, bool* isReadPtr) const
{
	ContractMemberAcceptanceList retVal;
	bool isRead = true;
	const QSet<QByteArray> askedIds(userIds.cbegin(), userIds.cend());
	const QByteArrayList uniqueIds(askedIds.cbegin(), askedIds.cend());

	// Only the answers of these users, a portion of them per query: the table has the IDs as text
	for (qsizetype index = 0; index < uniqueIds.size() && !contractId.isEmpty(); index += s_acceptancePortionSize){
		CollectionSelection::FilterExpression users;
		users.logicalOperation = imtbase::IComplexCollectionFilter::LO_OR;
		for (const QByteArray& userId : uniqueIds.mid(index, s_acceptancePortionSize)){
			if (!userId.isEmpty()){
				users.fieldFilters << CollectionSelection::FieldFilter("UserId", QString::fromUtf8(userId));
			}
		}

		if (users.fieldFilters.isEmpty()){
			continue;
		}

		CollectionSelection::FilterExpression selection = CollectionSelection::ColumnEquals("ContractId", contractId);
		selection.filterExpressions << users;
		isRead = CollectionSelection::ReadObjects(
					*m_acceptanceCollectionCompPtr,
					selection,
					[this, &contractId, &askedIds, &retVal](const QByteArray&, const imtbase::IObjectCollection::DataPtr& dataPtr){
			const auto* storedPtr = dynamic_cast<const IContractMemberAcceptance*>(dataPtr.GetPtr());
			IContractMemberAcceptanceUniquePtr acceptancePtr = m_acceptanceFactoryCompPtr.CreateInstance();
			if (storedPtr == nullptr || !acceptancePtr.IsValid() || !acceptancePtr->CopyFrom(*storedPtr)){
				return false;
			}

			// A collection that does not know the filter gives every answer
			if (acceptancePtr->GetContractId() == contractId && askedIds.contains(acceptancePtr->GetUserId())){
				retVal.append(IContractMemberAcceptanceSharedPtr::CreateFromUnique(std::move(acceptancePtr)));
			}

			return true;
		},
					{QByteArrayLiteral("ContractId"), QByteArrayLiteral("UserId")}) && isRead;
	}

	if (isReadPtr != nullptr){
		*isReadPtr = isRead;
	}

	return retVal;
}


bool CContractManagerComp::GetContractMembers(const QByteArray& contractId, ContractMembers& members) const
{
	members.clear();

	IContractInfoUniquePtr contractPtr = ReadContract(contractId);
	if (!contractPtr.IsValid()){
		return false;
	}

	return ReadContractMembers(*contractPtr, QDateTime::currentDateTimeUtc(), members);
}

bool CContractManagerComp::ListContractMembers(const ContractMemberListRequest& request, ContractMemberPage& page) const
{
	page = ContractMemberPage();

	IContractInfoUniquePtr contractPtr = ReadContract(request.contractId);
	if (!contractPtr.IsValid()){
		return false;
	}

	if (!IsInternalContract(*contractPtr)){
		return true;
	}

	const QDateTime now = QDateTime::currentDateTimeUtc();
	const int offset = qMax(0, request.offset);

	// Selected, counted and cut in the database: a group can have tens of thousands of users
	QByteArrayList boundGroupIds;
	QHash<QByteArray, QByteArrayList> parentGroups;
	ContractGroupMemberScope scope;
	if (!ReadMemberScope(*contractPtr, now, boundGroupIds, parentGroups, scope)){
		return false;
	}

	if (boundGroupIds.isEmpty()){
		return true;
	}

	ContractGroupMemberListRequest listRequest;
	listRequest.scope = scope;
	listRequest.text = request.text;
	listRequest.answer = request.answer;
	listRequest.offset = offset;
	listRequest.count = request.count;
	ContractGroupMemberPage groupPage;
	if (!m_groupMembersCompPtr->ListMembers(listRequest, groupPage)){
		return false;
	}

	page.totalCount = groupPage.totalCount;
	page.memberCount = groupPage.memberCount;
	page.acceptedCount = groupPage.acceptedCount;
	page.declinedCount = groupPage.declinedCount;
	for (const ContractGroupMemberEntry& entry : std::as_const(groupPage.entries)){
		ContractMemberRow row;
		row.member.userId = entry.userId;
		row.member.userName = entry.userName;
		row.member.groupIds = GetBoundGroupsOf(entry.groupIds, boundGroupIds, parentGroups);
		row.answer = int(entry.answer);
		row.answeredAt = entry.answeredAt;
		row.comment = entry.comment;
		page.rows.append(row);
	}

	return true;
}


bool CContractManagerComp::FilterContractMembers(const QByteArray& contractId, const QByteArrayList& userIds, QByteArrayList& memberIds) const
{
	// The result may be the list asked about
	const QByteArrayList askedIds = userIds;
	memberIds.clear();

	IContractInfoUniquePtr contractPtr = ReadContract(contractId);
	if (!contractPtr.IsValid()){
		return false;
	}

	if (!IsInternalContract(*contractPtr) || askedIds.isEmpty()){
		return true;
	}

	// Only the users asked about are looked up, not every user of the groups
	QByteArrayList boundGroupIds;
	QHash<QByteArray, QByteArrayList> parentGroups;
	ContractGroupMemberScope scope;
	if (!ReadMemberScope(*contractPtr, QDateTime::currentDateTimeUtc(), boundGroupIds, parentGroups, scope)){
		return false;
	}

	return boundGroupIds.isEmpty() || m_groupMembersCompPtr->FilterMembers(scope, askedIds, memberIds);
}


ContractInfoList CContractManagerComp::GetMemberContracts(const QByteArray& userId, const QByteArray& tenantId, const QByteArray& productId, bool* isReadPtr) const
{
	// Only the contracts naming a group of the user, selected by the index of the parties
	ContractListRequest request;
	request.tenantId = tenantId;
	request.productId = productId;
	request.memberUserId = userId;

	ContractListPage page;
	const bool isRead = ListContracts(request, page);

	ContractInfoList retVal;
	for (const IContractInfoSharedPtr& contractPtr : std::as_const(page.contracts)){
		if (page.memberContractIds.contains(contractPtr->GetContractId())){
			retVal.append(contractPtr);
		}
	}

	if (isReadPtr != nullptr){
		*isReadPtr = isRead;
	}

	return retVal;
}


// reimplemented (imtauth::IContractManager)

QByteArray CContractManagerComp::CreateContract(const ContractActor& actor, const IContractInfo& draft, QString& errorMessage)
{
	QMutexLocker locker(&m_changeMutex);

	IContractInfoUniquePtr contractPtr = PrepareDraft(actor, draft, CreateId(), errorMessage);
	if (!contractPtr.IsValid()){
		return QByteArray();
	}

	if (!StoreContract(*contractPtr, true)){
		errorMessage = QStringLiteral("The contract could not be stored");

		return QByteArray();
	}

	ChangeRecord record;
	record.journal.append(CreateEntry(actor, IContractEventInfo::ET_CREATED));
	Announce(*contractPtr, record);

	return contractPtr->GetContractId();
}


QMutex& CContractManagerComp::GetPartnerSetupMutex()
{
	return m_partnerSetupMutex;
}


QByteArray CContractManagerComp::ConcludePartnerContract(
			const ContractActor& actor,
			const IContractInfo& draft,
			const QByteArray& partnerTenantId,
			const ContractSignatureRequest& partnerSignature,
			QString& errorMessage)
{
	QMutexLocker locker(&m_changeMutex);

	const ITenantInfoUniquePtr partnerPtr = m_tenantManagerCompPtr->GetTenant(partnerTenantId);
	if (!partnerPtr.IsValid() || partnerPtr->GetCreatorTenantId() != actor.tenantId || partnerTenantId == actor.tenantId){
		errorMessage = QStringLiteral("Organization not found");

		return QByteArray();
	}

	const QByteArray contractId = GetPartnerSetupContractId(partnerTenantId);
	IContractInfoUniquePtr contractPtr = PrepareDraft(actor, draft, contractId, errorMessage);
	if (!contractPtr.IsValid()){
		return QByteArray();
	}

	const IContractInfo::Parties parties = contractPtr->GetParties();
	if (parties.size() != 2 || FindContractParty(parties, partnerTenantId) < 0 || FindContractParty(parties, actor.tenantId) < 0){
		errorMessage = QStringLiteral("A setup contract needs exactly the two organizations");

		return QByteArray();
	}

	// Never expose a draft or a half-signed contract. The journal and notifications follow the successful insert.
	ChangeRecord record;
	record.journal.append(CreateEntry(actor, IContractEventInfo::ET_CREATED));
	ContractActor partnerActor = actor;
	partnerActor.tenantId = partnerTenantId;
	const int revision = contractPtr->GetRevision();
	if (!PrepareSubmission(actor, *contractPtr, revision, record, errorMessage)
				|| !ApplySignature(actor, *contractPtr, revision, ContractSignatureRequest(), record, errorMessage)){
		return QByteArray();
	}

	// The journal retains every transition. Nobody should be invited to sign an already signed agreement.
	record.events.clear();
	if (!ApplySignature(partnerActor, *contractPtr, revision, partnerSignature, record, errorMessage)){
		return QByteArray();
	}
	if (!record.isConcluded){
		errorMessage = QStringLiteral("The setup contract could not be concluded");

		return QByteArray();
	}

	contractPtr->SetContentHash(ComputeContractContentHash(*contractPtr));
	contractPtr->SetUpdatedAt(QDateTime::currentDateTimeUtc());
	if (!StoreContract(*contractPtr, true)){
		errorMessage = QStringLiteral("The contract could not be stored");

		return QByteArray();
	}

	RecordInvitations(actor.tenantId, record.unknownInvitations);
	CompleteConclusion(*contractPtr);
	Announce(*contractPtr, record);

	return contractId;
}


bool CContractManagerComp::UpdateContract(const ContractActor& actor, const IContractInfo& draft, int expectedRevision, QString& errorMessage)
{
	return ChangeContract(actor, draft.GetContractId(), [&](IContractInfo& contract, ChangeRecord& record, QString& error){
		if (actor.tenantId != contract.GetInitiatorTenantId()){
			error = QStringLiteral("Only the organization that started the contract can change its terms");

			return false;
		}

		if (contract.GetSignedAt().isValid() || contract.GetCancelledAt().isValid()){
			error = QStringLiteral("The terms of a concluded or cancelled contract can no longer be changed. Replace it with a new contract");

			return false;
		}

		if (!CheckRevision(contract, expectedRevision, error)){
			return false;
		}

		const QByteArrayList previousParties = GetContractPartyTenantIds(contract);
		if (!ApplyDraft(draft, contract, error)){
			return false;
		}

		int newUnknownCount = 0;
		QByteArrayList addedParties;
		for (const IContractInfo::Party& party : contract.GetParties()){
			if (!previousParties.contains(party.tenantId)){
				addedParties.append(party.tenantId);
				if (IsUnknownChannel(party.channel)){
					++newUnknownCount;
				}
			}
		}

		const bool isSubmitted = contract.GetSubmittedAt().isValid();
		if (isSubmitted && !CheckInvitationLimit(contract.GetInitiatorTenantId(), newUnknownCount, error)){
			return false;
		}

		record.unknownInvitations = isSubmitted ? newUnknownCount : 0;

		RestartReview(contract);

		record.journal.append(CreateEntry(actor, IContractEventInfo::ET_UPDATED));
		if (isSubmitted){
			const QByteArrayList currentParties = GetContractPartyTenantIds(contract);
			QByteArrayList keptParties;
			QByteArrayList removedParties;
			for (const QByteArray& tenantId : previousParties){
				(currentParties.contains(tenantId) ? keptParties : removedParties).append(tenantId);
			}

			record.events.append(CreateTenantEvent(TenantEvent::s_contractTermsChanged, contract, actor.tenantId, keptParties));
			if (!removedParties.isEmpty()){
				record.events.append(CreateTenantEvent(TenantEvent::s_contractPartyRemoved, contract, actor.tenantId, removedParties));
			}

			if (!addedParties.isEmpty()){
				record.events.append(CreateTenantEvent(TenantEvent::s_contractInvitationReceived, contract, actor.tenantId, addedParties));
			}
		}

		return true;
	}, errorMessage);
}


bool CContractManagerComp::AddPartyByCode(
			const ContractActor& actor,
			const QByteArray& contractId,
			int expectedRevision,
			const QString& connectionCode,
			const QByteArray& roleId,
			QString& errorMessage)
{
	return ChangeContract(actor, contractId, [&](IContractInfo& contract, ChangeRecord& record, QString& error){
		if (actor.tenantId != contract.GetInitiatorTenantId()){
			error = QStringLiteral("Only the organization that started the contract can add parties");

			return false;
		}

		if (contract.GetSignedAt().isValid() || contract.GetCancelledAt().isValid()){
			error = QStringLiteral("No parties can be added to a concluded or cancelled contract. Replace it with a new contract");

			return false;
		}

		if (!CheckRevision(contract, expectedRevision, error)){
			return false;
		}

		// Internal contracts can bind only groups of their initiator.
		if (IsInternalContract(contract)){
			error = QStringLiteral("Organizations cannot be added to a group contract");

			return false;
		}

		const QByteArray tenantId = m_connectionManagerCompPtr->FindTenantByConnectionCode(connectionCode.trimmed());
		if (tenantId.isEmpty()){
			error = QStringLiteral("No organization has this connection code");

			return false;
		}

		IContractInfo::Parties parties = contract.GetParties();
		if (FindContractParty(parties, tenantId) >= 0){
			error = QStringLiteral("The organization is a party already");

			return false;
		}

		IContractInfo::Party party;
		if (!FindChannel(contract.GetInitiatorTenantId(), tenantId, contract.GetProductId(), party.channel) || IsUnknownChannel(party.channel)){
			ITenantDirectoryProfileUniquePtr profilePtr = m_directoryCompPtr->GetProfile(tenantId);
			if (!m_connectionManagerCompPtr->GetAllowConnectionsByCode(tenantId) || !profilePtr.IsValid() || !profilePtr->IsAcceptingInvitationsFromUnknown()){
				error = QStringLiteral("The organization does not accept contracts by its code");

				return false;
			}

			party.channel = IContractInfo::PC_CONNECTION_CODE;
		}

		if (!roleId.isEmpty()){
			party.roleName = FindRoleName(roleId, contract.GetInitiatorTenantId(), IPartyRoleInfo::RA_PARTY);
			if (party.roleName.isEmpty()){
				error = QStringLiteral("The role '%1' is not available for a party").arg(QString::fromUtf8(roleId));

				return false;
			}

			party.roleId = roleId;
		}

		const bool isSubmitted = contract.GetSubmittedAt().isValid();
		if (isSubmitted && !CheckInvitationLimit(contract.GetInitiatorTenantId(), IsUnknownChannel(party.channel) ? 1 : 0, error)){
			return false;
		}

		record.unknownInvitations = (isSubmitted && IsUnknownChannel(party.channel)) ? 1 : 0;

		party.tenantId = tenantId;
		party.tenantName = FindTenantName(tenantId);
		party.state = isSubmitted ? IContractInfo::PS_REVIEWING : IContractInfo::PS_INVITED;
		party.stateChangedAt = QDateTime::currentDateTimeUtc();

		const QByteArrayList previousParties = GetContractPartyTenantIds(contract);
		parties.append(party);
		contract.SetParties(parties);
		AddSchemeLinks(contract, tenantId);

		RestartReview(contract);

		JournalEntry entry = CreateEntry(actor, IContractEventInfo::ET_PARTY_ADDED, party.tenantName);
		entry.subjectId = tenantId;
		record.journal.append(entry);
		if (isSubmitted){
			record.events.append(CreateTenantEvent(TenantEvent::s_contractTermsChanged, contract, actor.tenantId, previousParties));
			record.events.append(CreateTenantEvent(TenantEvent::s_contractInvitationReceived, contract, actor.tenantId, {tenantId}));
		}

		return true;
	}, errorMessage);
}


bool CContractManagerComp::RemoveContract(const ContractActor& actor, const QByteArray& contractId, QString& errorMessage)
{
	QMutexLocker locker(&m_changeMutex);

	IContractInfoUniquePtr contractPtr = ReadContract(contractId);
	if (!contractPtr.IsValid() || actor.productId.isEmpty() || contractPtr->GetProductId() != actor.productId){
		errorMessage = QStringLiteral("The contract could not be read");

		return false;
	}

	if (actor.tenantId != contractPtr->GetInitiatorTenantId() || contractPtr->GetSubmittedAt().isValid()){
		errorMessage = QStringLiteral("A draft can be removed only by its organization and before it is sent");

		return false;
	}

	bool isRead = true;
	const QByteArrayList eventIds = CollectionSelection::SelectIds(*m_eventCollectionCompPtr, CollectionSelection::ColumnEquals("ContractId", contractId), QByteArrayList(), &isRead);
	bool isPrivateRead = true;
	const QByteArrayList privateIds = CollectionSelection::SelectIds(*m_privateCollectionCompPtr, CollectionSelection::ColumnEquals("ContractId", contractId), QByteArrayList(), &isPrivateRead);
	if (!isRead || !isPrivateRead){
		errorMessage = QStringLiteral("The records of the contract could not be read");

		return false;
	}

	istd::CChangeNotifier changeNotifier(this);

	// The records go first: a failure leaves the draft to remove again. A list left behind would address its users with a
	// contract nobody can read, and their permissions would not be read completely. The parties do not tell whether there is
	// a list: a change of the draft takes the users out of the parties and leaves their list.
	if ((m_contractAudienceCompPtr.IsValid() && !m_contractAudienceCompPtr->RemoveAudience(contractId))
				|| (!eventIds.isEmpty() && !m_eventCollectionCompPtr->RemoveElements(eventIds))
				|| (!privateIds.isEmpty() && !m_privateCollectionCompPtr->RemoveElements(privateIds))
				|| !m_contractCollectionCompPtr->RemoveElements({contractId})){
		errorMessage = QStringLiteral("The draft could not be removed");

		return false;
	}

	const QByteArrayList partyTenantIds = GetContractPartyTenantIds(*contractPtr);
	{
		QMutexLocker cacheLocker(&m_cacheMutex);
		++m_cacheGeneration;
		++m_contractGeneration;
		m_contractCache.remove(contractId);
		for (const QByteArray& tenantId : partyTenantIds){
			m_partyContractIdsCache.remove(tenantId + ":" + contractPtr->GetProductId());
			m_partyContractIdsCache.remove(tenantId + ":");
			m_privateInfoCache.remove(GetPrivateInfoKey(contractId, tenantId));
		}
	}

	TenantEvent::Publish(this, CreateTenantEvent(TenantEvent::s_contractChanged, *contractPtr, QByteArray(), {contractPtr->GetInitiatorTenantId()}));

	return true;
}


bool CContractManagerComp::SubmitContract(const ContractActor& actor, const QByteArray& contractId, int expectedRevision, QString& errorMessage)
{
	return ChangeContract(actor, contractId, [&](IContractInfo& contract, ChangeRecord& record, QString& error){
		return PrepareSubmission(actor, contract, expectedRevision, record, error);
	}, errorMessage);
}


bool CContractManagerComp::CancelContract(const ContractActor& actor, const QByteArray& contractId, const QString& reason, QString& errorMessage)
{
	return ChangeContract(actor, contractId, [&](IContractInfo& contract, ChangeRecord& record, QString& error){
		if (actor.tenantId != contract.GetInitiatorTenantId() || !contract.GetSubmittedAt().isValid()
					|| contract.GetSignedAt().isValid() || contract.GetCancelledAt().isValid()){
			error = QStringLiteral("The offer can be withdrawn only by the organization that started the contract, before all parties signed");

			return false;
		}

		contract.SetCancelledAt(QDateTime::currentDateTimeUtc());

		record.journal.append(CreateEntry(actor, IContractEventInfo::ET_CANCELLED, reason));
		record.events.append(CreateTenantEvent(TenantEvent::s_contractCancelled, contract, actor.tenantId, GetContractPartyTenantIds(contract)));

		return true;
	}, errorMessage);
}


bool CContractManagerComp::RequestChanges(const ContractActor& actor, const QByteArray& contractId, int expectedRevision, const QString& comment, QString& errorMessage)
{
	return ChangeContract(actor, contractId, [&](IContractInfo& contract, ChangeRecord& record, QString& error){
		if (!IsNegotiatedState(ComputeContractState(contract, QDateTime::currentDateTimeUtc()).state)){
			error = QStringLiteral("Changes can be requested only while the contract is negotiated");

			return false;
		}

		if (actor.tenantId == contract.GetInitiatorTenantId() || comment.trimmed().isEmpty()){
			error = QStringLiteral("Describe the changes you want. Only a party that did not start the contract can request them");

			return false;
		}

		if (!CheckRevision(contract, expectedRevision, error)){
			return false;
		}

		IContractInfo::Parties parties = contract.GetParties();
		IContractInfo::Party& party = parties[FindContractParty(parties, actor.tenantId)];
		party.state = IContractInfo::PS_CHANGES_REQUESTED;
		party.stateComment = comment.trimmed();
		party.stateChangedAt = QDateTime::currentDateTimeUtc();
		party.signatures.clear();
		contract.SetParties(parties);

		record.journal.append(CreateEntry(actor, IContractEventInfo::ET_CHANGES_REQUESTED, comment.trimmed()));
		record.events.append(CreateTenantEvent(TenantEvent::s_contractChangesRequested, contract, actor.tenantId, {contract.GetInitiatorTenantId()}));

		return true;
	}, errorMessage);
}


bool CContractManagerComp::ApproveContract(const ContractActor& actor, const QByteArray& contractId, int expectedRevision, QString& errorMessage)
{
	return ChangeContract(actor, contractId, [&](IContractInfo& contract, ChangeRecord& record, QString& error){
		IContractInfo::Parties parties = contract.GetParties();
		IContractInfo::Party& party = parties[FindContractParty(parties, actor.tenantId)];
		if (!IsNegotiatedState(ComputeContractState(contract, QDateTime::currentDateTimeUtc()).state) || party.state != IContractInfo::PS_REVIEWING){
			error = QStringLiteral("Your organization has answered these terms already, or the offer is no longer open");

			return false;
		}

		if (!CheckRevision(contract, expectedRevision, error)){
			return false;
		}

		party.state = IContractInfo::PS_APPROVED;
		party.stateComment.clear();
		party.stateChangedAt = QDateTime::currentDateTimeUtc();
		contract.SetParties(parties);

		record.journal.append(CreateEntry(actor, IContractEventInfo::ET_APPROVED));

		return true;
	}, errorMessage);
}


bool CContractManagerComp::SignContract(
			const ContractActor& actor,
			const QByteArray& contractId,
			int expectedRevision,
			const ContractSignatureRequest& signature,
			QString& errorMessage)
{
	return ChangeContract(actor, contractId, [&](IContractInfo& contract, ChangeRecord& record, QString& error){
		return ApplySignature(actor, contract, expectedRevision, signature, record, error);
	}, errorMessage);
}


bool CContractManagerComp::DeclineContract(const ContractActor& actor, const QByteArray& contractId, const QString& comment, QString& errorMessage)
{
	return ChangeContract(actor, contractId, [&](IContractInfo& contract, ChangeRecord& record, QString& error){
		if (!IsNegotiatedState(ComputeContractState(contract, QDateTime::currentDateTimeUtc()).state) || actor.tenantId == contract.GetInitiatorTenantId()){
			error = QStringLiteral("The contract can be declined only while it is negotiated, by a party that did not start it");

			return false;
		}

		if (comment.trimmed().isEmpty()){
			error = QStringLiteral("A refusal gives its reason");

			return false;
		}

		IContractInfo::Parties parties = contract.GetParties();
		IContractInfo::Party& party = parties[FindContractParty(parties, actor.tenantId)];
		party.state = IContractInfo::PS_DECLINED;
		party.stateComment = comment.trimmed();
		party.stateChangedAt = QDateTime::currentDateTimeUtc();
		party.signatures.clear();
		contract.SetParties(parties);

		record.journal.append(CreateEntry(actor, IContractEventInfo::ET_DECLINED, comment.trimmed()));
		record.events.append(CreateTenantEvent(TenantEvent::s_contractDeclined, contract, actor.tenantId, GetContractPartyTenantIds(contract)));

		return true;
	}, errorMessage);
}


bool CContractManagerComp::AnswerContract(
			const ContractActor& actor,
			const QByteArray& contractId,
			int expectedRevision,
			bool isAccepted,
			const QString& comment,
			QString& errorMessage)
{
	QMutexLocker locker(&m_changeMutex);

	IContractInfoUniquePtr contractPtr = ReadContract(contractId);
	if (!contractPtr.IsValid() || actor.productId.isEmpty() || contractPtr->GetProductId() != actor.productId){
		errorMessage = QStringLiteral("The contract could not be read");

		return false;
	}

	const QDateTime now = QDateTime::currentDateTimeUtc();

	// A user of the list answers from wherever it works: it need not be a member of the organization
	bool isInAudience = false;
	const int audienceIndex = FindAudienceParty(*contractPtr);
	if (audienceIndex >= 0 && !actor.userId.isEmpty()){
		int acceptanceRequired = -1;
		if (!m_contractAudienceCompPtr->FindEntry(contractId, actor.userId, isInAudience, acceptanceRequired)){
			errorMessage = QStringLiteral("The list of the users of the contract could not be read");

			return false;
		}

		isInAudience = isInAudience && IsPartyBoundAt(*contractPtr, contractPtr->GetParties()[audienceIndex], now);
	}

	if (!IsInternalContract(*contractPtr) || (!isInAudience && actor.tenantId != contractPtr->GetInitiatorTenantId()) || actor.userId.isEmpty()){
		errorMessage = QStringLiteral("A user answers an internal contract of its organization");

		return false;
	}

	if (!IsConcludedState(ComputeContractState(*contractPtr, now).state)){
		errorMessage = QStringLiteral("The contract can be answered only while it is in force");

		return false;
	}

	// A user of the list may refuse a contract that needed no acceptance at any time
	if (!contractPtr->IsPersonalAcceptanceRequired() && !isInAudience){
		errorMessage = QStringLiteral("The contract needs no personal acceptance");

		return false;
	}

	if (!CheckRevision(*contractPtr, expectedRevision, errorMessage)){
		return false;
	}

	if (!isAccepted && comment.trimmed().isEmpty()){
		errorMessage = QStringLiteral("A refusal gives its reason");

		return false;
	}

	bool isMember = isInAudience;
	if (!isMember){
		QSet<QByteArray> userGroupIds;
		if (!ReadUserGroupIds(*m_userCollectionCompPtr, *m_groupCollectionCompPtr, actor.userId, userGroupIds) && userGroupIds.isEmpty()){
			errorMessage = QStringLiteral("The groups of the user could not be read");

			return false;
		}

		for (const IContractInfo::Party& party : contractPtr->GetParties()){
			isMember = isMember || (party.kind == IContractInfo::PK_GROUP && userGroupIds.contains(party.tenantId) && IsPartyBoundAt(*contractPtr, party, now));
		}
	}

	if (!isMember){
		errorMessage = QStringLiteral("The user is in no group of the contract");

		return false;
	}

	IContractMemberAcceptanceUniquePtr acceptancePtr = m_acceptanceFactoryCompPtr.CreateInstance();
	if (!acceptancePtr.IsValid()){
		errorMessage = QStringLiteral("The answer could not be created");

		return false;
	}

	acceptancePtr->SetContractId(contractId);
	acceptancePtr->SetUserId(actor.userId);
	acceptancePtr->SetAccepted(isAccepted);
	acceptancePtr->SetRevision(contractPtr->GetRevision());
	acceptancePtr->SetContentHash(ComputeContractContentHash(*contractPtr));
	acceptancePtr->SetComment(isAccepted ? QString() : comment.trimmed());
	acceptancePtr->SetAnsweredAt(now);

	const QByteArray key = GetPrivateInfoKey(contractId, actor.userId);
	bool isStored = false;
	{
		istd::CChangeNotifier changeNotifier(this);

		imtbase::IObjectCollection::DataPtr existingPtr;
		isStored = m_acceptanceCollectionCompPtr->GetObjectData(key, existingPtr)
					? m_acceptanceCollectionCompPtr->SetObjectData(key, *acceptancePtr)
					: !m_acceptanceCollectionCompPtr->InsertNewObject("ContractMemberAcceptance", QString(), QString(), acceptancePtr.GetPtr(), key).isEmpty();

		QMutexLocker cacheLocker(&m_cacheMutex);
		++m_cacheGeneration;
		if (isStored){
			m_acceptanceCache.insert(key, new IContractMemberAcceptanceSharedPtr(IContractMemberAcceptanceSharedPtr::CreateFromUnique(std::move(acceptancePtr))));
		}
		else{
			m_acceptanceCache.remove(key);
		}
	}

	if (!isStored){
		errorMessage = QStringLiteral("The answer could not be stored");

		return false;
	}

	// The documents the user gave under the contract follow its answer: the servers see it by the revision of the list
	if (isInAudience && !m_contractAudienceCompPtr->TouchAudience(contractId)){
		SendWarningMessage(0, QStringLiteral("The revision of the list of the contract '%1' could not be changed").arg(QString::fromUtf8(contractId)), "CContractManagerComp");
	}

	ChangeRecord record;
	record.journal.append(CreateEntry(actor, isAccepted ? IContractEventInfo::ET_TERMS_ACCEPTED : IContractEventInfo::ET_TERMS_DECLINED, comment.trimmed()));
	QVariantMap answered = CreateTenantEvent(TenantEvent::s_contractTermsAnswered, *contractPtr, QByteArray(), {contractPtr->GetInitiatorTenantId()});
	answered.insert(TenantEvent::s_userId, actor.userId);
	answered.insert(TenantEvent::s_isAccepted, isAccepted);
	record.events.append(answered);
	Announce(*contractPtr, record);

	// A user of the list who accepts from outside of the organization is connected to it; the answer stands without it
	if (isInAudience && isAccepted && actor.tenantId != contractPtr->GetInitiatorTenantId() && m_userConnectionsCompPtr.IsValid()){
		bool isNew = false;
		if (!m_userConnectionsCompPtr->Connect(contractPtr->GetInitiatorTenantId(), actor.userId, UserConnection::C_CONTRACT, actor.userId, isNew)){
			SendWarningMessage(0, QStringLiteral("The user who accepted the contract could not be connected to its organization"), "CContractManagerComp");
		}
	}

	return true;
}


bool CContractManagerComp::RemindContractMembers(const ContractActor& actor, const QByteArray& contractId, QString& errorMessage)
{
	QMutexLocker locker(&m_changeMutex);

	IContractInfoUniquePtr contractPtr = ReadContract(contractId);
	if (!contractPtr.IsValid() || actor.productId.isEmpty() || contractPtr->GetProductId() != actor.productId){
		errorMessage = QStringLiteral("The contract could not be read");

		return false;
	}

	if (!IsInternalContract(*contractPtr) || actor.tenantId != contractPtr->GetInitiatorTenantId()){
		errorMessage = QStringLiteral("Only the organization of an internal contract can remind its users");

		return false;
	}

	// The users of a list can need the acceptance by their entries, the contract not
	if ((!contractPtr->IsPersonalAcceptanceRequired() && FindAudienceParty(*contractPtr) < 0)
				|| !IsConcludedState(ComputeContractState(*contractPtr, QDateTime::currentDateTimeUtc()).state)){
		errorMessage = QStringLiteral("The users can be reminded only of a contract in force that needs their personal acceptance");

		return false;
	}

	ChangeRecord record;
	if (!OfferTerms(*contractPtr, true, record)){
		errorMessage = QStringLiteral("The contract members or their answers could not be read completely. Please try again.");

		return false;
	}

	record.journal.append(CreateEntry(actor, IContractEventInfo::ET_REMINDER_SENT));
	for (QVariantMap& event : record.events){
		event.insert(TenantEvent::s_isRepeated, true);
	}

	Announce(*contractPtr, record);

	return true;
}


bool CContractManagerComp::AddContractAudience(const ContractActor& actor, const ContractAudienceAddRequest& request, ContractAudienceChange& change, QString& errorMessage)
{
	change = ContractAudienceChange();

	QMutexLocker locker(&m_changeMutex);

	IContractInfoUniquePtr contractPtr = ReadAudienceContract(actor, request.contractId, errorMessage);
	if (!contractPtr.IsValid()){
		return false;
	}

	ContractAudienceAddRequest addRequest = request;
	addRequest.tenantId = contractPtr->GetInitiatorTenantId();
	addRequest.addedByUserId = actor.userId;
	if (!m_contractAudienceCompPtr->AddUsers(addRequest, change)){
		errorMessage = QStringLiteral("The users could not be added to the contract");

		return false;
	}

	if (change.addedCount == 0){
		return true;
	}

	ChangeRecord record;
	record.journal.append(CreateEntry(actor, IContractEventInfo::ET_AUDIENCE_ADDED, QString::number(change.addedCount)));

	// A contract in force offers its terms to the users added, or tells them it binds them when their entries need no acceptance
	if (IsConcludedState(ComputeContractState(*contractPtr, QDateTime::currentDateTimeUtc()).state)){
		const bool isAsked = request.acceptanceRequired == 1 || (request.acceptanceRequired < 0 && contractPtr->IsPersonalAcceptanceRequired());
		if (!change.isTruncated){
			QStringList userIds;
			for (const QByteArray& userId : std::as_const(change.userIds)){
				userIds.append(QString::fromUtf8(userId));
			}

			QVariantMap offered = CreateTenantEvent(isAsked ? TenantEvent::s_contractTermsOffered : TenantEvent::s_contractAudienceIncluded, *contractPtr, QByteArray(), {contractPtr->GetInitiatorTenantId()});
			offered.insert(TenantEvent::s_userIds, userIds);
			record.events.append(offered);
		}
		// Too many to name: the unanswered users of the kind added, a page at a time; a former notification is replaced
		else if (!OfferAudienceTerms(*contractPtr, isAsked, !isAsked, record)){
			SendWarningMessage(0, QStringLiteral("The terms of the contract '%1' were not offered to all users added").arg(QString::fromUtf8(request.contractId)), "CContractManagerComp");
		}
	}

	record.events.append(QVariantMap{{TenantEvent::s_type, TenantEvent::s_contractAudienceChanged}, {TenantEvent::s_tenantId, contractPtr->GetInitiatorTenantId()}, {TenantEvent::s_contractId, contractPtr->GetContractId()}});
	Announce(*contractPtr, record);

	return true;
}


bool CContractManagerComp::RemoveContractAudience(
			const ContractActor& actor,
			const QByteArray& contractId,
			const QByteArrayList& userIds,
			ContractAudienceChange& change,
			QString& errorMessage)
{
	change = ContractAudienceChange();

	QMutexLocker locker(&m_changeMutex);

	IContractInfoUniquePtr contractPtr = ReadAudienceContract(actor, contractId, errorMessage);
	if (!contractPtr.IsValid()){
		return false;
	}

	// A portion names every user it took out: only those lose their answers, not the ones never listed
	QByteArrayList uniqueIds;
	QSet<QByteArray> seenIds;
	for (const QByteArray& userId : userIds){
		if (!userId.isEmpty() && !seenIds.contains(userId)){
			seenIds.insert(userId);
			uniqueIds.append(userId);
		}
	}

	// Every user taken out is told, a portion at a time
	QList<QVariantMap> removedEvents;
	bool isRemoved = true;
	for (int index = 0; index < uniqueIds.size(); index += IContractAudience::s_maxListedUsers){
		ContractAudienceChange portionChange;
		if (!m_contractAudienceCompPtr->RemoveUsers(contractId, uniqueIds.mid(index, IContractAudience::s_maxListedUsers), portionChange)){
			errorMessage = QStringLiteral("The users could not be taken out of the contract");
			isRemoved = false;

			// The former portions stay taken out: they are journaled and told below
			break;
		}

		ForgetAudienceAnswers(*contractPtr, portionChange.userIds);
		if (!portionChange.userIds.isEmpty()){
			QVariantMap removed = CreateTenantEvent(TenantEvent::s_contractAudienceRemoved, *contractPtr, QByteArray(), {contractPtr->GetInitiatorTenantId()});
			QStringList removedIds;
			for (const QByteArray& userId : std::as_const(portionChange.userIds)){
				removedIds.append(QString::fromUtf8(userId));
			}

			removed.insert(TenantEvent::s_userIds, removedIds);
			removedEvents.append(removed);
		}

		change.removedCount += portionChange.removedCount;
		for (const QByteArray& userId : std::as_const(portionChange.userIds)){
			if (change.userIds.size() < IContractAudience::s_maxListedUsers){
				change.userIds.append(userId);
			}
			else{
				change.isTruncated = true;
			}
		}
	}

	if (change.removedCount == 0){
		return isRemoved;
	}

	// The offers of the users taken out are withdrawn by the check of the audience
	ChangeRecord record;
	record.journal.append(CreateEntry(actor, IContractEventInfo::ET_AUDIENCE_REMOVED, QString::number(change.removedCount)));
	record.events.append(QVariantMap{{TenantEvent::s_type, TenantEvent::s_contractAudienceChanged}, {TenantEvent::s_tenantId, contractPtr->GetInitiatorTenantId()}, {TenantEvent::s_contractId, contractPtr->GetContractId()}});
	record.events.append(removedEvents);
	Announce(*contractPtr, record);

	return isRemoved;
}


bool CContractManagerComp::OfferTermsToMember(const QByteArray& userId)
{
	if (userId.isEmpty()){
		return false;
	}

	QMutexLocker locker(&m_changeMutex);

	bool isRead = true;
	for (const QByteArray& membershipId : m_membershipManagerCompPtr->GetMembershipsByUser(userId, &isRead)){
		ITenantMembershipUniquePtr membershipPtr = m_membershipManagerCompPtr->GetMembership(membershipId);
		if (!membershipPtr.IsValid()){
			isRead = false;

			continue;
		}

		if (!membershipPtr->IsActive()){
			continue;
		}

		bool areContractsRead = false;
		const ContractInfoList contracts = GetMemberContracts(userId, membershipPtr->GetTenantId(), QByteArray(), &areContractsRead);
		isRead = isRead && areContractsRead;
		for (const IContractInfoSharedPtr& contractPtr : contracts){
			if (!contractPtr.IsValid() || !contractPtr->IsPersonalAcceptanceRequired()){
				continue;
			}

			bool isAcceptanceRead = false;
			if (GetMemberAcceptance(contractPtr->GetContractId(), userId, &isAcceptanceRead).IsValid() || !isAcceptanceRead){
				isRead = isRead && isAcceptanceRead;

				continue;
			}

			ChangeRecord record;
			QVariantMap offered = CreateTenantEvent(TenantEvent::s_contractTermsOffered, *contractPtr, QByteArray(), {contractPtr->GetInitiatorTenantId()});
			offered.insert(TenantEvent::s_userIds, QStringList{QString::fromUtf8(userId)});
			record.events.append(offered);
			Announce(*contractPtr, record);
		}
	}

	return isRead;
}


bool CContractManagerComp::OfferTermsOfGroup(const QByteArray& groupId)
{
	if (groupId.isEmpty()){
		return false;
	}

	QMutexLocker locker(&m_changeMutex);

	// The group and the groups including it: their contracts bind its users
	bool isRead = true;
	QSet<QByteArray> groupIds;
	QByteArrayList pendingGroupIds = {groupId};
	while (!pendingGroupIds.isEmpty()){
		const QByteArray nextGroupId = pendingGroupIds.takeFirst();
		if (nextGroupId.isEmpty() || groupIds.contains(nextGroupId)){
			continue;
		}

		groupIds.insert(nextGroupId);

		imtbase::IObjectCollection::DataPtr groupDataPtr;
		const IUserGroupInfo* groupInfoPtr = m_groupCollectionCompPtr->GetObjectData(nextGroupId, groupDataPtr)
					? dynamic_cast<const IUserGroupInfo*>(groupDataPtr.GetPtr())
					: nullptr;
		if (groupInfoPtr == nullptr){
			isRead = false;

			continue;
		}

		pendingGroupIds.append(groupInfoPtr->GetParentGroups());
	}

	bool areContractsRead = false;
	const ContractInfoList contracts = GetOfferingContracts(QByteArrayList(), QByteArrayList(groupIds.cbegin(), groupIds.cend()), &areContractsRead);
	isRead = isRead && areContractsRead;

	const QDateTime now = QDateTime::currentDateTimeUtc();
	for (const IContractInfoSharedPtr& contractPtr : contracts){
		if (!contractPtr.IsValid() || !IsInternalContract(*contractPtr) || !contractPtr->IsPersonalAcceptanceRequired()
					|| !IsConcludedState(ComputeContractState(*contractPtr, now).state)){
			continue;
		}

		bool isBound = false;
		for (const IContractInfo::Party& party : contractPtr->GetParties()){
			isBound = isBound || (party.kind == IContractInfo::PK_GROUP && groupIds.contains(party.tenantId) && IsPartyBoundAt(*contractPtr, party, now));
		}

		if (isBound){
			ChangeRecord record;
			if (OfferTerms(*contractPtr, true, record)){
				Announce(*contractPtr, record);
			}
			else{
				isRead = false;
			}
		}
	}

	return isRead;
}


void CContractManagerComp::NotifyContractAudienceChanged(const QByteArray& tenantId, const QByteArrayList& userIds)
{
	QStringList changedUserIds;
	for (const QByteArray& userId : userIds){
		changedUserIds.append(userId);
	}

	TenantEvent::Publish(this, {
				{TenantEvent::s_type, TenantEvent::s_contractAudienceChanged},
				{TenantEvent::s_tenantId, tenantId},
				{TenantEvent::s_userIds, changedUserIds}});
}


bool CContractManagerComp::GiveNotice(const ContractActor& actor, const QByteArray& contractId, const QString& reason, bool isImmediate, QString& errorMessage)
{
	return ChangeContract(actor, contractId, [&](IContractInfo& contract, ChangeRecord& record, QString& error){
		const QDateTime now = QDateTime::currentDateTimeUtc();
		IContractInfo::Parties parties = contract.GetParties();
		IContractInfo::Party& party = parties[FindContractParty(parties, actor.tenantId)];
		if (!IsConcludedState(ComputeContractState(contract, now).state) || party.state != IContractInfo::PS_SIGNED || !IsPartyBoundAt(contract, party, now)){
			error = QStringLiteral("Your organization cannot leave: the contract is not in force, or your organization has left it already");

			return false;
		}

		if (isImmediate && reason.trimmed().isEmpty()){
			error = QStringLiteral("Enter the breach that is the reason for leaving at once");

			return false;
		}

		party.withdrawReason = reason.trimmed();
		party.stateChangedAt = now;
		if (isImmediate){
			party.state = IContractInfo::PS_WITHDRAWN;
			party.withdrawAt = now;
		}
		else{
			party.state = IContractInfo::PS_NOTICE_GIVEN;
			party.withdrawAt = now.addDays(contract.GetTerminationNoticeDays());
		}

		contract.SetParties(parties);

		record.journal.append(CreateEntry(actor, isImmediate ? IContractEventInfo::ET_WITHDRAWN : IContractEventInfo::ET_NOTICE_GIVEN, reason.trimmed()));
		record.events.append(CreateTenantEvent(
					isImmediate ? TenantEvent::s_contractWithdrawn : TenantEvent::s_contractNoticeGiven,
					contract,
					actor.tenantId,
					GetContractPartyTenantIds(contract)));

		return true;
	}, errorMessage);
}


bool CContractManagerComp::RevokeNotice(const ContractActor& actor, const QByteArray& contractId, QString& errorMessage)
{
	return ChangeContract(actor, contractId, [&](IContractInfo& contract, ChangeRecord& record, QString& error){
		const QDateTime now = QDateTime::currentDateTimeUtc();
		IContractInfo::Parties parties = contract.GetParties();
		IContractInfo::Party& party = parties[FindContractParty(parties, actor.tenantId)];
		if (party.state != IContractInfo::PS_NOTICE_GIVEN || party.withdrawAt <= now || !IsConcludedState(ComputeContractState(contract, now).state)){
			error = QStringLiteral("There is no notice that can still be revoked");

			return false;
		}

		party.state = IContractInfo::PS_SIGNED;
		party.withdrawAt = QDateTime();
		party.withdrawReason.clear();
		party.stateChangedAt = now;
		contract.SetParties(parties);

		record.journal.append(CreateEntry(actor, IContractEventInfo::ET_NOTICE_REVOKED));
		record.events.append(CreateTenantEvent(TenantEvent::s_contractNoticeRevoked, contract, actor.tenantId, GetContractPartyTenantIds(contract)));

		return true;
	}, errorMessage);
}


bool CContractManagerComp::GiveNonRenewalNotice(const ContractActor& actor, const QByteArray& contractId, QString& errorMessage)
{
	return ChangeContract(actor, contractId, [&](IContractInfo& contract, ChangeRecord& record, QString& error){
		const QDateTime now = QDateTime::currentDateTimeUtc();
		IContractInfo::Parties parties = contract.GetParties();
		IContractInfo::Party& party = parties[FindContractParty(parties, actor.tenantId)];
		if (!contract.IsAutoRenew() || !IsConcludedState(ComputeContractState(contract, now).state) || !IsPartyBoundAt(contract, party, now)){
			error = QStringLiteral("The contract is not renewed automatically, or your organization is no longer bound by it");

			return false;
		}

		if (party.nonRenewalNoticeAt.isValid()){
			return true;
		}

		party.nonRenewalNoticeAt = now;
		contract.SetParties(parties);

		record.journal.append(CreateEntry(actor, IContractEventInfo::ET_NON_RENEWAL_NOTICE));
		record.events.append(CreateTenantEvent(TenantEvent::s_contractRenewalStopped, contract, actor.tenantId, GetContractPartyTenantIds(contract)));

		return true;
	}, errorMessage);
}


bool CContractManagerComp::GiveAllocation(const ContractActor& actor, const QByteArray& contractId, const IContractInfo::Allocation& allocation, QString& errorMessage)
{
	IContractInfo::Allocation newAllocation;
	if (!PrepareAllocation(actor, allocation, newAllocation, errorMessage)){
		return false;
	}

	return ChangeContract(actor, contractId, [&](IContractInfo& contract, ChangeRecord& record, QString& error){
		AllocationScope scope;
		if (!ReadAllocationScope(contract.GetProductId(), actor.tenantId, scope, error)){
			return false;
		}

		QByteArray allocationId;
		bool isUnchanged = false;
		if (!AddAllocation(actor, contract, record, newAllocation, scope, allocationId, error, &isUnchanged)){
			return false;
		}

		if (isUnchanged){
			error = QStringLiteral("The party received the permissions of this role already");

			return false;
		}

		return true;
	}, errorMessage);
}


bool CContractManagerComp::GiveAllocations(
			const ContractActor& actor,
			const IContractInfo::Allocation& allocation,
			const ContractAllocationTargets& targets,
			ContractAllocationResults& results,
			QString& errorMessage)
{
	results.clear();

	IContractInfo::Allocation newAllocation;
	if (!PrepareAllocation(actor, allocation, newAllocation, errorMessage)){
		return false;
	}

	// The contracts of the product of the actor only: the scope is read once for all of them
	AllocationScope scope;
	if (!ReadAllocationScope(actor.productId, actor.tenantId, scope, errorMessage)){
		return false;
	}

	QList<int> pendingIndexes;
	for (const ContractAllocationTarget& target : targets){
		ContractAllocationResult result;
		result.contractId = target.contractId;
		result.granteeTenantId = target.granteeTenantId;
		result.status = ContractAllocationResult::RS_FAILED;
		pendingIndexes.append(results.size());
		results.append(result);
	}

	// A contract under a framework gives no more than the framework does: given here too, the framework may come later,
	// so the refused ones are given again while any other is given
	bool isProgress = true;
	while (isProgress && !pendingIndexes.isEmpty()){
		isProgress = false;
		QList<int> failedIndexes;
		for (int index : std::as_const(pendingIndexes)){
			ContractAllocationResult& result = results[index];
			IContractInfo::Allocation targetAllocation = newAllocation;
			targetAllocation.granteeTenantId = result.granteeTenantId;

			bool isUnchanged = false;
			result.errorMessage.clear();
			const bool isGiven = ChangeContract(actor, result.contractId, [&](IContractInfo& contract, ChangeRecord& record, QString& error){
				return AddAllocation(actor, contract, record, targetAllocation, scope, result.allocationId, error, &isUnchanged);
			}, result.errorMessage);

			if (!isGiven){
				failedIndexes.append(index);

				continue;
			}

			result.status = isUnchanged ? ContractAllocationResult::RS_UNCHANGED : ContractAllocationResult::RS_DONE;
			isProgress = isProgress || !isUnchanged;
		}

		pendingIndexes = failedIndexes;
	}

	return true;
}


bool CContractManagerComp::ApplyRoleTemplate(const ContractActor& actor, const QByteArray& roleId, ContractAllocationResults& results, QString& errorMessage)
{
	results.clear();

	IPartyRoleInfoUniquePtr rolePtr = m_roleCatalogCompPtr->GetTenantRole(actor.tenantId, roleId);
	if (!rolePtr.IsValid()){
		errorMessage = QStringLiteral("The role is not one of your organization");

		return false;
	}

	// A template moved to another product gives nothing here any more: the allocations of this product are emptied like by an empty template
	QByteArrayList templatePermissionIds;
	if (rolePtr->GetTemplateProductId() == actor.productId && !ReadTemplatePermissions(roleId, actor.tenantId, actor.productId, templatePermissionIds, errorMessage)){
		return false;
	}

	bool isRead = false;
	// An ended contract keeps its allocations: only the others follow the template
	ContractInfoList contracts = GetUnendedContractsOfParty(actor.tenantId, actor.productId, &isRead);
	if (!isRead){
		errorMessage = QStringLiteral("The contracts of the organization could not be read");

		return false;
	}

	SortFrameworksFirst(contracts);

	const QDateTime now = QDateTime::currentDateTimeUtc();
	AllocationScope scope;
	bool isScopeRead = false;
	for (const IContractInfoSharedPtr& contractPtr : contracts){
		if (!contractPtr.IsValid() || contractPtr->GetProductId() != actor.productId || !CanPartyGiveAllocations(*contractPtr, actor.tenantId, now)){
			continue;
		}

		bool usesTemplate = false;
		for (const IContractInfo::Allocation& allocation : contractPtr->GetAllocations()){
			usesTemplate = usesTemplate || (allocation.grantorTenantId == actor.tenantId && allocation.templateRoleId == roleId);
		}

		if (!usesTemplate){
			continue;
		}

		if (!isScopeRead){
			if (!ReadAllocationScope(actor.productId, actor.tenantId, scope, errorMessage)){
				return false;
			}

			isScopeRead = true;
			templatePermissionIds = FilterToScope(templatePermissionIds, scope);
		}

		ContractAllocationResults contractResults;
		QString contractError;
		const bool isChanged = ChangeContract(actor, contractPtr->GetContractId(), [&](IContractInfo& contract, ChangeRecord& record, QString& /*error*/){
			IContractInfo::Allocations allocations = contract.GetAllocations();
			for (IContractInfo::Allocation& allocation : allocations){
				if (allocation.grantorTenantId != actor.tenantId || allocation.templateRoleId != roleId){
					continue;
				}

				ContractAllocationResult result;
				result.contractId = contract.GetContractId();
				result.granteeTenantId = allocation.granteeTenantId;
				result.allocationId = allocation.allocationId;
				result.status = ContractAllocationResult::RS_UNCHANGED;

				if (allocation.permissionIds != templatePermissionIds){
					IContractInfo::Allocation changed = allocation;
					changed.permissionIds = templatePermissionIds;
					if (CheckAllocationScope(contract, changed, scope, result.errorMessage)){
						// Only taken away, the permissions are withdrawn; any added one is received
						bool isAdded = false;
						for (const QByteArray& permissionId : std::as_const(templatePermissionIds)){
							isAdded = isAdded || !allocation.permissionIds.contains(permissionId);
						}

						allocation.permissionIds = templatePermissionIds;
						result.status = ContractAllocationResult::RS_DONE;

						JournalEntry entry = CreateEntry(actor, IContractEventInfo::ET_PERMISSIONS_CHANGED, FindTenantName(allocation.granteeTenantId));
						entry.subjectId = allocation.allocationId;
						record.journal.append(entry);
						if (contract.GetSignedAt().isValid()){
							const QString eventType = isAdded ? TenantEvent::s_contractPermissionsReceived : TenantEvent::s_contractPermissionsWithdrawn;
							record.events.append(CreateTenantEvent(eventType, contract, actor.tenantId, {allocation.granteeTenantId}));
						}
					}
					else{
						result.status = ContractAllocationResult::RS_FAILED;
					}
				}

				contractResults.append(result);
			}

			contract.SetAllocations(allocations);

			return true;
		}, contractError);

		if (!isChanged){
			// Nothing of the contract was stored: every allocation of it keeps what it gave
			for (ContractAllocationResult& result : contractResults){
				result.status = ContractAllocationResult::RS_FAILED;
				result.errorMessage = contractError;
			}
		}

		results += contractResults;
	}

	return true;
}


bool CContractManagerComp::GetGrantablePermissions(const ContractActor& actor, QByteArrayList& permissionIds, QString& errorMessage) const
{
	permissionIds.clear();
	if (actor.tenantId.isEmpty()){
		errorMessage = QStringLiteral("The organization is missing");

		return false;
	}

	// The same scope a given permission is checked against
	AllocationScope scope;
	if (!ReadAllocationScope(actor.productId, actor.tenantId, scope, errorMessage)){
		return false;
	}

	permissionIds = FilterToScope(QByteArrayList(scope.productPermissions.cbegin(), scope.productPermissions.cend()), scope);
	std::sort(permissionIds.begin(), permissionIds.end());

	return true;
}


bool CContractManagerComp::GetGrantableRoles(
			const ContractActor& actor,
			ContractGrantableRoles& roles,
			QString& errorMessage,
			const QByteArrayList* roleIdsPtr) const
{
	roles.clear();
	if (actor.tenantId.isEmpty()){
		errorMessage = QStringLiteral("The organization is missing");

		return false;
	}

	if (roleIdsPtr != nullptr && roleIdsPtr->isEmpty()){
		return true;
	}

	AllocationScope scope;
	QList<OrganizationRole> organizationRoles;
	if (!ReadAllocationScope(actor.productId, actor.tenantId, scope, errorMessage)
				|| !ReadOrganizationRoles(actor.tenantId, actor.productId, organizationRoles, errorMessage, roleIdsPtr)){
		return false;
	}

	for (const OrganizationRole& organizationRole : std::as_const(organizationRoles)){
		ContractGrantableRole role;
		role.roleId = organizationRole.roleId;
		role.name = organizationRole.name;
		role.description = organizationRole.description;
		role.permissionIds = FilterToScope(organizationRole.permissionIds, scope);
		for (const QByteArray& permissionId : organizationRole.permissionIds){
			if (!role.permissionIds.contains(permissionId)){
				role.excludedPermissionIds.append(permissionId);
			}
		}

		roles.append(role);
	}

	std::sort(roles.begin(), roles.end(), [](const ContractGrantableRole& first, const ContractGrantableRole& second){
		return first.name.localeAwareCompare(second.name) < 0;
	});

	return true;
}


bool CContractManagerComp::WithdrawAllocation(const ContractActor& actor, const QByteArray& contractId, const QByteArray& allocationId, QString& errorMessage)
{
	return ChangeContract(actor, contractId, [&](IContractInfo& contract, ChangeRecord& record, QString& error){
		if (!CanPartyChangeAllocations(contract, actor.tenantId, error)){
			return false;
		}

		IContractInfo::Allocations allocations = contract.GetAllocations();
		const int allocationIndex = FindContractAllocation(allocations, allocationId);
		if (allocationIndex < 0 || allocations[allocationIndex].grantorTenantId != actor.tenantId){
			error = QStringLiteral("Only the organization that gave the permissions can take them back");

			return false;
		}

		const QByteArray granteeTenantId = allocations[allocationIndex].granteeTenantId;
		allocations.removeAt(allocationIndex);
		contract.SetAllocations(allocations);

		JournalEntry entry = CreateEntry(actor, IContractEventInfo::ET_PERMISSIONS_WITHDRAWN, FindTenantName(granteeTenantId));
		entry.subjectId = allocationId;
		record.journal.append(entry);
		if (contract.GetSignedAt().isValid()){
			record.events.append(CreateTenantEvent(TenantEvent::s_contractPermissionsWithdrawn, contract, actor.tenantId, {granteeTenantId}));
		}

		return true;
	}, errorMessage);
}


bool CContractManagerComp::AddAttachment(
			const ContractActor& actor,
			const QByteArray& contractId,
			const IContractInfo::Attachment& attachment,
			bool isInternal,
			QString& errorMessage)
{
	if (attachment.attachmentId.isEmpty() || attachment.fileName.isEmpty()){
		errorMessage = QStringLiteral("The file could not be attached: it has no name or was not stored");

		return false;
	}

	IContractInfo::Attachment newAttachment = attachment;
	newAttachment.addedByTenantId = actor.tenantId;
	newAttachment.addedByUserId = actor.userId;
	newAttachment.addedAt = QDateTime::currentDateTimeUtc();
	newAttachment.isReplaced = false;

	if (isInternal){
		QMutexLocker locker(&m_changeMutex);

		IContractInfoUniquePtr contractPtr = ReadContract(contractId);
		if (!contractPtr.IsValid() || actor.productId.isEmpty() || contractPtr->GetProductId() != actor.productId
					|| FindContractParty(contractPtr->GetParties(), actor.tenantId) < 0){
			errorMessage = QStringLiteral("The organization is not a party of the contract");

			return false;
		}

		IContractPartyPrivateInfoUniquePtr privateInfoPtr = ReadPrivateInfo(contractId, actor.tenantId);
		if (!privateInfoPtr.IsValid()){
			errorMessage = QStringLiteral("The records of the party could not be read");

			return false;
		}

		IContractInfo::Attachments attachments = privateInfoPtr->GetAttachments();
		for (IContractInfo::Attachment& otherAttachment : attachments){
			if (otherAttachment.attachmentId == newAttachment.replacesAttachmentId){
				otherAttachment.isReplaced = true;
			}
		}

		attachments.append(newAttachment);
		privateInfoPtr->SetAttachments(attachments);
		privateInfoPtr->SetUpdatedAt(newAttachment.addedAt);
		if (!StorePrivateInfo(*privateInfoPtr)){
			errorMessage = QStringLiteral("The records of the party could not be stored");

			return false;
		}

		ChangeRecord record;
		JournalEntry entry = CreateEntry(actor, IContractEventInfo::ET_ATTACHMENT_ADDED, newAttachment.fileName);
		entry.subjectId = newAttachment.attachmentId;
		entry.isPrivate = true;
		record.journal.append(entry);
		Announce(*contractPtr, record);

		return true;
	}

	return ChangeContract(actor, contractId, [&](IContractInfo& contract, ChangeRecord& record, QString& error){
		const ContractState state = ComputeContractState(contract, QDateTime::currentDateTimeUtc()).state;
		// Before the contract is concluded its files are terms the parties sign, after it they are not
		const bool isTermsPart = !contract.GetSignedAt().isValid();
		if (contract.GetCancelledAt().isValid() || state == CS_EXPIRED || state == CS_TERMINATED || state == CS_SUPERSEDED){
			error = QStringLiteral("The contract has ended: no files can be attached");

			return false;
		}

		if (isTermsPart && actor.tenantId != contract.GetInitiatorTenantId()){
			error = QStringLiteral("Files of the terms can be attached only by the organization that started the contract");

			return false;
		}

		IContractInfo::Attachments attachments = contract.GetAttachments();
		if (!newAttachment.replacesAttachmentId.isEmpty()){
			const int replacedIndex = FindContractAttachment(attachments, newAttachment.replacesAttachmentId);
			if (replacedIndex < 0 || attachments[replacedIndex].isReplaced || IsTermsAttachment(contract, attachments[replacedIndex]) != isTermsPart){
				error = QStringLiteral("A new version can be attached only to the current version of a file. Signed files cannot be replaced");

				return false;
			}

			if (attachments[replacedIndex].addedByTenantId != actor.tenantId){
				error = QStringLiteral("Only the organization that attached the file can attach its new version");

				return false;
			}

			attachments[replacedIndex].isReplaced = true;
		}

		attachments.append(newAttachment);
		contract.SetAttachments(attachments);

		// The parties signed other files
		if (isTermsPart){
			RestartReview(contract);
		}

		JournalEntry entry = CreateEntry(
					actor,
					newAttachment.replacesAttachmentId.isEmpty() ? IContractEventInfo::ET_ATTACHMENT_ADDED : IContractEventInfo::ET_ATTACHMENT_REPLACED,
					newAttachment.fileName);
		entry.subjectId = newAttachment.attachmentId;
		record.journal.append(entry);
		if (isTermsPart && contract.GetSubmittedAt().isValid()){
			record.events.append(CreateTenantEvent(TenantEvent::s_contractTermsChanged, contract, actor.tenantId, GetContractPartyTenantIds(contract)));
		}

		return true;
	}, errorMessage);
}


bool CContractManagerComp::SetPrivateInfo(const ContractActor& actor, const QByteArray& contractId, const ContractPrivateInfoUpdate& update, QString& errorMessage)
{
	QMutexLocker locker(&m_changeMutex);

	IContractInfoUniquePtr contractPtr = ReadContract(contractId);
	if (!contractPtr.IsValid() || actor.productId.isEmpty() || contractPtr->GetProductId() != actor.productId
				|| FindContractParty(contractPtr->GetParties(), actor.tenantId) < 0
				|| (!contractPtr->GetSubmittedAt().isValid() && contractPtr->GetInitiatorTenantId() != actor.tenantId)){
		errorMessage = QStringLiteral("The organization is not a party of the contract");

		return false;
	}

	IContractPartyPrivateInfoUniquePtr storedInfoPtr = ReadPrivateInfo(contractId, actor.tenantId);
	if (!storedInfoPtr.IsValid()){
		errorMessage = QStringLiteral("The records of the party could not be read");

		return false;
	}

	// The notifications of the contract go to the responsible user: one of the organization only
	if (update.responsibleUserId && !update.responsibleUserId->isEmpty() && !IsTenantUser(actor.tenantId, *update.responsibleUserId)){
		errorMessage = QStringLiteral("The responsible user is not a member of the organization");

		return false;
	}

	const QString internalNumber = update.internalNumber.value_or(storedInfoPtr->GetInternalNumber());
	const QByteArray responsibleUserId = update.responsibleUserId.value_or(storedInfoPtr->GetResponsibleUserId());
	const QString notes = update.notes.value_or(storedInfoPtr->GetNotes());
	const int reminderDays = update.reminderDays ? qMax(0, *update.reminderDays) : storedInfoPtr->GetReminderDays();
	if (storedInfoPtr->GetInternalNumber() == internalNumber
				&& storedInfoPtr->GetResponsibleUserId() == responsibleUserId
				&& storedInfoPtr->GetNotes() == notes
				&& storedInfoPtr->GetReminderDays() == reminderDays){
		return true;
	}

	storedInfoPtr->SetInternalNumber(internalNumber);
	storedInfoPtr->SetResponsibleUserId(responsibleUserId);
	storedInfoPtr->SetNotes(notes);
	storedInfoPtr->SetReminderDays(reminderDays);
	storedInfoPtr->SetUpdatedAt(QDateTime::currentDateTimeUtc());
	if (!StorePrivateInfo(*storedInfoPtr)){
		errorMessage = QStringLiteral("The records of the party could not be stored");

		return false;
	}

	ChangeRecord record;
	JournalEntry entry = CreateEntry(actor, IContractEventInfo::ET_PRIVATE_INFO_CHANGED);
	entry.isPrivate = true;
	record.journal.append(entry);
	Announce(*contractPtr, record);

	return true;
}


bool CContractManagerComp::IsTenantUser(const QByteArray& tenantId, const QByteArray& userId) const
{
	ITenantInfoUniquePtr tenantPtr = m_tenantManagerCompPtr->GetTenant(tenantId);
	if (tenantPtr.IsValid() && tenantPtr->GetOwnerId() == userId){
		return true;
	}

	ITenantMembershipUniquePtr membershipPtr = m_membershipManagerCompPtr->FindMembership(userId, tenantId);

	return membershipPtr.IsValid() && membershipPtr->IsActive();
}


bool CContractManagerComp::RecordDocumentEvents(const QByteArray& productId, const ContractDocumentEvents& events, QString& errorMessage, bool* isRetryablePtr)
{
	if (isRetryablePtr != nullptr){
		*isRetryablePtr = false;
	}

	if (productId.isEmpty()){
		errorMessage = QStringLiteral("The events of the documents come from the server of a product");

		return false;
	}

	QMutexLocker locker(&m_changeMutex);

	// Every event is checked first, so a refused one records nothing
	QHash<QByteArray, IContractInfoSharedPtr> contracts;
	for (const ContractDocumentEvent& event : events){
		if (!IsContractDocumentEventType(event.eventType) || event.tenantId.isEmpty() || event.peerTenantId.isEmpty() || event.tenantId == event.peerTenantId){
			errorMessage = QStringLiteral("Invalid event of the documents of contract '%1'").arg(QString::fromUtf8(event.contractId));

			return false;
		}

		if (!contracts.contains(event.contractId)){
			IContractInfoUniquePtr contractPtr = ReadContract(event.contractId);

			// A read that failed may be an outage of the storage: the product sends the events again, up to its limit
			if (!contractPtr.IsValid()){
				errorMessage = QStringLiteral("The contract '%1' could not be read").arg(QString::fromUtf8(event.contractId));
				if (isRetryablePtr != nullptr){
					*isRetryablePtr = true;
				}

				return false;
			}

			if (contractPtr->GetProductId() != productId){
				errorMessage = QStringLiteral("The contract '%1' is not one of the product").arg(QString::fromUtf8(event.contractId));

				return false;
			}

			contracts.insert(event.contractId, IContractInfoSharedPtr::CreateFromUnique(std::move(contractPtr)));
		}

		// The two organizations of the shares, or an organization and a user of the list of its contract with people
		// giving documents of its personal space
		const IContractInfo& contract = *contracts.value(event.contractId);
		const IContractInfo::Parties parties = contract.GetParties();
		const bool isTenantParty = FindContractParty(parties, event.tenantId) >= 0;
		const bool isPeerParty = FindContractParty(parties, event.peerTenantId) >= 0;
		bool isUserListed = false;
		if (isTenantParty != isPeerParty && FindAudienceParty(contract) >= 0){
			int acceptanceRequired = -1;
			if (!m_contractAudienceCompPtr->FindEntry(event.contractId, isTenantParty ? event.peerTenantId : event.tenantId, isUserListed, acceptanceRequired)){
				errorMessage = QStringLiteral("The list of the users of the contract '%1' could not be read").arg(QString::fromUtf8(event.contractId));
				if (isRetryablePtr != nullptr){
					*isRetryablePtr = true;
				}

				return false;
			}
		}

		if (!(isTenantParty && isPeerParty) && !isUserListed){
			errorMessage = QStringLiteral("The organizations are not parties of the contract '%1'").arg(QString::fromUtf8(event.contractId));

			return false;
		}
	}

	const QDateTime now = QDateTime::currentDateTimeUtc();
	QHash<QByteArray, QByteArrayList> changedTenantIds;
	bool isStored = true;
	for (const ContractDocumentEvent& event : events){
		const IContractInfoSharedPtr contractPtr = contracts.value(event.contractId);

		// The ID the product gave is made one of the product, so no product names an event of another one.
		// An event stored by an earlier delivery is not stored and told again
		static const QUuid s_documentEventNamespace(QStringLiteral("{6d1f3a8e-2b47-4c59-9e0a-5f8b7c3d2e14}"));
		const QByteArray eventId = event.eventId.isEmpty()
					? CreateId()
					: QUuid::createUuidV5(s_documentEventNamespace, productId + '/' + event.eventId).toByteArray(QUuid::WithoutBraces);
		if (!event.eventId.isEmpty()){
			imtbase::IObjectCollection::DataPtr storedDataPtr;
			if (m_eventCollectionCompPtr->GetObjectData(eventId, storedDataPtr) && storedDataPtr.IsValid()){
				continue;
			}
		}

		IContractEventInfoUniquePtr eventPtr = m_eventFactoryCompPtr.CreateInstance();
		if (!eventPtr.IsValid()){
			isStored = false;

			break;
		}

		// The documents are the business of the two parties of the shares only
		eventPtr->SetEventId(eventId);
		eventPtr->SetContractId(event.contractId);
		eventPtr->SetEventType(event.eventType);
		eventPtr->SetTenantId(event.tenantId);
		eventPtr->SetPeerTenantId(event.peerTenantId);
		eventPtr->SetUserId(event.userId);
		eventPtr->SetUserName(event.userName);
		eventPtr->SetTime(now);
		eventPtr->SetRevision(contractPtr->GetRevision());
		eventPtr->SetComment(event.comment);
		eventPtr->SetPrivate(true);

		if (m_eventCollectionCompPtr->InsertNewObject("ContractEvent", QString(), QString(), eventPtr.GetPtr(), eventId).isEmpty()){
			SendErrorMessage(0, QStringLiteral("An entry of the journal of the contract '%1' could not be stored").arg(QString::fromUtf8(event.contractId)), "CContractManagerComp");
			isStored = false;

			break;
		}

		QString tenantEventType;
		switch (event.eventType){
		case IContractEventInfo::ET_DOCUMENTS_SHARED:
			tenantEventType = TenantEvent::s_contractDocumentsReceived;
			break;
		case IContractEventInfo::ET_DOCUMENT_SHARES_CHANGED:
			tenantEventType = TenantEvent::s_contractDocumentSharesChanged;
			break;
		case IContractEventInfo::ET_DOCUMENT_SHARES_REVOKED:
			tenantEventType = TenantEvent::s_contractDocumentSharesRevoked;
			break;
		case IContractEventInfo::ET_DOCUMENT_SHARES_DECLINED:
			tenantEventType = TenantEvent::s_contractDocumentSharesDeclined;
			break;
		default:
			break;
		}

		if (!tenantEventType.isEmpty()){
			TenantEvent::Publish(this, CreateTenantEvent(tenantEventType, *contractPtr, event.tenantId, {event.peerTenantId}));
		}

		QByteArrayList& tenantIds = changedTenantIds[event.contractId];
		for (const QByteArray& tenantId : {event.tenantId, event.peerTenantId}){
			if (!tenantIds.contains(tenantId)){
				tenantIds.append(tenantId);
			}
		}
	}

	// The open views of the parties read the journal again, once for a contract
	for (auto iter = changedTenantIds.constBegin(); iter != changedTenantIds.constEnd(); ++iter){
		TenantEvent::Publish(this, CreateTenantEvent(TenantEvent::s_contractChanged, *contracts.value(iter.key()), QByteArray(), iter.value()));
	}

	// The stored ones are told; the rest comes again with the same IDs
	if (!isStored){
		errorMessage = QStringLiteral("Not all events of the documents could be stored");
		if (isRetryablePtr != nullptr){
			*isRetryablePtr = true;
		}

		return false;
	}

	return true;
}


bool CContractManagerComp::SetDocumentDistribution(
			const ContractActor& actor,
			const QByteArray& contractId,
			int distributionMode,
			const QByteArrayList& groupIds,
			QString& errorMessage)
{
	if (distributionMode < -1 || distributionMode >= IDocumentShareInfo::DDM_CONTRACT_DEFAULT){
		errorMessage = QStringLiteral("Invalid distribution of the documents");

		return false;
	}

	QMutexLocker locker(&m_changeMutex);

	IContractInfoUniquePtr contractPtr = ReadContract(contractId);
	if (!contractPtr.IsValid() || actor.productId.isEmpty() || contractPtr->GetProductId() != actor.productId
				|| FindContractParty(contractPtr->GetParties(), actor.tenantId) < 0
				|| (!contractPtr->GetSubmittedAt().isValid() && contractPtr->GetInitiatorTenantId() != actor.tenantId)){
		errorMessage = QStringLiteral("The organization is not a party of the contract");

		return false;
	}

	QByteArrayList checkedGroupIds;
	if (distributionMode == IDocumentShareInfo::DDM_GROUPS){
		if (!CheckOrganizationGroups(actor.tenantId, groupIds, checkedGroupIds, errorMessage)){
			return false;
		}

		// Giving the documents to no group is giving them to the distributors only
		if (checkedGroupIds.isEmpty()){
			distributionMode = IDocumentShareInfo::DDM_UNDISTRIBUTED;
		}
	}

	IContractPartyPrivateInfoUniquePtr privateInfoPtr = ReadPrivateInfo(contractId, actor.tenantId);
	if (!privateInfoPtr.IsValid()){
		errorMessage = QStringLiteral("The records of the party could not be read");

		return false;
	}

	if (privateInfoPtr->GetDocumentDistributionMode() == distributionMode && privateInfoPtr->GetDocumentGroupIds() == checkedGroupIds){
		return true;
	}

	privateInfoPtr->SetDocumentDistributionMode(distributionMode);
	privateInfoPtr->SetDocumentGroupIds(checkedGroupIds);
	privateInfoPtr->SetUpdatedAt(QDateTime::currentDateTimeUtc());
	if (!StorePrivateInfo(*privateInfoPtr)){
		errorMessage = QStringLiteral("The records of the party could not be stored");

		return false;
	}

	// The servers of the product read the decision with the related organizations of the party
	ChangeRecord record;
	JournalEntry entry = CreateEntry(actor, IContractEventInfo::ET_DOCUMENT_DISTRIBUTION_CHANGED);
	entry.isPrivate = true;
	record.journal.append(entry);
	Announce(*contractPtr, record);

	return true;
}


bool CContractManagerComp::SetAllocationGroups(
			const ContractActor& actor,
			const QByteArray& contractId,
			const QByteArray& allocationId,
			const QByteArrayList& groupIds,
			QString& errorMessage)
{
	if (contractId.isEmpty() || allocationId.isEmpty()){
		errorMessage = QStringLiteral("The organization gives only the permissions it receives");

		return false;
	}

	return SetReceivedGroups(actor, contractId, allocationId, false, groupIds, errorMessage);
}


bool CContractManagerComp::SetReceivedGroups(
			const ContractActor& actor,
			const QByteArray& contractId,
			const QByteArray& allocationId,
			bool isInherited,
			const QByteArrayList& groupIds,
			QString& errorMessage)
{
	if (contractId.isEmpty()){
		if (!allocationId.isEmpty()){
			errorMessage = QStringLiteral("An allocation belongs to a contract");

			return false;
		}

		// Nothing above the organization: dropping its choice is choosing nobody
		return SetOrganizationReceivedGroups(actor, isInherited ? QByteArrayList() : groupIds, errorMessage);
	}

	QMutexLocker locker(&m_changeMutex);

	IContractInfoUniquePtr contractPtr = ReadContract(contractId);
	if (!contractPtr.IsValid() || actor.productId.isEmpty() || contractPtr->GetProductId() != actor.productId){
		errorMessage = QStringLiteral("The contract could not be read");

		return false;
	}

	// A party chooses for the contract once it is sent; an allocation is chosen by its grantee only
	if (!contractPtr->GetSubmittedAt().isValid() || FindContractParty(contractPtr->GetParties(), actor.tenantId) < 0){
		errorMessage = QStringLiteral("The organization gives only the permissions it receives");

		return false;
	}

	if (!allocationId.isEmpty()){
		const IContractInfo::Allocations allocations = contractPtr->GetAllocations();
		const int allocationIndex = FindContractAllocation(allocations, allocationId);
		if (allocationIndex < 0 || allocations[allocationIndex].granteeTenantId != actor.tenantId){
			errorMessage = QStringLiteral("The organization gives only the permissions it receives");

			return false;
		}
	}

	QByteArrayList checkedGroupIds;
	if (!isInherited && !CheckOrganizationGroups(actor.tenantId, groupIds, checkedGroupIds, errorMessage)){
		return false;
	}

	IContractPartyPrivateInfoUniquePtr privateInfoPtr = ReadPrivateInfo(contractId, actor.tenantId);
	if (!privateInfoPtr.IsValid()){
		errorMessage = QStringLiteral("The records of the party could not be read");

		return false;
	}

	if (!allocationId.isEmpty()){
		if (isInherited){
			RemoveAllocationGroupIds(*privateInfoPtr, allocationId);
		}
		else{
			SetAllocationGroupIds(*privateInfoPtr, allocationId, checkedGroupIds);
		}
	}
	else{
		privateInfoPtr->SetReceivedGroupsChosen(!isInherited);
		privateInfoPtr->SetReceivedGroupIds(checkedGroupIds);
	}

	privateInfoPtr->SetUpdatedAt(QDateTime::currentDateTimeUtc());
	if (!StorePrivateInfo(*privateInfoPtr)){
		errorMessage = QStringLiteral("The records of the party could not be stored");

		return false;
	}

	ChangeRecord record;
	JournalEntry entry = CreateEntry(actor, IContractEventInfo::ET_ALLOCATION_GROUPS_CHANGED);
	entry.subjectId = allocationId;
	entry.isPrivate = true;
	record.journal.append(entry);
	Announce(*contractPtr, record);

	return true;
}


bool CContractManagerComp::CheckOrganizationGroups(
			const QByteArray& tenantId,
			const QByteArrayList& groupIds,
			QByteArrayList& checkedGroupIds,
			QString& errorMessage) const
{
	for (const QByteArray& groupId : groupIds){
		bool isRead = false;
		if (!m_bindingManagerCompPtr->HasBinding(tenantId, s_groupEntityType, groupId, &isRead)){
			errorMessage = isRead
						? QStringLiteral("The group '%1' is not a group of the organization").arg(QString::fromUtf8(groupId))
						: QStringLiteral("The groups of the organization could not be read");

			return false;
		}

		if (!checkedGroupIds.contains(groupId)){
			checkedGroupIds.append(groupId);
		}
	}

	return true;
}


bool CContractManagerComp::SetOrganizationReceivedGroups(const ContractActor& actor, const QByteArrayList& groupIds, QString& errorMessage)
{
	if (actor.productId.isEmpty() || actor.tenantId.isEmpty()){
		errorMessage = QStringLiteral("The organization could not be read");

		return false;
	}

	QByteArrayList checkedGroupIds;
	if (!CheckOrganizationGroups(actor.tenantId, groupIds, checkedGroupIds, errorMessage)){
		return false;
	}

	QMutexLocker locker(&m_changeMutex);

	IContractPartyPrivateInfoUniquePtr recordPtr = ReadPrivateInfo(GetOrganizationRecordId(actor.productId), actor.tenantId);
	if (!recordPtr.IsValid()){
		errorMessage = QStringLiteral("The records of the organization could not be read");

		return false;
	}

	if (recordPtr->GetReceivedGroupIds() == checkedGroupIds){
		return true;
	}

	recordPtr->SetReceivedGroupsChosen(true);
	recordPtr->SetReceivedGroupIds(checkedGroupIds);
	recordPtr->SetUpdatedAt(QDateTime::currentDateTimeUtc());
	if (!StorePrivateInfo(*recordPtr)){
		errorMessage = QStringLiteral("The records of the organization could not be stored");

		return false;
	}

	// The access of the members changes in every contract giving the organization permissions: the database selects them
	for (const IContractInfoSharedPtr& contractPtr : GetContractsGivingTo({actor.tenantId}, QByteArray(), actor.productId)){
		QVariantMap changed = CreateTenantEvent(TenantEvent::s_contractChanged, *contractPtr, QByteArray(), {actor.tenantId});
		changed.insert(TenantEvent::s_userId, actor.userId);
		changed.insert(TenantEvent::s_userName, actor.userName);
		TenantEvent::Publish(this, changed);
	}

	return true;
}


bool CContractManagerComp::RecordReminder(const QByteArray& contractId, const QByteArray& tenantId, const QByteArray& reminderKey)
{
	QMutexLocker locker(&m_changeMutex);

	IContractInfoUniquePtr contractPtr = ReadContract(contractId);
	if (!contractPtr.IsValid()){
		return false;
	}

	// One reminder for each key: the record is looked for, the journal is not read
	bool isFound = false;
	if (!FindJournalEvent(contractId, tenantId, IContractEventInfo::ET_REMINDER_SENT, reminderKey, isFound) || isFound){
		return false;
	}

	ChangeRecord record;
	JournalEntry entry;
	entry.type = IContractEventInfo::ET_REMINDER_SENT;
	entry.tenantId = tenantId;
	entry.subjectId = reminderKey;
	entry.isPrivate = true;
	record.journal.append(entry);

	QVariantMap reminder = CreateTenantEvent(TenantEvent::s_contractReminder, *contractPtr, QByteArray(), {tenantId});
	reminder.insert(TenantEvent::s_reminderKey, reminderKey);
	record.events.append(reminder);
	Announce(*contractPtr, record);

	return true;
}


bool CContractManagerComp::AnnounceTimeChanges(const QDateTime& from, const QDateTime& to)
{
	iprm::CTextParam timesParam;
	timesParam.SetText(from.toUTC().toString(Qt::ISODateWithMs) + QLatin1Char('/') + to.toUTC().toString(Qt::ISODateWithMs));
	iprm::CParamsSet filterParams;
	filterParams.SetEditableParameter(s_timeChangesFilterParamId, &timesParam);

	ilog::CMessageContainer readErrors;
	const QByteArrayList contractIds = m_contractCollectionCompPtr->GetElementIds(0, -1, &filterParams, &readErrors);
	if (readErrors.GetWorstCategory() >= istd::IInformationProvider::IC_ERROR){
		return false;
	}

	for (qsizetype offset = 0; offset < contractIds.size(); offset += s_contractPortionSize){
		const QByteArrayList portionIds = contractIds.mid(offset, s_contractPortionSize);
		bool isRead = true;
		const std::vector<IContractInfoUniquePtr> contracts = ReadContracts(portionIds, isRead);
		QList<QVariantMap> events;
		for (qsizetype index = 0; index < portionIds.size(); ++index){
			const IContractInfoUniquePtr& contractPtr = contracts[size_t(index)];
			if (contractPtr.IsValid()){
				if (IsChangedByTimeUntil(*contractPtr, from, to)){
					events.append(CreateTenantEvent(TenantEvent::s_contractChanged, *contractPtr, QByteArray(), GetContractPartyTenantIds(*contractPtr)));
				}
			}
			else{
				// Not tried again: one broken contract would announce all the others of the same time again and again
				SendErrorMessage(0, QStringLiteral("The contract '%1' started or ended, but it could not be read: its parties are not told").arg(QString::fromUtf8(portionIds[index])), "CContractManagerComp");
			}
		}

		// At once: the servers of the products drop the access they keep with each announcement
		TenantEvent::PublishAll(this, events);
	}

	return true;
}


bool CContractManagerComp::ChangeNextContractsUnderFrameworks()
{
	QMutexLocker locker(&m_changeMutex);

	if (m_frameworkPass.frameworkId.isEmpty()){
		m_frameworkPass.frameworkId = FindFrameworkToPassOn();
		if (m_frameworkPass.frameworkId.isEmpty()){
			return false;
		}
	}

	if (!ChangePortionUnder(m_frameworkPass)){
		return true;
	}

	if (m_frameworkPass.isFailed){
		FrameworkRetry& retry = m_frameworkRetries[m_frameworkPass.frameworkId];
		retry.intervalSecs = qBound(s_firstFrameworkRetryInterval, retry.intervalSecs * 2, s_maxFrameworkRetryInterval);
		retry.time = QDateTime::currentDateTimeUtc().addSecs(retry.intervalSecs);
	}
	else{
		m_frameworkRetries.remove(m_frameworkPass.frameworkId);
	}
	m_frameworkPass = FrameworkPass();

	return true;
}


// protected methods

// reimplemented (icomp::CComponentBase)

void CContractManagerComp::OnComponentCreated()
{
	BaseClass::OnComponentCreated();

	// The tables are made with the collections: the queries of the grants, the members and the journals need them before the first contract
	m_contractCollectionCompPtr.EnsureInitialized();
	m_privateCollectionCompPtr.EnsureInitialized();
	m_acceptanceCollectionCompPtr.EnsureInitialized();
	m_eventCollectionCompPtr.EnsureInitialized();

	const qsizetype cacheSize = qMax(1, *m_cacheSizeAttrPtr);

	QMutexLocker locker(&m_cacheMutex);
	m_contractCache.setMaxCost(cacheSize);
	m_partyContractIdsCache.setMaxCost(cacheSize * s_partyContractIdsPerCacheEntry);
	m_privateInfoCache.setMaxCost(cacheSize);
	m_acceptanceCache.setMaxCost(cacheSize);
}


// private methods

bool CContractManagerComp::FindJournalEvent(
			const QByteArray& contractId,
			const QByteArray& tenantId,
			IContractEventInfo::EventType eventType,
			const QByteArray& subjectId,
			bool& isFound) const
{
	return m_journalCompPtr->FindEvent(contractId, tenantId, eventType, subjectId, isFound);
}


IContractInfoUniquePtr CContractManagerComp::PrepareDraft(
			const ContractActor& actor,
			const IContractInfo& draft,
			const QByteArray& contractId,
			QString& errorMessage)
{
	ITenantInfoUniquePtr tenantPtr = m_tenantManagerCompPtr->GetTenant(actor.tenantId);
	if (actor.tenantId.isEmpty() || !tenantPtr.IsValid()){
		errorMessage = QStringLiteral("A contract is concluded by an organization");

		return nullptr;
	}
	if (actor.productId.isEmpty()){
		errorMessage = QStringLiteral("The product of the contract is required");
		return nullptr;
	}

	IContractInfoUniquePtr contractPtr = m_contractFactoryCompPtr.CreateInstance();
	if (!contractPtr.IsValid()){
		errorMessage = QStringLiteral("The contract could not be created");

		return nullptr;
	}

	const QDateTime now = QDateTime::currentDateTimeUtc();
	contractPtr->SetContractId(contractId);
	contractPtr->SetProductId(actor.productId);
	contractPtr->SetInitiatorTenantId(actor.tenantId);
	contractPtr->SetCreatedByUserId(actor.userId);
	contractPtr->SetCreatedAt(now);
	contractPtr->SetUpdatedAt(now);
	contractPtr->SetRevision(1);

	if (!ApplyDraft(draft, *contractPtr, errorMessage)){
		return nullptr;
	}

	contractPtr->SetContentHash(ComputeContractContentHash(*contractPtr));

	return contractPtr;
}


bool CContractManagerComp::PrepareSubmission(const ContractActor& actor, IContractInfo& contract, int expectedRevision, ChangeRecord& record, QString& error)
{
	if (actor.tenantId != contract.GetInitiatorTenantId() || contract.GetSubmittedAt().isValid()){
		error = QStringLiteral("The contract can be sent only by the organization that started it, and only while it is a draft");

		return false;
	}

	IContractInfo::Parties parties = contract.GetParties();
	int unknownCount = 0;
	for (const IContractInfo::Party& party : std::as_const(parties)){
		if (IsUnknownChannel(party.channel)){
			++unknownCount;
		}
	}

	if (!CheckRevision(contract, expectedRevision, error) || !CheckSendable(contract, error)
				|| !CheckInvitationLimit(contract.GetInitiatorTenantId(), unknownCount, error)){
		return false;
	}

	record.unknownInvitations = unknownCount;

	const QDateTime now = QDateTime::currentDateTimeUtc();
	contract.SetNumber(CreateNumber(contract));
	contract.SetSubmittedAt(now);
	for (IContractInfo::Party& party : parties){
		// A group and a list of users agree by the answers of their users, not by a signature
		if (party.kind == IContractInfo::PK_GROUP || party.kind == IContractInfo::PK_AUDIENCE){
			continue;
		}

		party.state = IContractInfo::PS_REVIEWING;
		party.stateChangedAt = now;
	}

	contract.SetParties(parties);

	record.journal.append(CreateEntry(actor, IContractEventInfo::ET_SUBMITTED));
	record.events.append(CreateTenantEvent(TenantEvent::s_contractInvitationReceived, contract, actor.tenantId, GetContractPartyTenantIds(contract)));

	return true;
}


bool CContractManagerComp::ApplySignature(
			const ContractActor& actor,
			IContractInfo& contract,
			int expectedRevision,
			const ContractSignatureRequest& signature,
			ChangeRecord& record,
			QString& error)
{
	const QDateTime now = QDateTime::currentDateTimeUtc();
	IContractInfo::Parties parties = contract.GetParties();
	const int partyIndex = FindContractParty(parties, actor.tenantId);
	if (partyIndex < 0){
		error = QStringLiteral("The organization is not a party of the contract");

		return false;
	}
	const IContractInfo::PartyState partyState = parties[partyIndex].state;
	if (!IsNegotiatedState(ComputeContractState(contract, now).state) || (partyState != IContractInfo::PS_REVIEWING && partyState != IContractInfo::PS_APPROVED)){
		error = QStringLiteral("Your organization cannot sign: it has signed already, or the offer is no longer open");

		return false;
	}

	if (!CheckRevision(contract, expectedRevision, error)){
		return false;
	}

	if (actor.userId.isEmpty()){
		error = QStringLiteral("A user signs");

		return false;
	}

	IContractInfo::Signature givenSignature;
	givenSignature.userId = actor.userId;
	givenSignature.userName = actor.userName;
	givenSignature.position = signature.position;
	givenSignature.signedAt = now;
	givenSignature.revision = contract.GetRevision();
	givenSignature.contentHash = ComputeContractContentHash(contract);

	// One signature of a user with the right to sign binds the party
	IContractInfo::Party& party = parties[partyIndex];
	party.signatures = IContractInfo::Signatures() << givenSignature;
	party.state = IContractInfo::PS_SIGNED;
	party.stateComment.clear();
	party.stateChangedAt = now;
	contract.SetParties(parties);

	record.journal.append(CreateEntry(actor, IContractEventInfo::ET_SIGNED, signature.position));

	GiveAutomaticTemplates(actor, contract, record);

	bool areAllSigned = true;
	for (const IContractInfo::Party& otherParty : std::as_const(parties)){
		areAllSigned = areAllSigned && otherParty.state == IContractInfo::PS_SIGNED;
	}

	if (areAllSigned){
		return Conclude(contract, record, error);
	}

	// The initiator follows the signatures; the others hear when the contract is concluded
	record.events.append(CreateTenantEvent(TenantEvent::s_contractSigned, contract, actor.tenantId, {contract.GetInitiatorTenantId()}));

	return true;
}


bool CContractManagerComp::ChangeContract(const ContractActor& actor, const QByteArray& contractId, const ContractChange& change, QString& errorMessage)
{
	QMutexLocker locker(&m_changeMutex);

	IContractInfoUniquePtr contractPtr = ReadContract(contractId);
	IContractInfoUniquePtr previousContractPtr = ReadContract(contractId);
	if (!contractPtr.IsValid() || !previousContractPtr.IsValid() || actor.productId.isEmpty()
				|| contractPtr->GetProductId() != actor.productId){
		errorMessage = QStringLiteral("The contract could not be read");

		return false;
	}

	// The draft is the business of its initiator
	const bool isParty = !actor.tenantId.isEmpty() && FindContractParty(contractPtr->GetParties(), actor.tenantId) >= 0;
	if (!isParty || (!contractPtr->GetSubmittedAt().isValid() && actor.tenantId != contractPtr->GetInitiatorTenantId())){
		errorMessage = QStringLiteral("The organization is not a party of the contract");

		return false;
	}

	ChangeRecord record;
	if (!change(*contractPtr, record, errorMessage)){
		return false;
	}

	if (contractPtr->IsEqual(*previousContractPtr) && record.journal.isEmpty()){
		return true;
	}

	contractPtr->SetContentHash(ComputeContractContentHash(*contractPtr));
	contractPtr->SetUpdatedAt(QDateTime::currentDateTimeUtc());

	// Stored together with the change, so the contracts under it get their new end also after a failure or a restart
	if (!NotePendingEnds(*previousContractPtr, *contractPtr, record.isConcluded)){
		errorMessage = QStringLiteral("A contract that this one replaces could not be read. Please try again.");

		return false;
	}

	if (!StoreContract(*contractPtr, false)){
		errorMessage = QStringLiteral("The contract could not be stored");

		return false;
	}

	RecordInvitations(contractPtr->GetInitiatorTenantId(), record.unknownInvitations);

	if (record.isConcluded){
		CompleteConclusion(*contractPtr);
	}

	Announce(*contractPtr, record);

	// A few contracts under it end at once; the others and a failed one follow in the background
	if (!contractPtr->GetPendingEndTenantIds().isEmpty()){
		// The pause after an earlier failure does not hold back a new change
		m_frameworkRetries.remove(contractId);

		FrameworkPass pass;
		pass.frameworkId = contractId;
		ChangePortionUnder(pass);
	}

	return true;
}


IContractInfoUniquePtr CContractManagerComp::CopyContract(const IContractInfo& contract) const
{
	IContractInfoUniquePtr retVal = m_contractFactoryCompPtr.CreateInstance();
	if (!retVal.IsValid() || !retVal->CopyFrom(contract)){
		return nullptr;
	}

	return retVal;
}


IContractInfoUniquePtr CContractManagerComp::ReadContract(const QByteArray& contractId) const
{
	if (contractId.isEmpty()){
		return nullptr;
	}

	quint64 generation = 0;
	{
		QMutexLocker locker(&m_cacheMutex);
		const IContractInfoSharedPtr* cachedPtr = m_contractCache.object(contractId);
		if (cachedPtr != nullptr){
			return CopyContract(**cachedPtr);
		}

		generation = m_cacheGeneration;
	}

	imtbase::IObjectCollection::DataPtr dataPtr;
	if (!m_contractCollectionCompPtr->GetObjectData(contractId, dataPtr)){
		return nullptr;
	}

	const IContractInfo* storedContractPtr = dynamic_cast<const IContractInfo*>(dataPtr.GetPtr());
	if (storedContractPtr == nullptr || storedContractPtr->GetContractId() != contractId){
		return nullptr;
	}

	IContractInfoUniquePtr cachedPtr = CopyContract(*storedContractPtr);
	if (!cachedPtr.IsValid()){
		return nullptr;
	}

	IContractInfoUniquePtr retVal = CopyContract(*cachedPtr);

	QMutexLocker locker(&m_cacheMutex);
	if (m_cacheGeneration == generation){
		m_contractCache.insert(contractId, new IContractInfoSharedPtr(IContractInfoSharedPtr::CreateFromUnique(std::move(cachedPtr))));
	}

	return retVal;
}


std::vector<IContractInfoUniquePtr> CContractManagerComp::ReadContracts(const QByteArrayList& contractIds, bool& isRead) const
{
	std::vector<IContractInfoUniquePtr> retVal(size_t(contractIds.size()));

	// The places of the contracts not in the cache
	QHash<QByteArray, QList<qsizetype>> missing;
	quint64 generation = 0;
	{
		QMutexLocker locker(&m_cacheMutex);
		generation = m_cacheGeneration;
		for (qsizetype index = 0; index < contractIds.size(); ++index){
			const IContractInfoSharedPtr* cachedPtr = m_contractCache.object(contractIds[index]);
			if (cachedPtr != nullptr){
				retVal[size_t(index)] = CopyContract(**cachedPtr);
			}
			else if (!contractIds[index].isEmpty()){
				missing[contractIds[index]].append(index);
			}
		}
	}

	if (!missing.isEmpty()){
		// One query for a portion: a party of thousands of contracts is not read a contract at a time
		QList<IContractInfoSharedPtr> readContracts;
		isRead = CollectionSelection::ReadObjectsByIds(
					*m_contractCollectionCompPtr,
					missing.keys(),
					s_contractPortionSize,
					[this, &missing, &retVal, &readContracts](const QByteArray& id, const imtbase::IObjectCollection::DataPtr& dataPtr){
			const IContractInfo* storedContractPtr = dynamic_cast<const IContractInfo*>(dataPtr.GetPtr());
			const auto iter = missing.constFind(id);
			if (storedContractPtr == nullptr || iter == missing.constEnd() || storedContractPtr->GetContractId() != id){
				return storedContractPtr != nullptr;
			}

			IContractInfoUniquePtr cachedPtr = CopyContract(*storedContractPtr);
			if (!cachedPtr.IsValid()){
				return false;
			}

			for (qsizetype index : iter.value()){
				retVal[size_t(index)] = CopyContract(*cachedPtr);
			}

			readContracts.append(IContractInfoSharedPtr::CreateFromUnique(std::move(cachedPtr)));

			return true;
		}) && isRead;

		QMutexLocker locker(&m_cacheMutex);
		if (m_cacheGeneration == generation){
			for (const IContractInfoSharedPtr& contractPtr : std::as_const(readContracts)){
				m_contractCache.insert(contractPtr->GetContractId(), new IContractInfoSharedPtr(contractPtr));
			}
		}
	}

	// A contract removed since it was listed, or one that could not be read
	for (const IContractInfoUniquePtr& contractPtr : retVal){
		isRead = isRead && contractPtr.IsValid();
	}

	return retVal;
}


bool CContractManagerComp::StoreContract(const IContractInfo& contract, bool isNew)
{
	const QByteArray contractId = contract.GetContractId();
	QByteArrayList affectedTenantIds = GetContractPartyTenantIds(contract);
	if (!isNew){
		IContractInfoUniquePtr previousContractPtr = ReadContract(contractId);
		if (previousContractPtr.IsValid()){
			affectedTenantIds += GetContractPartyTenantIds(*previousContractPtr);
		}
	}

	IContractInfoUniquePtr cachedPtr = CopyContract(contract);

	istd::CChangeNotifier changeNotifier(this);

	const bool isStored = isNew
				? !m_contractCollectionCompPtr->InsertNewObject("Contract", contract.GetName(), contract.GetDescription(), &contract, contractId).isEmpty()
				: m_contractCollectionCompPtr->SetObjectData(contractId, contract);

	QMutexLocker locker(&m_cacheMutex);
	++m_cacheGeneration;
	++m_contractGeneration;

	// The parties of before and after see another list now
	for (const QByteArray& tenantId : std::as_const(affectedTenantIds)){
		m_partyContractIdsCache.remove(tenantId + ":" + contract.GetProductId());
		m_partyContractIdsCache.remove(tenantId + ":");
	}

	if (isStored && cachedPtr.IsValid()){
		m_contractCache.insert(contractId, new IContractInfoSharedPtr(IContractInfoSharedPtr::CreateFromUnique(std::move(cachedPtr))));
	}
	else{
		m_contractCache.remove(contractId);
	}

	return isStored;
}


IContractPartyPrivateInfoUniquePtr CContractManagerComp::ReadPrivateInfo(const QByteArray& contractId, const QByteArray& tenantId) const
{
	IContractPartyPrivateInfoUniquePtr retVal = m_privateFactoryCompPtr.CreateInstance();
	if (!retVal.IsValid() || contractId.isEmpty() || tenantId.isEmpty()){
		return nullptr;
	}

	const QByteArray key = GetPrivateInfoKey(contractId, tenantId);
	quint64 generation = 0;
	{
		QMutexLocker locker(&m_cacheMutex);
		generation = m_cacheGeneration;
		const IContractPartyPrivateInfoSharedPtr* cachedPtr = m_privateInfoCache.object(key);
		if (cachedPtr != nullptr){
			if (!retVal->CopyFrom(**cachedPtr)){
				return nullptr;
			}

			return retVal;
		}
	}

	imtbase::IObjectCollection::DataPtr dataPtr;
	if (m_privateCollectionCompPtr->GetObjectData(key, dataPtr)){
		const IContractPartyPrivateInfo* storedInfoPtr = dynamic_cast<const IContractPartyPrivateInfo*>(dataPtr.GetPtr());
		if (storedInfoPtr == nullptr || !retVal->CopyFrom(*storedInfoPtr)){
			return nullptr;
		}
	}
	else{
		// No record, or a record that could not be read
		bool isRead = true;
		const QByteArrayList ids = CollectionSelection::SelectIds(
					*m_privateCollectionCompPtr,
					CollectionSelection::ColumnEquals("ContractId", contractId),
					QByteArrayList(),
					&isRead);
		if (!isRead || ids.contains(key)){
			return nullptr;
		}

		retVal->SetContractId(contractId);
		retVal->SetTenantId(tenantId);
	}

	IContractPartyPrivateInfoUniquePtr cachedPtr = m_privateFactoryCompPtr.CreateInstance();
	if (cachedPtr.IsValid() && cachedPtr->CopyFrom(*retVal)){
		QMutexLocker locker(&m_cacheMutex);
		if (m_cacheGeneration == generation){
			m_privateInfoCache.insert(key, new IContractPartyPrivateInfoSharedPtr(IContractPartyPrivateInfoSharedPtr::CreateFromUnique(std::move(cachedPtr))));
		}
	}

	return retVal;
}


bool CContractManagerComp::StorePrivateInfo(const IContractPartyPrivateInfo& privateInfo)
{
	const QByteArray key = GetPrivateInfoKey(privateInfo.GetContractId(), privateInfo.GetTenantId());

	istd::CChangeNotifier changeNotifier(this);

	imtbase::IObjectCollection::DataPtr existingPtr;
	const bool isStored = m_privateCollectionCompPtr->GetObjectData(key, existingPtr)
				? m_privateCollectionCompPtr->SetObjectData(key, privateInfo)
				: !m_privateCollectionCompPtr->InsertNewObject("ContractPartyPrivateInfo", QString(), QString(), &privateInfo, key).isEmpty();

	IContractPartyPrivateInfoUniquePtr cachedPtr = m_privateFactoryCompPtr.CreateInstance();

	QMutexLocker locker(&m_cacheMutex);
	++m_cacheGeneration;
	if (isStored && cachedPtr.IsValid() && cachedPtr->CopyFrom(privateInfo)){
		m_privateInfoCache.insert(key, new IContractPartyPrivateInfoSharedPtr(IContractPartyPrivateInfoSharedPtr::CreateFromUnique(std::move(cachedPtr))));
	}
	else{
		m_privateInfoCache.remove(key);
	}

	return isStored;
}


void CContractManagerComp::Announce(const IContractInfo& contract, const ChangeRecord& record)
{
	TenantEvent::PublishAll(this, WriteJournal(contract, record));
}


QList<QVariantMap> CContractManagerComp::WriteJournal(const IContractInfo& contract, const ChangeRecord& record) const
{
	const QDateTime now = QDateTime::currentDateTimeUtc();
	for (const JournalEntry& entry : record.journal){
		IContractEventInfoUniquePtr eventPtr = m_eventFactoryCompPtr.CreateInstance();
		if (!eventPtr.IsValid()){
			continue;
		}

		const QByteArray eventId = CreateId();
		eventPtr->SetEventId(eventId);
		eventPtr->SetContractId(contract.GetContractId());
		eventPtr->SetEventType(entry.type);
		eventPtr->SetTenantId(entry.tenantId);
		eventPtr->SetUserId(entry.userId);
		eventPtr->SetUserName(entry.userName);
		eventPtr->SetTime(now);
		eventPtr->SetRevision(contract.GetRevision());
		eventPtr->SetComment(entry.comment);
		eventPtr->SetSubjectId(entry.subjectId);
		eventPtr->SetPrivate(entry.isPrivate);

		if (m_eventCollectionCompPtr->InsertNewObject("ContractEvent", QString(), QString(), eventPtr.GetPtr(), eventId).isEmpty()){
			SendErrorMessage(0, QStringLiteral("An entry of the journal of the contract '%1' could not be stored").arg(QString::fromUtf8(contract.GetContractId())), "CContractManagerComp");
		}
	}

	QList<QVariantMap> retVal = record.events;

	// Who changed the contract; a change of the private data of a party is told to that party only
	JournalEntry actor;
	bool isPrivate = !record.journal.isEmpty();
	for (const JournalEntry& entry : record.journal){
		if (!entry.userId.isEmpty()){
			actor = entry;
		}

		isPrivate = isPrivate && entry.isPrivate;
	}

	QByteArrayList recipients;
	if (!contract.GetSubmittedAt().isValid()){
		recipients = {contract.GetInitiatorTenantId()};
	}
	else if (isPrivate){
		recipients = {actor.tenantId};
	}
	else{
		recipients = GetContractPartyTenantIds(contract);
	}

	QVariantMap changed = CreateTenantEvent(
				TenantEvent::s_contractChanged,
				contract,
				QByteArray(),
				recipients);
	changed.insert(TenantEvent::s_userId, actor.userId);
	changed.insert(TenantEvent::s_userName, actor.userName);
	retVal.append(changed);

	return retVal;
}


void CContractManagerComp::AddSchemeLinks(IContractInfo& contract, const QByteArray& tenantId) const
{
	const QByteArray initiatorTenantId = contract.GetInitiatorTenantId();
	bool isStar = false;
	QByteArray starRoleId;
	if (!contract.GetTypeId().isEmpty()){
		// The center of the links is a role the initiator set for the type
		IContractTypeInfoUniquePtr typePtr = m_typeCatalogCompPtr->GetTenantType(initiatorTenantId, contract.GetTypeId());
		if (typePtr.IsValid()){
			isStar = typePtr->GetLinkScheme() == IContractTypeInfo::LS_STAR;
			starRoleId = typePtr->GetStarRoleId();
		}
	}

	const IContractInfo::Parties parties = contract.GetParties();
	QByteArray centerTenantId;
	if (isStar){
		for (const IContractInfo::Party& party : parties){
			if (party.roleId == starRoleId){
				centerTenantId = party.tenantId;

				break;
			}
		}

		if (centerTenantId.isEmpty() && !parties.isEmpty()){
			centerTenantId = parties.first().tenantId;
		}
	}

	const int partyIndex = FindContractParty(parties, tenantId);
	if (partyIndex < 0){
		return;
	}

	// A role of a party is its role on its links when the role is one of the links
	const QByteArray roleId = parties[partyIndex].roleId;
	const QString roleName = roleId.isEmpty() ? QString() : FindRoleName(roleId, initiatorTenantId, IPartyRoleInfo::RA_LINK);

	IContractInfo::Links links = contract.GetLinks();
	for (const IContractInfo::Party& other : parties){
		if (other.tenantId == tenantId || FindContractLinkOfPair(links, tenantId, other.tenantId) >= 0){
			continue;
		}

		if (isStar && tenantId != centerTenantId && other.tenantId != centerTenantId){
			continue;
		}

		IContractInfo::Link link;
		link.linkId = CreateId();
		link.tenantAId = other.tenantId;
		link.tenantBId = tenantId;
		link.roleAName = other.roleId.isEmpty() ? QString() : FindRoleName(other.roleId, initiatorTenantId, IPartyRoleInfo::RA_LINK);
		link.roleAId = link.roleAName.isEmpty() ? QByteArray() : other.roleId;
		link.roleBName = roleName;
		link.roleBId = roleName.isEmpty() ? QByteArray() : roleId;
		links.append(link);
	}

	contract.SetLinks(links);
}


bool CContractManagerComp::ApplyDraft(const IContractInfo& draft, IContractInfo& contract, QString& errorMessage) const
{
	const QByteArray initiatorTenantId = contract.GetInitiatorTenantId();
	const QDateTime now = QDateTime::currentDateTimeUtc();
	const bool isSubmitted = contract.GetSubmittedAt().isValid();

	contract.SetName(draft.GetName().trimmed());
	contract.SetDescription(draft.GetDescription());
	contract.SetTerms(draft.GetTerms());
	contract.SetEffectiveFrom(draft.GetEffectiveFrom());
	contract.SetTermDays(draft.GetTermDays());
	contract.SetValidUntil(draft.GetValidUntil());
	contract.SetAutoRenew(draft.IsAutoRenew());
	contract.SetRenewalPeriodDays(draft.GetRenewalPeriodDays());
	contract.SetRenewalNoticeDays(draft.GetRenewalNoticeDays());
	contract.SetTerminationNoticeDays(draft.GetTerminationNoticeDays());

	// The type is chosen with the draft; its slots are part of the terms
	if (draft.GetTypeId() != contract.GetTypeId() || contract.GetTypeName().isEmpty()){
		contract.SetTypeId(draft.GetTypeId());
		contract.SetTypeName(QString());
		contract.SetRoleSlots(IContractInfo::RoleSlots());
		if (!draft.GetTypeId().isEmpty()){
			// A system type has the roles of the parties the initiator set for it
			IContractTypeInfoUniquePtr typePtr = m_typeCatalogCompPtr->GetTenantType(initiatorTenantId, draft.GetTypeId());
			if (!typePtr.IsValid() || typePtr->IsArchived()){
				errorMessage = QStringLiteral("The type of the contract is not available to the organization");

				return false;
			}

			contract.SetTypeName(typePtr->GetName());
			contract.SetRoleSlots(typePtr->GetRoleSlots());
		}
	}

	const IContractInfo::Parties previousParties = contract.GetParties();
	IContractInfo::Parties parties;
	for (IContractInfo::Party draftParty : draft.GetParties()){
		if (draftParty.kind == IContractInfo::PK_AUDIENCE){
			// The list of the users is the contract's own: its ID comes from the contract, not from the draft
			draftParty.tenantId = GetAudiencePartyId(contract.GetContractId());
		}

		if (draftParty.tenantId.isEmpty()){
			errorMessage = QStringLiteral("A party needs an organization");

			return false;
		}

		if (FindContractParty(parties, draftParty.tenantId) >= 0){
			errorMessage = QStringLiteral("An organization is a party once");

			return false;
		}

		IContractInfo::Party party;
		const int existingIndex = FindContractParty(previousParties, draftParty.tenantId);
		if (existingIndex >= 0 && previousParties[existingIndex].kind == draftParty.kind){
			party = previousParties[existingIndex];
		}
		else if (draftParty.kind == IContractInfo::PK_GROUP){
			// A group of the initiator agrees by the answers of its users, not by a signature
			QByteArrayList checkedGroupIds;
			if (!CheckOrganizationGroups(initiatorTenantId, {draftParty.tenantId}, checkedGroupIds, errorMessage)){
				return false;
			}

			party.tenantId = draftParty.tenantId;
			party.kind = IContractInfo::PK_GROUP;
			party.channel = IContractInfo::PC_INITIATOR;
			party.state = IContractInfo::PS_SIGNED;
			party.stateChangedAt = now;
		}
		else if (draftParty.kind == IContractInfo::PK_AUDIENCE){
			// The users of the list agree by their answers, like the users of a group
			party.tenantId = draftParty.tenantId;
			party.kind = IContractInfo::PK_AUDIENCE;
			party.channel = IContractInfo::PC_INITIATOR;
			party.state = IContractInfo::PS_SIGNED;
			party.stateChangedAt = now;
		}
		else{
			// A new party: only an organization the initiator knows
			if (!FindChannel(initiatorTenantId, draftParty.tenantId, contract.GetProductId(), party.channel)){
				errorMessage = QStringLiteral("The organization '%1' is not in the address book of the initiator, not a party of a common contract and not open to contracts of unknown organizations")
							.arg(QString::fromUtf8(draftParty.tenantId));

				return false;
			}

			party.tenantId = draftParty.tenantId;
			party.tenantName = FindTenantName(draftParty.tenantId);
			party.state = isSubmitted ? IContractInfo::PS_REVIEWING : IContractInfo::PS_INVITED;
			party.stateChangedAt = now;
		}

		if (party.kind == IContractInfo::PK_GROUP || party.kind == IContractInfo::PK_AUDIENCE){
			party.tenantName = party.kind == IContractInfo::PK_GROUP ? FindGroupName(party.tenantId) : QStringLiteral("Users");
			party.roleId.clear();
			party.roleName.clear();
			parties.append(party);

			continue;
		}

		party.roleId = draftParty.roleId;
		party.roleName.clear();
		if (!party.roleId.isEmpty()){
			party.roleName = FindRoleName(party.roleId, initiatorTenantId, IPartyRoleInfo::RA_PARTY);
			if (party.roleName.isEmpty()){
				errorMessage = QStringLiteral("The role '%1' is not available for a party").arg(QString::fromUtf8(party.roleId));

				return false;
			}
		}

		parties.append(party);
	}

	// The initiator stays a party of its contract
	if (FindContractParty(parties, initiatorTenantId) < 0){
		const int initiatorIndex = FindContractParty(previousParties, initiatorTenantId);
		if (initiatorIndex >= 0){
			parties.prepend(previousParties[initiatorIndex]);
		}
		else{
			IContractInfo::Party initiator;
			initiator.tenantId = initiatorTenantId;
			initiator.tenantName = FindTenantName(initiatorTenantId);
			initiator.channel = IContractInfo::PC_INITIATOR;
			initiator.state = isSubmitted ? IContractInfo::PS_REVIEWING : IContractInfo::PS_INVITED;
			initiator.stateChangedAt = now;
			parties.prepend(initiator);
		}
	}

	contract.SetParties(parties);

	// An internal contract has no roles of the parties: its groups are named by themselves
	const bool isInternal = IsInternalContract(contract);
	contract.SetPersonalAcceptanceRequired(draft.IsPersonalAcceptanceRequired());
	contract.SetTransitionPeriodDays(draft.GetTransitionPeriodDays());
	if (isInternal){
		contract.SetRoleSlots(IContractInfo::RoleSlots());
	}

	IContractInfo::Links links;
	if (isInternal){
		SetInternalLinks(contract);
		links = contract.GetLinks();
	}

	for (IContractInfo::Link link : isInternal ? IContractInfo::Links() : draft.GetLinks()){
		if (link.linkId.isEmpty()){
			link.linkId = CreateId();
		}

		link.roleAName.clear();
		link.roleBName.clear();
		if (!link.roleAId.isEmpty()){
			link.roleAName = FindRoleName(link.roleAId, initiatorTenantId, IPartyRoleInfo::RA_LINK);
			if (link.roleAName.isEmpty()){
				errorMessage = QStringLiteral("The role '%1' is not available for a link").arg(QString::fromUtf8(link.roleAId));

				return false;
			}
		}

		if (!link.roleBId.isEmpty()){
			link.roleBName = FindRoleName(link.roleBId, initiatorTenantId, IPartyRoleInfo::RA_LINK);
			if (link.roleBName.isEmpty()){
				errorMessage = QStringLiteral("The role '%1' is not available for a link").arg(QString::fromUtf8(link.roleBId));

				return false;
			}
		}

		links.append(link);
	}

	if (!isInternal){
		contract.SetLinks(links);
	}

	// The permissions a party gives are its own: they stay while their link does.
	// The template of a role stays while the party is in this role.
	const IContractInfo::Parties draftParties = contract.GetParties();
	IContractInfo::Allocations allocations;
	for (const IContractInfo::Allocation& allocation : contract.GetAllocations()){
		const int linkIndex = FindContractLink(links, allocation.linkId);
		if (linkIndex < 0){
			continue;
		}

		if (!allocation.templateRoleId.isEmpty()
					&& !GetLinkedPartyRoleIds(draftParties, links[linkIndex], allocation.grantorTenantId).contains(allocation.templateRoleId)){
			continue;
		}

		allocations.append(allocation);
	}

	contract.SetAllocations(allocations);

	IContractInfo::References references;
	for (IContractInfo::Reference reference : draft.GetReferences()){
		IContractInfoUniquePtr referencedPtr = ReadContract(reference.contractId);
		if (!referencedPtr.IsValid() || referencedPtr->GetProductId() != contract.GetProductId() || FindContractParty(referencedPtr->GetParties(), initiatorTenantId) < 0 || !referencedPtr->GetSubmittedAt().isValid()){
			errorMessage = QStringLiteral("The referenced contract is not a sent contract of the organization");

			return false;
		}

		reference.contractNumber = referencedPtr->GetNumber();
		reference.contractName = referencedPtr->GetName();
		references.append(reference);
	}

	contract.SetReferences(references);

	return CheckStructure(contract, errorMessage);
}


bool CContractManagerComp::CheckStructure(const IContractInfo& contract, QString& errorMessage) const
{
	if (contract.GetTermDays() < 0 || contract.GetRenewalPeriodDays() < 0 || contract.GetRenewalNoticeDays() < 0 || contract.GetTerminationNoticeDays() < 0){
		errorMessage = QStringLiteral("The periods of a contract cannot be negative");

		return false;
	}

	if (contract.GetValidUntil().isValid() && contract.GetEffectiveFrom().isValid() && contract.GetValidUntil() <= contract.GetEffectiveFrom()){
		errorMessage = QStringLiteral("The last day of the contract must be after the day it comes into force");

		return false;
	}

	// The renewal of a shorter period could never be stopped in time
	if (contract.IsAutoRenew() && contract.GetRenewalPeriodDays() > 0 && contract.GetRenewalNoticeDays() >= contract.GetRenewalPeriodDays()){
		errorMessage = QStringLiteral("The renewal must be stopped fewer days before the end than the contract is renewed for (%1 days)").arg(contract.GetRenewalPeriodDays());

		return false;
	}

	if (contract.GetTransitionPeriodDays() < 0){
		errorMessage = QStringLiteral("The periods of a contract cannot be negative");

		return false;
	}

	if (IsInternalContract(contract) && !CheckInternalParties(contract, errorMessage)){
		return false;
	}

	const IContractInfo::Parties parties = contract.GetParties();
	const IContractInfo::Links links = contract.GetLinks();
	QSet<QByteArray> linkIds;
	for (int i = 0; i < links.size(); ++i){
		const IContractInfo::Link& link = links[i];
		if (linkIds.contains(link.linkId)){
			errorMessage = QStringLiteral("A link has a unique id");

			return false;
		}

		linkIds.insert(link.linkId);

		if (link.tenantAId == link.tenantBId || FindContractParty(parties, link.tenantAId) < 0 || FindContractParty(parties, link.tenantBId) < 0){
			errorMessage = QStringLiteral("A link connects two parties of the contract");

			return false;
		}

		for (int j = 0; j < i; ++j){
			if (links[j].Connects(link.tenantAId, link.tenantBId)){
				errorMessage = QStringLiteral("The two parties are linked already");

				return false;
			}
		}

		if (link.validFrom.isValid() && link.validUntil.isValid() && link.validUntil <= link.validFrom){
			errorMessage = QStringLiteral("The end of a link must be after its start");

			return false;
		}
	}

	QSet<QByteArray> referencedIds;
	int frameworkCount = 0;
	for (const IContractInfo::Reference& reference : contract.GetReferences()){
		if (reference.contractId == contract.GetContractId() || referencedIds.contains(reference.contractId)){
			errorMessage = QStringLiteral("The contract refers to this contract already");

			return false;
		}

		referencedIds.insert(reference.contractId);
		if (reference.type == IContractInfo::RT_FRAMEWORK){
			++frameworkCount;
		}
	}

	if (frameworkCount > 1){
		errorMessage = QStringLiteral("The contract has a framework contract already, it can have only one");

		return false;
	}

	return true;
}


bool CContractManagerComp::CheckSendable(const IContractInfo& contract, QString& errorMessage) const
{
	if (contract.GetName().isEmpty()){
		errorMessage = QStringLiteral("Enter the name of the contract");

		return false;
	}

	// Only a renewed contract goes on after its first end
	QDateTime firstEnd = contract.GetValidUntil();
	if (!firstEnd.isValid() && contract.GetEffectiveFrom().isValid() && contract.GetTermDays() > 0){
		firstEnd = contract.GetEffectiveFrom().addDays(contract.GetTermDays());
	}

	if (!contract.IsAutoRenew() && firstEnd.isValid() && firstEnd <= QDateTime::currentDateTimeUtc()){
		errorMessage = QStringLiteral("The last day of the contract has passed. The organization that offers the contract must choose a later one");

		return false;
	}

	const IContractInfo::Parties parties = contract.GetParties();
	if (parties.size() < 2){
		errorMessage = QStringLiteral("Add at least one more party");

		return false;
	}

	if (IsInternalContract(contract)){
		// The groups are still groups of the organization, the organization is still active
		QByteArrayList checkedGroupIds;
		if (!CheckInternalParties(contract, errorMessage)
					|| !CheckOrganizationGroups(contract.GetInitiatorTenantId(), GetContractPartyGroupIds(contract), checkedGroupIds, errorMessage)){
			return false;
		}

		ITenantInfoUniquePtr tenantPtr = m_tenantManagerCompPtr->GetTenant(contract.GetInitiatorTenantId());
		if (!tenantPtr.IsValid() || !tenantPtr->IsActive()){
			errorMessage = QStringLiteral("The party '%1' is not an active organization").arg(FindTenantName(contract.GetInitiatorTenantId()));

			return false;
		}

		if (contract.IsAutoRenew() && (contract.GetRenewalPeriodDays() <= 0 || (contract.GetTermDays() <= 0 && !contract.GetValidUntil().isValid()))){
			errorMessage = QStringLiteral("A contract that is renewed automatically needs an end and a renewal period");

			return false;
		}

		return CheckReferences(contract, errorMessage);
	}

	const IContractInfo::Links links = contract.GetLinks();
	for (const IContractInfo::Party& party : parties){
		if (party.roleId.isEmpty()){
			errorMessage = QStringLiteral("Choose a role for every party");

			return false;
		}

		bool isLinked = false;
		for (const IContractInfo::Link& link : links){
			isLinked = isLinked || link.tenantAId == party.tenantId || link.tenantBId == party.tenantId;
		}

		if (!isLinked){
			errorMessage = QStringLiteral("The party '%1' has no link to another party").arg(party.tenantName);

			return false;
		}

		ITenantInfoUniquePtr tenantPtr = m_tenantManagerCompPtr->GetTenant(party.tenantId);
		if (!tenantPtr.IsValid() || !tenantPtr->IsActive()){
			errorMessage = QStringLiteral("The party '%1' is not an active organization").arg(party.tenantName);

			return false;
		}
	}

	for (const IContractInfo::RoleSlot& slot : contract.GetRoleSlots()){
		int count = 0;
		for (const IContractInfo::Party& party : parties){
			if (party.roleId == slot.roleId){
				++count;
			}
		}

		if (count < slot.minCount || (slot.maxCount > 0 && count > slot.maxCount)){
			IPartyRoleInfoUniquePtr rolePtr = m_roleCatalogCompPtr->GetRole(slot.roleId);
			const QString roleName = rolePtr.IsValid() ? rolePtr->GetName() : QString::fromUtf8(slot.roleId);
			const QString countText = slot.maxCount <= 0
						? QStringLiteral("at least %1").arg(slot.minCount)
						: (slot.minCount == slot.maxCount
							? QString::number(slot.minCount)
							: QStringLiteral("%1 to %2").arg(QString::number(slot.minCount), QString::number(slot.maxCount)));
			errorMessage = QStringLiteral("The type of the contract needs %1 parties of the role '%2', the contract has %3").arg(countText, roleName, QString::number(count));

			return false;
		}
	}

	if (contract.IsAutoRenew() && (contract.GetRenewalPeriodDays() <= 0 || (contract.GetTermDays() <= 0 && !contract.GetValidUntil().isValid()))){
		errorMessage = QStringLiteral("A contract that is renewed automatically needs an end and a renewal period");

		return false;
	}

	return CheckReferences(contract, errorMessage);
}


bool CContractManagerComp::CheckReferences(const IContractInfo& contract, QString& errorMessage) const
{
	const QDateTime now = QDateTime::currentDateTimeUtc();
	const IContractInfo::Parties parties = contract.GetParties();

	for (const IContractInfo::Reference& reference : contract.GetReferences()){
		IContractInfoUniquePtr referencedPtr = ReadContract(reference.contractId);
		if (!referencedPtr.IsValid() || referencedPtr->GetProductId() != contract.GetProductId()){
			errorMessage = QStringLiteral("The referenced contract could not be read");

			return false;
		}

		if (reference.type != IContractInfo::RT_RELATED && IsInternalContract(*referencedPtr) != IsInternalContract(contract)){
			errorMessage = QStringLiteral("An internal contract replaces and follows internal contracts only, a contract of organizations the ones of organizations");

			return false;
		}

		const ContractState referencedState = ComputeContractState(*referencedPtr, now).state;
		if (reference.type == IContractInfo::RT_SUPERSEDES){
			if (!IsConcludedState(referencedState) || !referencedPtr->GetSupersededBy().isEmpty()){
				errorMessage = QStringLiteral("The contract \"%1\" cannot be replaced: it is not in force or was replaced already").arg(referencedPtr->GetName());

				return false;
			}

			// The replacement ends the old contract for all its parties: each of them agrees to it by being a party
			for (const IContractInfo::Party& party : referencedPtr->GetParties()){
				if (IsPartyBoundAt(*referencedPtr, party, now) && FindContractParty(parties, party.tenantId) < 0){
					errorMessage = QStringLiteral("\"%1\" is a party of the replaced contract and must be a party of the new one as well").arg(party.tenantName);

					return false;
				}
			}
		}
		else if (reference.type == IContractInfo::RT_FRAMEWORK){
			if (!IsConcludedState(referencedState)){
				errorMessage = QStringLiteral("The framework contract \"%1\" is not in force").arg(referencedPtr->GetName());

				return false;
			}

			const IContractInfo::Parties frameworkParties = referencedPtr->GetParties();
			for (const IContractInfo::Party& party : parties){
				if (FindContractParty(frameworkParties, party.tenantId) < 0){
					errorMessage = QStringLiteral("\"%1\" is not a party of the framework contract. Remove the party or the reference to the framework contract").arg(party.tenantName);

					return false;
				}
			}

			// A renewed framework has no end yet: the contracts under it end with it once it has one
			const QDateTime frameworkEnd = IsContractRenewing(*referencedPtr) ? QDateTime() : GetContractPeriodEnd(*referencedPtr, now);
			if (frameworkEnd.isValid()){
				QDateTime plannedEnd = contract.GetValidUntil();
				if (!plannedEnd.isValid() && contract.GetTermDays() > 0){
					QDateTime plannedStart = contract.GetEffectiveFrom();
					if (!plannedStart.isValid()){
						plannedStart = contract.GetSubmittedAt().isValid() ? contract.GetSubmittedAt() : now;
					}

					plannedEnd = plannedStart.addDays(contract.GetTermDays());
				}

				if (!plannedEnd.isValid() || plannedEnd.date() > frameworkEnd.date()){
					errorMessage = QStringLiteral("The contract must not end later than its framework contract \"%1\" (%2)").arg(referencedPtr->GetName(), FormatDate(frameworkEnd));

					return false;
				}
			}
		}
	}

	// No contract references itself through others
	QList<QByteArray> pendingIds;
	for (const IContractInfo::Reference& reference : contract.GetReferences()){
		pendingIds.append(reference.contractId);
	}

	QSet<QByteArray> visitedIds;
	while (!pendingIds.isEmpty()){
		const QByteArray contractId = pendingIds.takeFirst();
		if (contractId == contract.GetContractId()){
			errorMessage = QStringLiteral("The contracts refer to each other in a circle. Remove one of the references");

			return false;
		}

		if (visitedIds.contains(contractId)){
			continue;
		}

		visitedIds.insert(contractId);

		IContractInfoUniquePtr referencedPtr = ReadContract(contractId);
		if (!referencedPtr.IsValid()){
			errorMessage = QStringLiteral("A referenced contract could not be read");

			return false;
		}

		for (const IContractInfo::Reference& reference : referencedPtr->GetReferences()){
			pendingIds.append(reference.contractId);
		}
	}

	return true;
}


IContractInfoUniquePtr CContractManagerComp::ReadAudienceContract(const ContractActor& actor, const QByteArray& contractId, QString& errorMessage) const
{
	IContractInfoUniquePtr contractPtr = ReadContract(contractId);
	if (!contractPtr.IsValid() || actor.productId.isEmpty() || contractPtr->GetProductId() != actor.productId){
		errorMessage = QStringLiteral("The contract could not be read");

		return nullptr;
	}

	if (actor.tenantId.isEmpty() || actor.tenantId != contractPtr->GetInitiatorTenantId()){
		errorMessage = QStringLiteral("The organization that made the contract chooses its users");

		return nullptr;
	}

	if (FindAudienceParty(*contractPtr) < 0){
		errorMessage = QStringLiteral("The contract has no list of users");

		return nullptr;
	}

	const ContractState state = ComputeContractState(*contractPtr, QDateTime::currentDateTimeUtc()).state;
	if (state != CS_DRAFT && state != CS_NEGOTIATION && state != CS_SIGNING && state != CS_SIGNED && state != CS_ACTIVE){
		errorMessage = QStringLiteral("The contract is over: its users no longer change");

		return nullptr;
	}

	return contractPtr;
}


bool CContractManagerComp::CheckInternalParties(const IContractInfo& contract, QString& errorMessage) const
{
	for (const IContractInfo::Party& party : contract.GetParties()){
		const bool isInitiator = party.tenantId == contract.GetInitiatorTenantId();
		if (isInitiator != (party.kind == IContractInfo::PK_ORGANIZATION)){
			errorMessage = QStringLiteral("An internal contract has the organization and groups of it as its parties");

			return false;
		}
	}

	return true;
}


bool CContractManagerComp::ReadMemberScope(
			const IContractInfo& contract,
			const QDateTime& time,
			QByteArrayList& boundGroupIds,
			QHash<QByteArray, QByteArrayList>& parentGroups,
			ContractGroupMemberScope& scope) const
{
	boundGroupIds.clear();
	parentGroups.clear();
	scope = ContractGroupMemberScope();
	scope.contractId = contract.GetContractId();
	scope.tenantId = contract.GetInitiatorTenantId();

	for (const IContractInfo::Party& party : contract.GetParties()){
		if (party.kind == IContractInfo::PK_GROUP && IsPartyBoundAt(contract, party, time)){
			boundGroupIds.append(party.tenantId);
		}
	}

	if (boundGroupIds.isEmpty()){
		return true;
	}

	// The groups of the organization below the bound ones: their users are in the bound groups too
	bool isRead = true;
	for (const QByteArray& groupId : m_bindingManagerCompPtr->GetEntityIds(contract.GetInitiatorTenantId(), s_groupEntityType)){
		imtbase::IObjectCollection::DataPtr groupDataPtr;
		const IUserGroupInfo* groupInfoPtr = m_groupCollectionCompPtr->GetObjectData(groupId, groupDataPtr)
					? dynamic_cast<const IUserGroupInfo*>(groupDataPtr.GetPtr())
					: nullptr;
		if (groupInfoPtr == nullptr){
			isRead = false;

			continue;
		}

		parentGroups.insert(groupId, groupInfoPtr->GetParentGroups());
	}

	QSet<QByteArray> memberGroupIds(boundGroupIds.cbegin(), boundGroupIds.cend());
	for (bool isGrown = true; isGrown;){
		isGrown = false;
		for (auto groupIter = parentGroups.cbegin(); groupIter != parentGroups.cend(); ++groupIter){
			if (memberGroupIds.contains(groupIter.key())){
				continue;
			}

			for (const QByteArray& parentGroupId : groupIter.value()){
				if (memberGroupIds.contains(parentGroupId)){
					memberGroupIds.insert(groupIter.key());
					isGrown = true;

					break;
				}
			}
		}
	}

	scope.groupIds = QByteArrayList(memberGroupIds.cbegin(), memberGroupIds.cend());
	std::sort(scope.groupIds.begin(), scope.groupIds.end());

	return isRead;
}


QByteArrayList CContractManagerComp::GetBoundGroupsOf(
			const QByteArrayList& directGroupIds,
			const QByteArrayList& boundGroupIds,
			const QHash<QByteArray, QByteArrayList>& parentGroups)
{
	// The groups of the user and the ones above them, as far as the groups of the organization reach
	QSet<QByteArray> userGroupIds;
	QByteArrayList pendingGroupIds = directGroupIds;
	while (!pendingGroupIds.isEmpty()){
		const QByteArray groupId = pendingGroupIds.takeLast();
		if (groupId.isEmpty() || userGroupIds.contains(groupId)){
			continue;
		}

		userGroupIds.insert(groupId);
		pendingGroupIds.append(parentGroups.value(groupId));
	}

	QByteArrayList retVal;
	for (const QByteArray& groupId : boundGroupIds){
		if (userGroupIds.contains(groupId)){
			retVal.append(groupId);
		}
	}

	return retVal;
}


bool CContractManagerComp::ReadContractMembers(const IContractInfo& contract, const QDateTime& time, ContractMembers& members) const
{
	members.clear();
	if (!IsInternalContract(contract)){
		return true;
	}

	QByteArrayList boundGroupIds;
	QHash<QByteArray, QByteArrayList> parentGroupsCache;
	ContractGroupMemberScope scope;
	const bool isRead = ReadMemberScope(contract, time, boundGroupIds, parentGroupsCache, scope);
	if (boundGroupIds.isEmpty()){
		return isRead;
	}

	// The users of the groups, their names and groups in one query, however many there are
	ContractGroupMemberEntries entries;
	if (!m_groupMembersCompPtr->GetMembers(scope, entries)){
		return false;
	}

	for (const ContractGroupMemberEntry& entry : std::as_const(entries)){
		ContractMember member;
		member.groupIds = GetBoundGroupsOf(entry.groupIds, boundGroupIds, parentGroupsCache);
		if (!member.groupIds.isEmpty()){
			member.userId = entry.userId;
			member.userName = entry.userName;
			members.append(member);
		}
	}

	return isRead;
}


bool CContractManagerComp::OfferTerms(const IContractInfo& contract, bool pendingOnly, ChangeRecord& record) const
{
	if (!IsInternalContract(contract)){
		return true;
	}

	// The users of the list can need the acceptance by their entries, the users of the groups not.
	// A reminder or a new member of a group asks again, the users bound without an answer were told at the conclusion
	if (!contract.IsPersonalAcceptanceRequired()){
		return OfferAudienceTerms(contract, true, !pendingOnly, record);
	}

	QStringList userIds;
	if (!ReadOfferedMemberIds(contract, pendingOnly, userIds)){
		SendWarningMessage(0, QStringLiteral("The users of the groups of the contract '%1' could not be read completely; no partial offer is sent").arg(QString::fromUtf8(contract.GetContractId())), "CContractManagerComp");

		return false;
	}

	if (!userIds.isEmpty()){
		QVariantMap offered = CreateTenantEvent(TenantEvent::s_contractTermsOffered, contract, QByteArray(), {contract.GetInitiatorTenantId()});
		offered.insert(TenantEvent::s_userIds, userIds);
		record.events.append(offered);
	}

	return OfferAudienceTerms(contract, true, !pendingOnly, record);
}


bool CContractManagerComp::ReadOfferedMemberIds(const IContractInfo& contract, bool pendingOnly, QStringList& userIds) const
{
	userIds.clear();

	// The ones who did not answer, a portion at a time from the database, however many users the groups have
	if (pendingOnly){
		QByteArrayList boundGroupIds;
		QHash<QByteArray, QByteArrayList> parentGroups;
		ContractGroupMemberScope scope;
		if (!ReadMemberScope(contract, QDateTime::currentDateTimeUtc(), boundGroupIds, parentGroups, scope)){
			return false;
		}

		if (boundGroupIds.isEmpty()){
			return true;
		}

		QByteArrayList portion;
		do{
			const QByteArray afterUserId = portion.isEmpty() ? QByteArray() : portion.constLast();
			if (!m_groupMembersCompPtr->GetUnansweredMemberIds(scope, afterUserId, s_offeredMemberPortionSize, portion)){
				userIds.clear();

				return false;
			}

			for (const QByteArray& userId : std::as_const(portion)){
				userIds.append(QString::fromUtf8(userId));
			}
		} while (portion.size() == s_offeredMemberPortionSize);

		return true;
	}

	ContractMembers members;
	if (!ReadContractMembers(contract, QDateTime::currentDateTimeUtc(), members)){
		return false;
	}

	for (const ContractMember& member : std::as_const(members)){
		userIds.append(QString::fromUtf8(member.userId));
	}

	return true;
}


void CContractManagerComp::ForgetAudienceAnswers(const IContractInfo& contract, const QByteArrayList& userIds)
{
	const QByteArray contractId = contract.GetContractId();
	QSet<QByteArray> groupIds;
	for (const IContractInfo::Party& party : contract.GetParties()){
		if (party.kind == IContractInfo::PK_GROUP){
			groupIds.insert(party.tenantId);
		}
	}

	imtbase::ICollectionInfo::Ids answerIds;
	for (const QByteArray& userId : userIds){
		const QByteArray key = GetPrivateInfoKey(contractId, userId);
		imtbase::IObjectCollection::DataPtr answerPtr;
		if (answerIds.contains(key) || !m_acceptanceCollectionCompPtr->GetObjectData(key, answerPtr)){
			continue;
		}

		// A user whose groups are unknown keeps the answer: it may be the one of a group
		if (!groupIds.isEmpty()){
			QSet<QByteArray> userGroupIds;
			if (!ReadUserGroupIds(*m_userCollectionCompPtr, *m_groupCollectionCompPtr, userId, userGroupIds) || userGroupIds.intersects(groupIds)){
				continue;
			}
		}

		answerIds.append(key);
	}

	if (answerIds.isEmpty()){
		return;
	}

	istd::CChangeNotifier changeNotifier(this);

	if (!m_acceptanceCollectionCompPtr->RemoveElements(answerIds)){
		SendWarningMessage(0, QStringLiteral("The answers of the users taken out of the contract '%1' could not be removed").arg(QString::fromUtf8(contractId)), "CContractManagerComp");
	}

	QMutexLocker cacheLocker(&m_cacheMutex);
	++m_cacheGeneration;
	for (const QByteArray& key : std::as_const(answerIds)){
		m_acceptanceCache.remove(key);
	}
}


bool CContractManagerComp::OfferAudienceTerms(const IContractInfo& contract, bool isOffered, bool isIncluded, ChangeRecord& record) const
{
	const int audienceIndex = FindAudienceParty(contract);
	if (audienceIndex < 0 || !IsPartyBoundAt(contract, contract.GetParties()[audienceIndex], QDateTime::currentDateTimeUtc())){
		return true;
	}

	// The list can have tens of thousands of users: a page of them for each event, the answered ones left out by the database.
	// The users who must answer are offered the terms, the others are told the contract binds them
	constexpr int s_offerPageSize = IContractAudience::s_maxListedUsers;
	for (const bool isAsked : {true, false}){
		if (isAsked ? !isOffered : !isIncluded){
			continue;
		}

		QByteArray afterUserId;
		for (;;){
			QByteArrayList pageIds;
			if (!m_contractAudienceCompPtr->GetUnansweredUserIds(contract.GetContractId(), contract.IsPersonalAcceptanceRequired(), isAsked, afterUserId, s_offerPageSize, pageIds)){
				SendWarningMessage(0, QStringLiteral("The users of the list of the contract '%1' could not be read completely; no partial offer is sent").arg(QString::fromUtf8(contract.GetContractId())), "CContractManagerComp");

				return false;
			}

			if (pageIds.isEmpty()){
				break;
			}

			QStringList userIds;
			for (const QByteArray& userId : std::as_const(pageIds)){
				userIds.append(QString::fromUtf8(userId));
			}

			QVariantMap offered = CreateTenantEvent(isAsked ? TenantEvent::s_contractTermsOffered : TenantEvent::s_contractAudienceIncluded, contract, QByteArray(), {contract.GetInitiatorTenantId()});
			offered.insert(TenantEvent::s_userIds, userIds);
			record.events.append(offered);

			if (pageIds.size() < s_offerPageSize){
				break;
			}

			afterUserId = pageIds.last();
		}
	}

	return true;
}


void CContractManagerComp::SetInternalLinks(IContractInfo& contract) const
{
	const QByteArray initiatorTenantId = contract.GetInitiatorTenantId();
	const IContractInfo::Links previousLinks = contract.GetLinks();
	IContractInfo::Links links;
	for (const QByteArray& groupId : GetContractPeoplePartyIds(contract)){
		const int linkIndex = FindContractLinkOfPair(previousLinks, initiatorTenantId, groupId);
		if (linkIndex >= 0){
			links.append(previousLinks[linkIndex]);

			continue;
		}

		// Inside the organization: no messages or shares as between organizations
		IContractInfo::Link link;
		link.linkId = CreateId();
		link.tenantAId = initiatorTenantId;
		link.tenantBId = groupId;
		link.isMessagingAllowed = false;
		link.isSharingAllowed = false;
		links.append(link);
	}

	contract.SetLinks(links);
}


bool CContractManagerComp::ReadAllocationScope(const QByteArray& productId, const QByteArray& grantorTenantId, AllocationScope& scope, QString& errorMessage) const
{
	scope = AllocationScope();
	if (m_permissionTreeCompPtr.IsValid() && m_permissionTreeCompPtr->GetProductId() == productId){
		const QByteArrayList permissions = imtlic::CollectProductPermissions(*m_permissionTreeCompPtr);
		scope.productPermissions = QSet<QByteArray>(permissions.begin(), permissions.end());
	}
	else{
		bool isTreeRead = false;
		imtbase::IObjectCollection::DataPtr snapshotData;
		const CProductPermissionSnapshot* snapshotPtr = m_snapshotCollectionCompPtr.IsValid()
					? GetProductPermissionSnapshot(*m_snapshotCollectionCompPtr, productId, snapshotData, &isTreeRead) : nullptr;
		if (isTreeRead && snapshotPtr == nullptr){
			errorMessage = QString::fromUtf8(QT_TRANSLATE_NOOP(
						"CContractManagerComp",
						"The product has not given its permissions to the authorization server yet. Enable the server tokens in the settings of the authorization server and authorize the server of the product there"));

			return false;
		}

		const QJsonDocument tree = snapshotPtr != nullptr ? QJsonDocument::fromJson(snapshotPtr->GetTree()) : QJsonDocument();
		if (!isTreeRead || !tree.isObject()){
			errorMessage = QString::fromUtf8(QT_TRANSLATE_NOOP("CContractManagerComp", "The permissions of the product could not be read"));

			return false;
		}

		for (const QJsonValue& group : tree.object().value(QStringLiteral("groups")).toArray()){
			for (const QJsonValue& entry : group.toObject().value(QStringLiteral("entries")).toArray()){
				scope.productPermissions.insert(entry.toObject().value(QStringLiteral("permissionId")).toString().toUtf8());
			}
		}
	}

	for (const QByteArray& permissionId : m_tenantManagerCompPtr->GetTenantPermissions(grantorTenantId)){
		scope.grantorPermissions.insert(permissionId.trimmed());
	}

	return true;
}


bool CContractManagerComp::CheckAllocationScope(const IContractInfo& contract, const IContractInfo::Allocation& allocation, const AllocationScope& scope, QString& errorMessage) const
{
	for (const QByteArray& permissionId : allocation.permissionIds){
		if (!scope.productPermissions.contains(permissionId)){
			errorMessage = QStringLiteral("The permission is not part of the contract product");
			return false;
		}
	}

	for (const QByteArray& permissionId : allocation.permissionIds){
		if (!scope.grantorPermissions.contains(permissionId)){
			errorMessage = QStringLiteral("The permission '%1' is not available to your organization").arg(QString::fromUtf8(permissionId));

			return false;
		}
	}

	// A contract under a framework gives no more than the framework does between the same parties
	for (const IContractInfo::Reference& reference : contract.GetReferences()){
		if (reference.type != IContractInfo::RT_FRAMEWORK){
			continue;
		}

		IContractInfoUniquePtr frameworkPtr = ReadContract(reference.contractId);
		if (!frameworkPtr.IsValid()){
			errorMessage = QStringLiteral("The framework contract could not be read");

			return false;
		}

		QSet<QByteArray> frameworkPermissions;
		for (const IContractInfo::Allocation& frameworkAllocation : frameworkPtr->GetAllocations()){
			if (frameworkAllocation.grantorTenantId == allocation.grantorTenantId
						&& frameworkAllocation.granteeTenantId == allocation.granteeTenantId
						&& frameworkPtr->GetProductId() == contract.GetProductId()){
				for (const QByteArray& permissionId : frameworkAllocation.permissionIds){
					frameworkPermissions.insert(permissionId);
				}
			}
		}

		for (const QByteArray& permissionId : allocation.permissionIds){
			if (!frameworkPermissions.contains(permissionId)){
				errorMessage = QStringLiteral("The permission '%1' is not given by the framework contract").arg(QString::fromUtf8(permissionId));

				return false;
			}
		}
	}

	return true;
}


bool CContractManagerComp::CanPartyChangeAllocations(const IContractInfo& contract, const QByteArray& tenantId, QString& errorMessage) const
{
	const QDateTime now = QDateTime::currentDateTimeUtc();
	if (CanPartyGiveAllocations(contract, tenantId, now)){
		return true;
	}

	const ContractState state = ComputeContractState(contract, now).state;
	if (state == CS_CANCELLED || state == CS_EXPIRED || state == CS_TERMINATED || state == CS_SUPERSEDED){
		errorMessage = QStringLiteral("The contract has ended: its permissions can no longer be changed");

		return false;
	}

	errorMessage = QStringLiteral("Your organization has declined or left the contract and can no longer give permissions");

	return false;
}


bool CContractManagerComp::ReadTemplatePermissions(
			const QByteArray& roleId,
			const QByteArray& tenantId,
			const QByteArray& productId,
			QByteArrayList& permissionIds,
			QString& errorMessage) const
{
	// A role of the organization or a system role with the template of the organization
	IPartyRoleInfoUniquePtr rolePtr = m_roleCatalogCompPtr->GetTenantRole(tenantId, roleId);
	if (!rolePtr.IsValid()){
		errorMessage = QStringLiteral("Your organization gives the template of one of its own roles or of a system role");

		return false;
	}

	if (rolePtr->GetTemplateProductId() != productId){
		errorMessage = QStringLiteral("The role has no template of permissions for the product of the contract");

		return false;
	}

	permissionIds.clear();
	const QByteArrayList grantedRoleIds = rolePtr->GetGrantedRoleIds();
	if (grantedRoleIds.isEmpty()){
		return true;
	}

	QList<OrganizationRole> organizationRoles;
	// A role removed or moved to another product gives nothing any more: it is not read back
	if (!ReadOrganizationRoles(tenantId, productId, organizationRoles, errorMessage, &grantedRoleIds)){
		return false;
	}

	for (const OrganizationRole& organizationRole : std::as_const(organizationRoles)){
		permissionIds += organizationRole.permissionIds;
	}

	std::sort(permissionIds.begin(), permissionIds.end());
	permissionIds.erase(std::unique(permissionIds.begin(), permissionIds.end()), permissionIds.end());

	return true;
}


QByteArrayList CContractManagerComp::FilterToScope(const QByteArrayList& permissionIds, const AllocationScope& scope)
{
	QByteArrayList retVal;
	for (const QByteArray& permissionId : permissionIds){
		if (scope.productPermissions.contains(permissionId) && scope.grantorPermissions.contains(permissionId)){
			retVal.append(permissionId);
		}
	}

	return retVal;
}


bool CContractManagerComp::PrepareAllocation(const ContractActor& actor, const IContractInfo::Allocation& allocation, IContractInfo::Allocation& prepared, QString& errorMessage) const
{
	prepared = allocation;
	prepared.allocationId.clear();
	prepared.linkId.clear();
	prepared.grantorTenantId = actor.tenantId;
	if (!prepared.templateRoleId.isEmpty()){
		if (!ReadTemplatePermissions(prepared.templateRoleId, actor.tenantId, actor.productId, prepared.permissionIds, errorMessage)){
			return false;
		}
	}
	else{
		prepared.permissionIds.removeAll(QByteArray());
		std::sort(prepared.permissionIds.begin(), prepared.permissionIds.end());
		prepared.permissionIds.erase(std::unique(prepared.permissionIds.begin(), prepared.permissionIds.end()), prepared.permissionIds.end());
	}

	if (prepared.permissionIds.isEmpty()){
		errorMessage = prepared.templateRoleId.isEmpty()
					? QStringLiteral("Choose the permissions to give")
					: QStringLiteral("The template of the role has no permissions");

		return false;
	}

	if (prepared.validFrom.isValid() && prepared.validUntil.isValid() && prepared.validUntil <= prepared.validFrom){
		errorMessage = QStringLiteral("The permissions must end after they start");

		return false;
	}

	return true;
}


bool CContractManagerComp::AddAllocation(
			const ContractActor& actor,
			IContractInfo& contract,
			ChangeRecord& record,
			const IContractInfo::Allocation& allocation,
			const AllocationScope& scope,
			QByteArray& allocationId,
			QString& errorMessage,
			bool* isUnchangedPtr) const
{
	if (isUnchangedPtr != nullptr){
		*isUnchangedPtr = false;
	}

	if (!CanPartyChangeAllocations(contract, actor.tenantId, errorMessage)){
		return false;
	}

	const IContractInfo::Links links = contract.GetLinks();
	const int linkIndex = FindContractLinkOfPair(links, actor.tenantId, allocation.granteeTenantId);
	if (linkIndex < 0 || allocation.granteeTenantId == actor.tenantId){
		errorMessage = QStringLiteral("Your organization gives permissions to a party it is linked with (page Links)");

		return false;
	}

	IContractInfo::Allocations allocations = contract.GetAllocations();
	if (!allocation.templateRoleId.isEmpty()){
		if (!GetLinkedPartyRoleIds(contract.GetParties(), links[linkIndex], actor.tenantId).contains(allocation.templateRoleId)){
			errorMessage = QStringLiteral("The template of a role is given to a party in this role");

			return false;
		}

		const int givenIndex = FindTemplateAllocation(allocations, actor.tenantId, allocation.granteeTenantId, allocation.templateRoleId);
		if (givenIndex >= 0){
			allocationId = allocations[givenIndex].allocationId;
			if (isUnchangedPtr != nullptr){
				*isUnchangedPtr = true;
			}

			return true;
		}
	}

	IContractInfo::Allocation newAllocation = allocation;
	newAllocation.allocationId = CreateId();
	newAllocation.linkId = links[linkIndex].linkId;

	// The roles of a template may hold permissions the organization does not give in a contract: they stay out
	if (!newAllocation.templateRoleId.isEmpty()){
		newAllocation.permissionIds = FilterToScope(newAllocation.permissionIds, scope);
		if (newAllocation.permissionIds.isEmpty()){
			errorMessage = QStringLiteral("The roles of the template give nothing your organization may give in this contract");

			return false;
		}
	}

	if (!CheckAllocationScope(contract, newAllocation, scope, errorMessage)){
		return false;
	}

	allocations.append(newAllocation);
	contract.SetAllocations(allocations);
	allocationId = newAllocation.allocationId;

	JournalEntry entry = CreateEntry(actor, IContractEventInfo::ET_PERMISSIONS_GIVEN, FindPartyName(contract, newAllocation.granteeTenantId));
	entry.subjectId = newAllocation.allocationId;
	record.journal.append(entry);
	if (contract.GetSignedAt().isValid() && GetContractPartyTenantIds(contract).contains(newAllocation.granteeTenantId)){
		record.events.append(CreateTenantEvent(TenantEvent::s_contractPermissionsReceived, contract, actor.tenantId, {newAllocation.granteeTenantId}));
	}

	return true;
}


void CContractManagerComp::GiveAutomaticTemplates(const ContractActor& actor, IContractInfo& contract, ChangeRecord& record) const
{
	const IContractInfo::Parties parties = contract.GetParties();
	AllocationScope scope;
	bool isScopeRead = false;
	for (const IContractInfo::Link& link : contract.GetLinks()){
		const bool isA = link.tenantAId == actor.tenantId;
		if (!isA && link.tenantBId != actor.tenantId){
			continue;
		}

		const QByteArray granteeTenantId = isA ? link.tenantBId : link.tenantAId;
		const QByteArrayList roleIds = GetLinkedPartyRoleIds(parties, link, actor.tenantId);
		for (const QByteArray& roleId : roleIds){
			IPartyRoleInfoUniquePtr rolePtr = m_roleCatalogCompPtr->GetTenantRole(actor.tenantId, roleId);
			if (!rolePtr.IsValid() || !rolePtr->IsTemplateAutoGiven() || rolePtr->IsArchived()){
				continue;
			}

			IContractInfo::Allocation allocation;
			allocation.granteeTenantId = granteeTenantId;
			allocation.templateRoleId = roleId;

			IContractInfo::Allocation prepared;
			QString error;
			if (!PrepareAllocation(actor, allocation, prepared, error)){
				continue;
			}

			if (!isScopeRead){
				if (!ReadAllocationScope(contract.GetProductId(), actor.tenantId, scope, error)){
					SendWarningMessage(0, QStringLiteral("The templates of the roles could not be given in the contract '%1': %2").arg(QString::fromUtf8(contract.GetContractId()), error), "CContractManagerComp");

					return;
				}

				isScopeRead = true;
			}

			QByteArray allocationId;
			if (!AddAllocation(actor, contract, record, prepared, scope, allocationId, error)){
				SendWarningMessage(0, QStringLiteral("The template of the role '%1' could not be given in the contract '%2': %3")
							.arg(QString::fromUtf8(roleId), QString::fromUtf8(contract.GetContractId()), error), "CContractManagerComp");
			}
		}
	}
}


void CContractManagerComp::RestartReview(IContractInfo& contract) const
{
	contract.SetRevision(contract.GetRevision() + 1);

	if (!contract.GetSubmittedAt().isValid()){
		return;
	}

	const QDateTime now = QDateTime::currentDateTimeUtc();
	IContractInfo::Parties parties = contract.GetParties();
	for (IContractInfo::Party& party : parties){
		if (party.kind == IContractInfo::PK_GROUP || party.kind == IContractInfo::PK_AUDIENCE){
			continue;
		}

		// A refusal stays until the initiator removes the party
		if (party.state != IContractInfo::PS_DECLINED){
			party.state = IContractInfo::PS_REVIEWING;
			party.stateComment.clear();
			party.stateChangedAt = now;
		}

		party.signatures.clear();
	}

	contract.SetParties(parties);
}


bool CContractManagerComp::Conclude(IContractInfo& contract, ChangeRecord& record, QString& errorMessage)
{
	if (!CheckSendable(contract, errorMessage)){
		return false;
	}

	contract.SetSignedAt(QDateTime::currentDateTimeUtc());
	if (!ApplyFrameworkEnd(contract, errorMessage)){
		return false;
	}

	JournalEntry concluded;
	concluded.type = IContractEventInfo::ET_CONCLUDED;
	record.journal.append(concluded);
	record.events.append(CreateTenantEvent(TenantEvent::s_contractConcluded, contract, QByteArray(), GetContractPartyTenantIds(contract)));

	// Every party that gave permissions before the conclusion tells its receivers once
	QByteArrayList grantorTenantIds;
	for (const IContractInfo::Allocation& allocation : contract.GetAllocations()){
		if (!grantorTenantIds.contains(allocation.grantorTenantId)){
			grantorTenantIds.append(allocation.grantorTenantId);
		}
	}

	const QByteArrayList partyTenantIds = GetContractPartyTenantIds(contract);
	for (const QByteArray& grantorTenantId : std::as_const(grantorTenantIds)){
		QByteArrayList granteeTenantIds;
		for (const QByteArray& granteeTenantId : GetGranteeTenantIds(contract, grantorTenantId)){
			if (partyTenantIds.contains(granteeTenantId)){
				granteeTenantIds.append(granteeTenantId);
			}
		}

		if (!granteeTenantIds.isEmpty()){
			record.events.append(CreateTenantEvent(TenantEvent::s_contractPermissionsReceived, contract, grantorTenantId, granteeTenantIds));
		}
	}

	if (!OfferTerms(contract, false, record)){
		errorMessage = QStringLiteral("The contract members could not be read completely. Please try again.");

		return false;
	}

	record.isConcluded = true;

	return true;
}


void CContractManagerComp::CompleteConclusion(const IContractInfo& contract)
{
	const QDateTime now = QDateTime::currentDateTimeUtc();

	// The superseded contracts end when this one comes into force, so the parties keep their access in between
	const QDateTime effectiveStart = GetContractEffectiveStart(contract);
	for (const IContractInfo::Reference& reference : contract.GetReferences()){
		if (reference.type != IContractInfo::RT_SUPERSEDES){
			continue;
		}

		IContractInfoUniquePtr supersededPtr = ReadContract(reference.contractId);
		if (!supersededPtr.IsValid()){
			SendErrorMessage(0, QStringLiteral("The contract '%1' superseded by '%2' could not be read").arg(QString::fromUtf8(reference.contractId), QString::fromUtf8(contract.GetContractId())), "CContractManagerComp");

			continue;
		}

		supersededPtr->SetSupersededBy(contract.GetContractId());
		supersededPtr->SetSupersededAt(effectiveStart);
		supersededPtr->SetUpdatedAt(now);
		if (!StoreContract(*supersededPtr, false)){
			SendErrorMessage(0, QStringLiteral("The contract '%1' superseded by '%2' could not be stored").arg(QString::fromUtf8(reference.contractId), QString::fromUtf8(contract.GetContractId())), "CContractManagerComp");

			continue;
		}

		ChangeRecord supersededRecord;
		JournalEntry superseded;
		superseded.type = IContractEventInfo::ET_SUPERSEDED;
		superseded.subjectId = contract.GetContractId();
		supersededRecord.journal.append(superseded);
		supersededRecord.events.append(CreateTenantEvent(TenantEvent::s_contractSuperseded, *supersededPtr, QByteArray(), GetContractPartyTenantIds(*supersededPtr)));
		Announce(*supersededPtr, supersededRecord);
	}

	// The parties of a link know each other now; an organization knows its groups
	if (IsInternalContract(contract)){
		return;
	}

	for (const IContractInfo::Link& link : contract.GetLinks()){
		if (m_connectionManagerCompPtr->EnsureConnection(link.tenantAId, link.tenantBId).isEmpty()){
			SendWarningMessage(0, QStringLiteral("The organizations of a link of the contract '%1' could not be connected").arg(QString::fromUtf8(contract.GetContractId())), "CContractManagerComp");
		}
	}
}


bool CContractManagerComp::ReadFrameworkEnds(const IContractInfo& contract, const QDateTime& now, QHash<QByteArray, QDateTime>& ends, QString& frameworkName) const
{
	for (const IContractInfo::Reference& reference : contract.GetReferences()){
		if (reference.type != IContractInfo::RT_FRAMEWORK){
			continue;
		}

		IContractInfoUniquePtr frameworkPtr = ReadContract(reference.contractId);
		while (frameworkPtr.IsValid() && !frameworkPtr->GetSupersededBy().isEmpty()){
			frameworkPtr = ReadContract(frameworkPtr->GetSupersededBy());
		}

		if (frameworkPtr.IsValid()){
			frameworkName = frameworkPtr->GetName();
			ends = GetPartyEnds(*frameworkPtr, now);

			return true;
		}
	}

	return false;
}


bool CContractManagerComp::ApplyFrameworkEnd(IContractInfo& contract, QString& errorMessage) const
{
	const QDateTime now = QDateTime::currentDateTimeUtc();
	const QDateTime ownEnd = GetOwnEnd(contract, now);
	QString frameworkName;
	QHash<QByteArray, QDateTime> frameworkEnds;
	const bool hasFramework = ReadFrameworkEnds(contract, now, frameworkEnds, frameworkName);

	IContractInfo::Parties parties = contract.GetParties();
	for (IContractInfo::Party& party : parties){
		// A party missing in the replacement of the framework had left before
		const QDateTime frameworkEnd = hasFramework ? frameworkEnds.value(party.tenantId, now) : QDateTime();
		if (frameworkEnd.isValid() && frameworkEnd <= now){
			errorMessage = QStringLiteral("The framework contract \"%1\" is not in force").arg(frameworkName);

			return false;
		}

		SetFrameworkEnd(party, frameworkEnd, ownEnd, now);
	}

	contract.SetParties(parties);

	return true;
}


bool CContractManagerComp::NotePendingEnds(const IContractInfo& previous, IContractInfo& contract, bool isConcluded) const
{
	const QDateTime now = QDateTime::currentDateTimeUtc();
	const QHash<QByteArray, QDateTime> ends = GetPartyEnds(contract, now);
	const QByteArrayList formerPendingIds = contract.GetPendingEndTenantIds();
	QByteArrayList pendingIds = formerPendingIds;
	const auto compareEnds = [&](const IContractInfo& formerContract){
		if (!formerContract.GetSignedAt().isValid()){
			return;
		}

		const QHash<QByteArray, QDateTime> formerEnds = GetPartyEnds(formerContract, now);
		for (auto it = ends.cbegin(); it != ends.cend(); ++it){
			const auto formerIt = formerEnds.constFind(it.key());
			if (formerIt != formerEnds.cend() && *formerIt != *it && !pendingIds.contains(it.key())){
				pendingIds.append(it.key());
			}
		}
	};

	compareEnds(previous);

	// The contracts under the ones that the concluded contract replaces are under it from now on
	if (isConcluded){
		for (const IContractInfo::Reference& reference : contract.GetReferences()){
			if (reference.type != IContractInfo::RT_SUPERSEDES){
				continue;
			}

			const IContractInfoUniquePtr supersededPtr = ReadContract(reference.contractId);
			if (!supersededPtr.IsValid()){
				return false;
			}

			// What still waited there is carried from here
			for (const QByteArray& tenantId : supersededPtr->GetPendingEndTenantIds()){
				if (ends.contains(tenantId) && !pendingIds.contains(tenantId)){
					pendingIds.append(tenantId);
				}
			}

			compareEnds(*supersededPtr);
		}
	}

	if (pendingIds != formerPendingIds && HasContractsUnder(contract)){
		contract.SetPendingEndTenantIds(pendingIds);
	}

	return true;
}


bool CContractManagerComp::GetFrameworkIds(const IContractInfo& framework, QByteArrayList& frameworkIds) const
{
	frameworkIds = {framework.GetContractId()};
	const auto addReplaced = [&](const IContractInfo& contract){
		for (const IContractInfo::Reference& reference : contract.GetReferences()){
			if (reference.type == IContractInfo::RT_SUPERSEDES && !frameworkIds.contains(reference.contractId)){
				frameworkIds.append(reference.contractId);
			}
		}
	};

	addReplaced(framework);
	for (qsizetype index = 1; index < frameworkIds.size(); ++index){
		const IContractInfoUniquePtr contractPtr = ReadContract(frameworkIds[index]);
		if (!contractPtr.IsValid()){
			return false;
		}

		addReplaced(*contractPtr);
	}

	return true;
}


bool CContractManagerComp::HasContractsUnder(const IContractInfo& framework) const
{
	QByteArrayList frameworkIds;
	if (!GetFrameworkIds(framework, frameworkIds)){
		return true;
	}

	iprm::CTextParam frameworkParam;
	frameworkParam.SetText(QString::fromUtf8(frameworkIds.join(',')));
	iprm::CParamsSet filterParams;
	filterParams.SetEditableParameter(s_frameworkFilterParamId, &frameworkParam);

	// Not known after a failed read: the pass over them finds out
	ilog::CMessageContainer readErrors;
	const QByteArrayList contractIds = m_contractCollectionCompPtr->GetElementIds(0, 1, &filterParams, &readErrors);

	return !contractIds.isEmpty() || readErrors.GetWorstCategory() >= istd::IInformationProvider::IC_ERROR;
}


QByteArray CContractManagerComp::FindFrameworkToPassOn() const
{
	iprm::CTextParam pendingParam;
	pendingParam.SetText(QStringLiteral("1"));
	iprm::CParamsSet filterParams;
	filterParams.SetEditableParameter(s_pendingEndsFilterParamId, &pendingParam);

	const QDateTime now = QDateTime::currentDateTimeUtc();
	for (const QByteArray& contractId : m_contractCollectionCompPtr->GetElementIds(0, -1, &filterParams)){
		if (m_frameworkRetries.contains(contractId) && m_frameworkRetries.value(contractId).time > now){
			continue;
		}

		// A collection may ignore the filter
		const IContractInfoUniquePtr contractPtr = ReadContract(contractId);
		if (contractPtr.IsValid() && !contractPtr->GetPendingEndTenantIds().isEmpty()){
			return contractId;
		}
	}

	return QByteArray();
}


bool CContractManagerComp::ChangePortionUnder(FrameworkPass& pass)
{
	const IContractInfoUniquePtr frameworkPtr = ReadContract(pass.frameworkId);
	QByteArrayList frameworkIds;
	if (!frameworkPtr.IsValid() || !GetFrameworkIds(*frameworkPtr, frameworkIds)){
		pass.isFailed = true;
		SendErrorMessage(0, QStringLiteral("The framework contract '%1' or one it replaced could not be read").arg(QString::fromUtf8(pass.frameworkId)), "CContractManagerComp");

		return true;
	}

	const QByteArrayList pendingIds = frameworkPtr->GetPendingEndTenantIds();
	if (pendingIds.isEmpty()){
		return true;
	}

	// Changed again since the pass began: the contracts changed before have the former end
	if (pass.updatedAt != frameworkPtr->GetUpdatedAt()){
		pass.updatedAt = frameworkPtr->GetUpdatedAt();
		pass.cursor.clear();
		pass.isFailed = false;
	}

	// The contracts under a replaced one follow its replacement
	if (!frameworkPtr->GetSupersededBy().isEmpty()){
		pass.isFailed = !ClearPendingEnds(*frameworkPtr);

		return true;
	}

	const QHash<QByteArray, QDateTime> ends = GetPartyEnds(*frameworkPtr, QDateTime::currentDateTimeUtc());
	QHash<QByteArray, QDateTime> changedEnds;
	for (const QByteArray& tenantId : pendingIds){
		if (ends.contains(tenantId)){
			changedEnds.insert(tenantId, ends.value(tenantId));
		}
	}

	iprm::CTextParam frameworkParam;
	frameworkParam.SetText(QString::fromUtf8(frameworkIds.join(',')));
	iprm::CParamsSet filterParams;
	filterParams.SetEditableParameter(s_frameworkFilterParamId, &frameworkParam);

	bool isRead = false;
	// A revoked end may have passed while this portion was waiting, terminating the child by its old framework end.
	const ContractInfoList contracts = ReadContractsInStates({CS_SIGNED, CS_ACTIVE, CS_TERMINATED}, filterParams, &isRead, &pass.cursor, s_frameworkPortionSize);
	pass.isFailed = pass.isFailed || !isRead;

	// A contract that cannot be changed does not hold the others back
	QList<QVariantMap> events;
	for (const IContractInfoSharedPtr& contractPtr : contracts){
		if (frameworkIds.contains(GetFrameworkId(*contractPtr)) && !ChangeEndsUnderFramework(*contractPtr, changedEnds, frameworkPtr->GetName(), events)){
			pass.isFailed = true;
		}
	}
	TenantEvent::PublishAll(this, events);

	if (!pass.cursor.isEmpty()){
		return false;
	}

	pass.isFailed = pass.isFailed || !ClearPendingEnds(*frameworkPtr);
	if (pass.isFailed){
		SendErrorMessage(0, QStringLiteral("Not every contract under the framework contract '%1' got its new end: it is tried again").arg(QString::fromUtf8(pass.frameworkId)), "CContractManagerComp");
	}

	return true;
}


bool CContractManagerComp::ClearPendingEnds(const IContractInfo& framework)
{
	IContractInfoUniquePtr contractPtr = CopyContract(framework);
	if (!contractPtr.IsValid()){
		return false;
	}

	contractPtr->SetPendingEndTenantIds(QByteArrayList());

	return StoreContract(*contractPtr, false);
}


bool CContractManagerComp::ChangeEndsUnderFramework(
			const IContractInfo& contract,
			const QHash<QByteArray, QDateTime>& frameworkEnds,
			const QString& frameworkName,
			QList<QVariantMap>& events)
{
	IContractInfoUniquePtr changedPtr = CopyContract(contract);
	if (!changedPtr.IsValid()){
		return false;
	}

	const QDateTime now = QDateTime::currentDateTimeUtc();
	IContractInfo::Parties parties = contract.GetParties();
	// Only revisit a terminated contract if the obsolete framework dates caused its termination.
	// An independent termination, withdrawal, expiry or replacement still counts.
	if (!IsConcludedState(ComputeContractState(contract, now).state)){
		IContractInfo::Parties ownParties = parties;
		for (IContractInfo::Party& party : ownParties){
			if (frameworkEnds.contains(party.tenantId)){
				party.frameworkEndAt = QDateTime();
			}
		}

		changedPtr->SetParties(ownParties);
		if (!IsConcludedState(ComputeContractState(*changedPtr, now).state)){
			return true;
		}
	}

	const QDateTime ownEnd = GetOwnEnd(contract, now);
	ChangeRecord record;
	for (IContractInfo::Party& party : parties){
		const QDateTime previousEnd = party.frameworkEndAt;
		if (!frameworkEnds.contains(party.tenantId)){
			continue;
		}

		// Check the party's own notice independently of the framework end we are replacing.
		IContractInfo::Party ownParty = party;
		ownParty.frameworkEndAt = QDateTime();
		if (!IsPartyBoundAt(contract, ownParty, now)){
			continue;
		}

		SetFrameworkEnd(party, frameworkEnds.value(party.tenantId), ownEnd, now);
		if (party.frameworkEndAt == previousEnd){
			continue;
		}

		JournalEntry entry;
		entry.type = IContractEventInfo::ET_FRAMEWORK_END_CHANGED;
		entry.tenantId = party.tenantId;
		entry.comment = party.frameworkEndAt.isValid()
					? QStringLiteral("The framework contract \"%1\" ends on %2").arg(frameworkName, FormatDate(party.frameworkEndAt))
					: QStringLiteral("The framework contract \"%1\" goes on").arg(frameworkName);
		record.journal.append(entry);
	}

	if (record.journal.isEmpty()){
		return true;
	}

	changedPtr->SetParties(parties);
	changedPtr->SetUpdatedAt(now);

	// It may be the framework of others: they follow with its own pass
	if (!NotePendingEnds(contract, *changedPtr, false) || !StoreContract(*changedPtr, false)){
		SendErrorMessage(0, QStringLiteral("The end of the contract '%1' under a framework contract could not be stored").arg(QString::fromUtf8(contract.GetContractId())), "CContractManagerComp");

		return false;
	}

	m_frameworkRetries.remove(contract.GetContractId());
	events += WriteJournal(*changedPtr, record);

	return true;
}


bool CContractManagerComp::FindChannel(const QByteArray& initiatorTenantId, const QByteArray& tenantId, const QByteArray& productId, IContractInfo::PartyChannel& channel) const
{
	if (tenantId == initiatorTenantId){
		channel = IContractInfo::PC_INITIATOR;

		return true;
	}

	if (m_connectionManagerCompPtr->AreConnected(initiatorTenantId, tenantId)){
		channel = IContractInfo::PC_ADDRESS_BOOK;

		return true;
	}

	if (HasCommonContract(initiatorTenantId, tenantId, productId)){
		channel = IContractInfo::PC_CO_PARTY;

		return true;
	}

	ITenantDirectoryProfileUniquePtr profilePtr = m_directoryCompPtr->GetProfile(tenantId);
	if (profilePtr.IsValid() && profilePtr->IsListed() && profilePtr->IsAcceptingInvitationsFromUnknown()){
		channel = IContractInfo::PC_DIRECTORY;

		return true;
	}

	return false;
}


bool CContractManagerComp::HasCommonContract(const QByteArray& tenantId, const QByteArray& otherTenantId, const QByteArray& productId) const
{
	if (tenantId.isEmpty() || otherTenantId.isEmpty()){
		return false;
	}

	// The database selects the concluded contracts of both: an organization can have thousands of contracts
	iprm::CTextParam partyParam;
	partyParam.SetText(QString::fromUtf8(tenantId));
	iprm::CTextParam otherPartyParam;
	otherPartyParam.SetText(QString::fromUtf8(otherTenantId));
	iprm::CTextParam productParam;
	productParam.SetText(QString::fromUtf8(productId));
	iprm::CParamsSet filterParams;
	filterParams.SetEditableParameter(s_partyFilterParamId, &partyParam);
	filterParams.SetEditableParameter(s_partiesFilterParamId, &otherPartyParam);
	if (!productId.isEmpty()){
		filterParams.SetEditableParameter("ProductId", &productParam);
	}

	// A collection that does not know the filters gives more contracts
	for (const IContractInfoSharedPtr& contractPtr : ReadContractsInStates({int(CS_SIGNED), int(CS_ACTIVE)}, filterParams, nullptr)){
		if (FindContractParty(contractPtr->GetParties(), tenantId) >= 0 && FindContractParty(contractPtr->GetParties(), otherTenantId) >= 0
					&& (productId.isEmpty() || contractPtr->GetProductId() == productId)){
			return true;
		}
	}

	return false;
}


bool CContractManagerComp::CheckInvitationLimit(const QByteArray& initiatorTenantId, int unknownCount, QString& errorMessage)
{
	if (unknownCount <= 0){
		return true;
	}

	// Only the invitations of the last hour count; an initiator without any is forgotten
	const QDateTime now = QDateTime::currentDateTimeUtc();
	auto invitationsIter = m_unknownInvitations.find(initiatorTenantId);
	if (invitationsIter != m_unknownInvitations.end()){
		invitationsIter->removeIf([&now](const QDateTime& time){
			return time.secsTo(now) > 3600;
		});

		if (invitationsIter->isEmpty()){
			m_unknownInvitations.erase(invitationsIter);
			invitationsIter = m_unknownInvitations.end();
		}
	}

	const int recentCount = (invitationsIter != m_unknownInvitations.end()) ? int(invitationsIter->size()) : 0;
	if (recentCount + unknownCount > *m_invitationLimitAttrPtr){
		errorMessage = QStringLiteral("The organization invited too many unknown organizations in the last hour");

		return false;
	}

	return true;
}


void CContractManagerComp::RecordInvitations(const QByteArray& initiatorTenantId, int unknownCount)
{
	if (unknownCount <= 0){
		return;
	}

	QList<QDateTime>& invitations = m_unknownInvitations[initiatorTenantId];
	const QDateTime now = QDateTime::currentDateTimeUtc();
	for (int i = 0; i < unknownCount; ++i){
		invitations.append(now);
	}
}


QString CContractManagerComp::FindRoleName(const QByteArray& roleId, const QByteArray& initiatorTenantId, IPartyRoleInfo::Applicability use) const
{
	IPartyRoleInfoUniquePtr rolePtr = m_roleCatalogCompPtr->GetRole(roleId);
	if (!rolePtr.IsValid() || rolePtr->IsArchived() || (rolePtr->GetApplicability() & use) == 0){
		return QString();
	}

	const QByteArray ownerTenantId = rolePtr->GetOwnerTenantId();
	if (!ownerTenantId.isEmpty() && ownerTenantId != initiatorTenantId){
		return QString();
	}

	return rolePtr->GetName();
}


QString CContractManagerComp::FindTenantName(const QByteArray& tenantId) const
{
	ITenantInfoUniquePtr tenantPtr = m_tenantManagerCompPtr->GetTenant(tenantId);

	return tenantPtr.IsValid() ? tenantPtr->GetTenantName() : QString();
}


QString CContractManagerComp::FindGroupName(const QByteArray& groupId) const
{
	imtbase::IObjectCollection::DataPtr dataPtr;
	const IUserGroupInfo* groupInfoPtr = m_groupCollectionCompPtr->GetObjectData(groupId, dataPtr)
				? dynamic_cast<const IUserGroupInfo*>(dataPtr.GetPtr())
				: nullptr;

	return (groupInfoPtr != nullptr) ? groupInfoPtr->GetName() : QString();
}


QString CContractManagerComp::FindPartyName(const IContractInfo& contract, const QByteArray& partyId) const
{
	if (partyId == GetAudiencePartyId(contract.GetContractId())){
		return QStringLiteral("Users");
	}

	return GetContractPartyGroupIds(contract).contains(partyId) ? FindGroupName(partyId) : FindTenantName(partyId);
}


QString CContractManagerComp::CreateNumber(const IContractInfo& contract) const
{
	QString prefix = QStringLiteral("C");
	if (!contract.GetTypeId().isEmpty()){
		IContractTypeInfoUniquePtr typePtr = m_typeCatalogCompPtr->GetType(contract.GetTypeId());
		if (typePtr.IsValid() && !typePtr->GetNumberPrefix().isEmpty()){
			prefix = typePtr->GetNumberPrefix();
		}
	}

	const QString start = QStringLiteral("%1-%2-").arg(prefix).arg(QDateTime::currentDateTimeUtc().date().year());

	// The highest number of the year continues; a removed draft never had one. The database selects the contract with it
	iprm::CTextParam initiatorParam;
	initiatorParam.SetText(QString::fromUtf8(contract.GetInitiatorTenantId()));
	iprm::CTextParam prefixParam;
	prefixParam.SetText(start);
	iprm::CParamsSet filterParams;
	filterParams.SetEditableParameter(s_initiatorsFilterParamId, &initiatorParam);
	filterParams.SetEditableParameter(s_lastNumberFilterParamId, &prefixParam);

	// A collection that does not know the filter gives more contracts: the highest of them counts
	int lastNumber = 0;
	for (const QByteArray& otherContractId : m_contractCollectionCompPtr->GetElementIds(0, -1, &filterParams)){
		IContractInfoUniquePtr otherContractPtr = ReadContract(otherContractId);
		if (otherContractPtr.IsValid() && otherContractPtr->GetInitiatorTenantId() == contract.GetInitiatorTenantId() && otherContractPtr->GetNumber().startsWith(start)){
			lastNumber = qMax(lastNumber, otherContractPtr->GetNumber().mid(start.size()).toInt());
		}
	}

	return start + QStringLiteral("%1").arg(lastNumber + 1, 4, 10, QLatin1Char('0'));
}


bool CContractManagerComp::CheckRevision(const IContractInfo& contract, int expectedRevision, QString& errorMessage)
{
	if (contract.GetRevision() != expectedRevision){
		errorMessage = QStringLiteral("The contract was changed meanwhile. Check the changed terms and repeat the step.");

		return false;
	}

	return true;
}


CContractManagerComp::JournalEntry CContractManagerComp::CreateEntry(const ContractActor& actor, IContractEventInfo::EventType type, const QString& comment)
{
	JournalEntry retVal;
	retVal.type = type;
	retVal.tenantId = actor.tenantId;
	retVal.userId = actor.userId;
	retVal.userName = actor.userName;
	retVal.comment = comment;

	return retVal;
}


QVariantMap CContractManagerComp::CreateTenantEvent(const QString& type, const IContractInfo& contract, const QByteArray& actorTenantId, const QByteArrayList& recipientTenantIds)
{
	QStringList recipients;
	for (const QByteArray& tenantId : recipientTenantIds){
		if (tenantId != actorTenantId){
			recipients.append(QString::fromUtf8(tenantId));
		}
	}

	return {
		{TenantEvent::s_type, type},
		{TenantEvent::s_contractId, contract.GetContractId()},
		{TenantEvent::s_contractInitiatorTenantId, contract.GetInitiatorTenantId()},
		{TenantEvent::s_isInternalContract, IsInternalContract(contract)},
		{TenantEvent::s_productId, contract.GetProductId()},
		{TenantEvent::s_sourceTenantId, actorTenantId},
		{TenantEvent::s_recipientTenantIds, recipients}};
}


} // namespace imtauth


