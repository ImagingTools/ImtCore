// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "CContractTest.h"


// STL includes
#include <algorithm>
#include <functional>

// Qt includes
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QTimeZone>

// ACF includes
#include <iser/CJsonMemReadArchive.h>
#include <iser/CJsonMemWriteArchive.h>
#include <iser/CMemoryReadArchive.h>
#include <iser/CMemoryWriteArchive.h>
#include <itest/CStandardTestExecutor.h>

// ImtCore includes
#include <imtauth/CContractEventInfo.h>
#include <imtauth/CContractInfo.h>
#include <imtauth/CContractManagerComp.h>
#include <imtauth/CContractMemberAcceptance.h>
#include <imtauth/CContractTypeInfo.h>
#include <imtauth/CPartyRoleInfo.h>
#include <imtauth/ContractState.h>


namespace
{


const QDateTime s_start = QDateTime(QDate(2026, 1, 1), QTime(12, 0), QTimeZone::UTC);


QJsonValue WithoutKey(const QJsonValue& value, const QString& key)
{
	if (value.isArray()){
		QJsonArray array;
		for (const QJsonValue& item : value.toArray()){
			array.append(WithoutKey(item, key));
		}

		return array;
	}

	if (!value.isObject()){
		return value;
	}

	QJsonObject object;
	const QJsonObject source = value.toObject();
	for (auto iter = source.constBegin(); iter != source.constEnd(); ++iter){
		if (iter.key() != key){
			object.insert(iter.key(), WithoutKey(iter.value(), key));
		}
	}

	return object;
}


/**
	Store as the collections do, drop a field as data stored before it was added, and read it back.
*/
bool ReadWithoutKey(iser::ISerializable& source, const QString& key, iser::ISerializable& target)
{
	iser::CJsonMemWriteArchive writeArchive(nullptr, false);
	if (!source.Serialize(writeArchive)){
		return false;
	}

	const QJsonDocument document = QJsonDocument::fromJson(writeArchive.GetData());
	if (!key.isEmpty() && !document.toJson().contains(key.toUtf8())){
		return false;
	}

	const QByteArray stored = QJsonDocument(WithoutKey(document.object(), key).toObject()).toJson();
	iser::CJsonMemReadArchive readArchive(stored, false);

	return target.Serialize(readArchive);
}


QDateTime Day(int days)
{
	return s_start.addDays(days);
}


imtauth::IContractInfo::Party MakeParty(const QByteArray& tenantId, imtauth::IContractInfo::PartyState state)
{
	imtauth::IContractInfo::Party party;
	party.tenantId = tenantId;
	party.tenantName = QString::fromUtf8(tenantId);
	party.roleId = "Partner";
	party.state = state;

	return party;
}


imtauth::IContractInfo::Link MakeLink(const QByteArray& linkId, const QByteArray& tenantAId, const QByteArray& tenantBId)
{
	imtauth::IContractInfo::Link link;
	link.linkId = linkId;
	link.tenantAId = tenantAId;
	link.tenantBId = tenantBId;
	link.roleAId = "Partner";
	link.roleBId = "Partner";

	return link;
}


/**
	A contract of the parties A, B and C linked A-B and B-C, submitted at day 0; signed by all at day 0 when asked.
*/
void FillContract(imtauth::IContractInfo& contract, bool isSigned, int partyCount = 3)
{
	const imtauth::IContractInfo::PartyState state = isSigned ? imtauth::IContractInfo::PS_SIGNED : imtauth::IContractInfo::PS_REVIEWING;

	imtauth::IContractInfo::Parties parties = {MakeParty("A", state), MakeParty("B", state)};
	imtauth::IContractInfo::Links links = {MakeLink("AB", "A", "B")};
	if (partyCount > 2){
		parties.append(MakeParty("C", state));
		links.append(MakeLink("BC", "B", "C"));
	}

	contract.SetContractId("contract");
	contract.SetName("Supply");
	contract.SetTerms("Terms");
	contract.SetInitiatorTenantId("A");
	contract.SetParties(parties);
	contract.SetLinks(links);
	contract.SetSubmittedAt(s_start);
	if (isSigned){
		contract.SetSignedAt(s_start);
	}
}


void SetPartyState(imtauth::IContractInfo& contract, const QByteArray& tenantId, imtauth::IContractInfo::PartyState state, const QDateTime& withdrawAt = QDateTime())
{
	imtauth::IContractInfo::Parties parties = contract.GetParties();
	const int index = imtauth::FindContractParty(parties, tenantId);
	QVERIFY(index >= 0);
	parties[index].state = state;
	parties[index].withdrawAt = withdrawAt;
	contract.SetParties(parties);
}


/**
	An internal contract of the organization X with its groups G1 and G2: X gives G1 the permissions, signed at day \c signedDay.
*/
void FillInternalContract(imtauth::IContractInfo& contract, const QByteArray& contractId, const QByteArrayList& permissionIds, int signedDay, int effectiveDay)
{
	imtauth::IContractInfo::Party organization = MakeParty("X", imtauth::IContractInfo::PS_SIGNED);
	organization.roleId.clear();
	imtauth::IContractInfo::Parties parties = {organization};
	imtauth::IContractInfo::Links links;
	for (const QByteArray& groupId : {QByteArray("G1"), QByteArray("G2")}){
		imtauth::IContractInfo::Party group = MakeParty(groupId, imtauth::IContractInfo::PS_SIGNED);
		group.kind = imtauth::IContractInfo::PK_GROUP;
		group.roleId.clear();
		parties.append(group);

		imtauth::IContractInfo::Link link = MakeLink("X" + groupId, "X", groupId);
		link.roleAId.clear();
		link.roleBId.clear();
		links.append(link);
	}

	imtauth::IContractInfo::Allocation allocation;
	allocation.allocationId = contractId + "-G1";
	allocation.linkId = "XG1";
	allocation.grantorTenantId = "X";
	allocation.granteeTenantId = "G1";
	allocation.permissionIds = permissionIds;

	contract.SetContractId(contractId);
	contract.SetName("Rules");
	contract.SetInitiatorTenantId("X");
	contract.SetParties(parties);
	contract.SetLinks(links);
	contract.SetAllocations({allocation});
	contract.SetSubmittedAt(Day(signedDay));
	contract.SetSignedAt(Day(signedDay));
	contract.SetEffectiveFrom(Day(effectiveDay));
}


} // anonymous namespace


// State of the contract

void CContractTest::testState_data()
{
	QTest::addColumn<QByteArray>("change");
	QTest::addColumn<int>("now");
	QTest::addColumn<int>("state");
	QTest::addColumn<int>("endedAt");

	QTest::newRow("draft") << QByteArray("draft") << 0 << int(imtauth::CS_DRAFT) << -1;
	QTest::newRow("negotiation") << QByteArray("negotiation") << 0 << int(imtauth::CS_NEGOTIATION) << -1;
	QTest::newRow("a party signed") << QByteArray("one signed") << 0 << int(imtauth::CS_SIGNING) << -1;
	QTest::newRow("a party declined") << QByteArray("declined") << 0 << int(imtauth::CS_REJECTED) << -1;
	QTest::newRow("cancelled") << QByteArray("cancelled") << 3 << int(imtauth::CS_CANCELLED) << 1;
	QTest::newRow("signed, not in force yet") << QByteArray("effective later") << 1 << int(imtauth::CS_SIGNED) << -1;
	QTest::newRow("in force") << QByteArray("signed") << 1 << int(imtauth::CS_ACTIVE) << -1;
	QTest::newRow("term ended") << QByteArray("term") << 31 << int(imtauth::CS_EXPIRED) << 30;
	QTest::newRow("terminated") << QByteArray("terminated") << 6 << int(imtauth::CS_TERMINATED) << 5;
	QTest::newRow("superseded") << QByteArray("superseded") << 4 << int(imtauth::CS_SUPERSEDED) << 3;
	QTest::newRow("replaced and terminated at once") << QByteArray("superseded and terminated") << 4 << int(imtauth::CS_SUPERSEDED) << 3;
	QTest::newRow("the other of two parties left") << QByteArray("two parties, one left") << 6 << int(imtauth::CS_TERMINATED) << 5;
	QTest::newRow("a third party left") << QByteArray("three parties, one left") << 6 << int(imtauth::CS_ACTIVE) << -1;
	QTest::newRow("the middle party left") << QByteArray("three parties, middle left") << 6 << int(imtauth::CS_TERMINATED) << 5;
}


void CContractTest::testState()
{
	QFETCH(QByteArray, change);
	QFETCH(int, now);
	QFETCH(int, state);
	QFETCH(int, endedAt);

	const bool isSigned = !change.startsWith("draft") && change != "negotiation" && change != "one signed" && change != "declined"
				&& change != "cancelled";

	imtauth::CContractInfo contract;
	FillContract(contract, isSigned, change == "two parties, one left" ? 2 : 3);

	if (change == "draft"){
		contract.SetSubmittedAt(QDateTime());
	}
	else if (change == "one signed"){
		SetPartyState(contract, "B", imtauth::IContractInfo::PS_SIGNED);
	}
	else if (change == "declined"){
		SetPartyState(contract, "B", imtauth::IContractInfo::PS_SIGNED);
		SetPartyState(contract, "C", imtauth::IContractInfo::PS_DECLINED);
	}
	else if (change == "cancelled"){
		contract.SetCancelledAt(Day(1));
	}
	else if (change == "effective later"){
		contract.SetEffectiveFrom(Day(10));
	}
	else if (change == "term"){
		contract.SetTermDays(30);
	}
	else if (change == "terminated"){
		contract.SetTerminatedAt(Day(5));
	}
	else if (change == "superseded"){
		contract.SetSupersededBy("next");
		contract.SetSupersededAt(Day(3));
	}
	else if (change == "superseded and terminated"){
		contract.SetSupersededBy("next");
		contract.SetSupersededAt(Day(3));
		contract.SetTerminatedAt(Day(3));
	}
	else if (change == "two parties, one left" || change == "three parties, one left"){
		SetPartyState(contract, change.startsWith("two") ? "B" : "C", imtauth::IContractInfo::PS_WITHDRAWN, Day(5));
	}
	else if (change == "three parties, middle left"){
		// A and C have no link of their own
		SetPartyState(contract, "B", imtauth::IContractInfo::PS_NOTICE_GIVEN, Day(5));
	}

	const imtauth::ContractStateInfo stateInfo = imtauth::ComputeContractState(contract, Day(now));
	QCOMPARE(int(stateInfo.state), state);
	QCOMPARE(stateInfo.endedAt, endedAt >= 0 ? Day(endedAt) : QDateTime());
}


void CContractTest::testState_PeriodEndOfARenewingContract()
{
	imtauth::CContractInfo contract;
	FillContract(contract, true);
	contract.SetTermDays(30);
	contract.SetAutoRenew(true);
	contract.SetRenewalPeriodDays(30);
	contract.SetRenewalNoticeDays(10);

	// Without a notice the contract renews: the period in progress ends
	imtauth::ContractStateInfo stateInfo = imtauth::ComputeContractState(contract, Day(45));
	QCOMPARE(int(stateInfo.state), int(imtauth::CS_ACTIVE));
	QCOMPARE(stateInfo.periodEnd, Day(60));

	// A notice in time ends it with the current period
	imtauth::IContractInfo::Parties parties = contract.GetParties();
	parties[1].nonRenewalNoticeAt = Day(15);
	contract.SetParties(parties);
	QCOMPARE(imtauth::ComputeContractState(contract, Day(20)).periodEnd, Day(30));
	stateInfo = imtauth::ComputeContractState(contract, Day(31));
	QCOMPARE(int(stateInfo.state), int(imtauth::CS_EXPIRED));
	QCOMPARE(stateInfo.endedAt, Day(30));

	// A late notice ends it with the next one
	parties[1].nonRenewalNoticeAt = Day(25);
	contract.SetParties(parties);
	QCOMPARE(imtauth::ComputeContractState(contract, Day(31)).periodEnd, Day(60));
	QCOMPARE(int(imtauth::ComputeContractState(contract, Day(61)).state), int(imtauth::CS_EXPIRED));
}


namespace
{


/**
	The state the schedule of the contract saved at \c savedAt gives at \c time.
*/
imtauth::ContractState ScheduledState(const imtauth::IContractInfo& contract, const QDateTime& savedAt, const QDateTime& time)
{
	const imtauth::ContractState savedState = imtauth::ComputeContractState(contract, savedAt).state;
	if (savedState != imtauth::CS_SIGNED && savedState != imtauth::CS_ACTIVE){
		return savedState;
	}

	const imtauth::ContractStateSchedule schedule = imtauth::GetContractStateSchedule(contract, savedAt);
	if (schedule.endsAt.isValid() && schedule.endsAt <= time){
		return schedule.endState;
	}

	return (schedule.startsAt.isValid() && schedule.startsAt > time) ? imtauth::CS_SIGNED : imtauth::CS_ACTIVE;
}


} // anonymous namespace


void CContractTest::testStateSchedule_TheStateOfLaterTimes()
{
	QList<QPair<QString, imtauth::CContractInfo>> contracts;
	auto add = [&contracts](const QString& name, const std::function<void(imtauth::CContractInfo&)>& setup){
		imtauth::CContractInfo contract;
		FillContract(contract, true);
		setup(contract);
		contracts.append({name, contract});
	};

	add(QStringLiteral("without an end"), [](imtauth::CContractInfo&){});
	add(QStringLiteral("starts later"), [](imtauth::CContractInfo& contract){ contract.SetEffectiveFrom(Day(20)); });
	add(QStringLiteral("a term"), [](imtauth::CContractInfo& contract){ contract.SetTermDays(30); });
	add(QStringLiteral("starts later with an end"), [](imtauth::CContractInfo& contract){ contract.SetEffectiveFrom(Day(10)); contract.SetValidUntil(Day(40)); });
	add(QStringLiteral("renews"), [](imtauth::CContractInfo& contract){
		contract.SetTermDays(30);
		contract.SetAutoRenew(true);
		contract.SetRenewalPeriodDays(30);
	});
	add(QStringLiteral("renewal refused"), [](imtauth::CContractInfo& contract){
		contract.SetTermDays(30);
		contract.SetAutoRenew(true);
		contract.SetRenewalPeriodDays(30);
		contract.SetRenewalNoticeDays(10);
		imtauth::IContractInfo::Parties parties = contract.GetParties();
		parties[1].nonRenewalNoticeAt = Day(25);
		contract.SetParties(parties);
	});
	add(QStringLiteral("terminated later"), [](imtauth::CContractInfo& contract){ contract.SetTerminatedAt(Day(15)); });
	add(QStringLiteral("a party of two leaves"), [](imtauth::CContractInfo& contract){
		FillContract(contract, true, 2);
		SetPartyState(contract, "B", imtauth::IContractInfo::PS_NOTICE_GIVEN, Day(20));
	});

	// Saved at one time, the schedule tells the state ComputeContractState gives at every later time
	for (const QPair<QString, imtauth::CContractInfo>& item : std::as_const(contracts)){
		for (int savedDay : {-5, 0, 12, 50}){
			for (int day : {0, 9, 10, 11, 15, 19, 20, 21, 29, 30, 31, 39, 40, 41, 59, 60, 61, 90, 400}){
				if (day < savedDay){
					continue;
				}

				QCOMPARE(QStringLiteral("%1 saved %2 at %3: %4").arg(item.first).arg(savedDay).arg(day)
										.arg(int(ScheduledState(item.second, Day(savedDay), Day(day)))),
							QStringLiteral("%1 saved %2 at %3: %4").arg(item.first).arg(savedDay).arg(day)
										.arg(int(imtauth::ComputeContractState(item.second, Day(day)).state)));
			}
		}
	}

	// A contract not signed has no schedule
	imtauth::CContractInfo draft;
	FillContract(draft, false);
	const imtauth::ContractStateSchedule none = imtauth::GetContractStateSchedule(draft, Day(0));
	QVERIFY(!none.startsAt.isValid());
	QVERIFY(!none.endsAt.isValid());
}


void CContractTest::testState_ExpiringAndTerminatingFlags()
{
	imtauth::CContractInfo contract;
	FillContract(contract, true);
	contract.SetTermDays(90);

	QCOMPARE(imtauth::ComputeContractState(contract, Day(10)).flags & imtauth::CSF_EXPIRING, 0);
	QVERIFY(imtauth::ComputeContractState(contract, Day(70)).flags & imtauth::CSF_EXPIRING);

	// The third party leaves later: the two others still hold the contract, it does not end
	SetPartyState(contract, "C", imtauth::IContractInfo::PS_NOTICE_GIVEN, Day(20));
	const imtauth::ContractStateInfo goesOn = imtauth::ComputeContractState(contract, Day(10));
	QCOMPARE(int(goesOn.state), int(imtauth::CS_ACTIVE));
	QCOMPARE(goesOn.flags & imtauth::CSF_TERMINATING, 0);

	// One of two parties leaves later: the contract goes on until then and ends with it
	imtauth::CContractInfo pair;
	FillContract(pair, true, 2);
	SetPartyState(pair, "B", imtauth::IContractInfo::PS_NOTICE_GIVEN, Day(20));
	const imtauth::ContractStateInfo ending = imtauth::ComputeContractState(pair, Day(10));
	QCOMPARE(int(ending.state), int(imtauth::CS_ACTIVE));
	QVERIFY(ending.flags & imtauth::CSF_TERMINATING);
	QCOMPARE(ending.endsAt, Day(20));

	// Changes requested in the negotiation
	imtauth::CContractInfo negotiated;
	FillContract(negotiated, false);
	SetPartyState(negotiated, "B", imtauth::IContractInfo::PS_CHANGES_REQUESTED);
	QVERIFY(imtauth::ComputeContractState(negotiated, Day(0)).flags & imtauth::CSF_CHANGES_REQUESTED);
}


// What is in force

void CContractTest::testLink_InForceWithinItsPeriodAndBoundParties()
{
	imtauth::CContractInfo contract;
	FillContract(contract, true);

	imtauth::IContractInfo::Links links = contract.GetLinks();
	links[0].validFrom = Day(5);
	links[0].validUntil = Day(10);
	contract.SetLinks(links);

	QVERIFY(!imtauth::IsLinkInForce(contract, contract.GetLinks()[0], Day(4)));
	QVERIFY(imtauth::IsLinkInForce(contract, contract.GetLinks()[0], Day(5)));
	QVERIFY(!imtauth::IsLinkInForce(contract, contract.GetLinks()[0], Day(10)));

	// The link of a party that left ends with it, the other links stay
	SetPartyState(contract, "C", imtauth::IContractInfo::PS_WITHDRAWN, Day(6));
	QVERIFY(imtauth::IsLinkInForce(contract, contract.GetLinks()[0], Day(7)));
	QVERIFY(imtauth::IsLinkInForce(contract, contract.GetLinks()[1], Day(5)));
	QVERIFY(!imtauth::IsLinkInForce(contract, contract.GetLinks()[1], Day(7)));

	// Nothing of a contract that is not signed is in force
	imtauth::CContractInfo negotiated;
	FillContract(negotiated, false);
	QVERIFY(!imtauth::IsLinkInForce(negotiated, negotiated.GetLinks()[1], Day(7)));
}


void CContractTest::testAllocation_InForceOnItsLinkWhileTheGrantorIsBound()
{
	imtauth::CContractInfo contract;
	FillContract(contract, true);

	imtauth::IContractInfo::Allocation allocation;
	allocation.allocationId = "allocation";
	allocation.linkId = "AB";
	allocation.grantorTenantId = "A";
	allocation.granteeTenantId = "B";

	allocation.permissionIds = {"Read"};
	allocation.validUntil = Day(20);
	contract.SetAllocations({allocation});

	QVERIFY(imtauth::IsAllocationInForce(contract, allocation, Day(1)));
	QVERIFY(!imtauth::IsAllocationInForce(contract, allocation, Day(20)));

	// The link of the allocation connects its grantor and its grantee only
	imtauth::IContractInfo::Allocation foreign = allocation;
	foreign.granteeTenantId = "C";
	QVERIFY(!imtauth::IsAllocationInForce(contract, foreign, Day(1)));

	// The permissions end when the grantor leaves the contract
	imtauth::IContractInfo::Parties parties = contract.GetParties();
	imtauth::IContractInfo::Party& grantor = parties[imtauth::FindContractParty(parties, "A")];
	grantor.state = imtauth::IContractInfo::PS_WITHDRAWN;
	grantor.withdrawAt = Day(5);
	contract.SetParties(parties);
	QVERIFY(imtauth::IsAllocationInForce(contract, allocation, Day(4)));
	QVERIFY(!imtauth::IsAllocationInForce(contract, allocation, Day(6)));
}


void CContractTest::testPartyBound_UntilItLeaves()
{
	imtauth::CContractInfo contract;
	FillContract(contract, true);
	SetPartyState(contract, "C", imtauth::IContractInfo::PS_NOTICE_GIVEN, Day(5));

	const imtauth::IContractInfo::Party leaving = contract.GetParties()[2];
	QVERIFY(imtauth::IsPartyBoundAt(contract, leaving, Day(4)));
	QVERIFY(!imtauth::IsPartyBoundAt(contract, leaving, Day(5)));

	// A party is bound by a signed contract only
	imtauth::CContractInfo negotiated;
	FillContract(negotiated, false);
	QVERIFY(!imtauth::IsPartyBoundAt(negotiated, negotiated.GetParties()[0], Day(1)));
}


void CContractTest::testLinkedPartyRoles_TheLinkRoleThenThePartyRole()
{
	imtauth::IContractInfo::Party a;
	a.tenantId = "A";
	a.roleId = "supplier";
	imtauth::IContractInfo::Party b;
	b.tenantId = "B";
	b.roleId = "customer";
	const imtauth::IContractInfo::Parties parties = {a, b};

	imtauth::IContractInfo::Link link;
	link.tenantAId = "A";
	link.tenantBId = "B";
	link.roleAId = "supplier";
	link.roleBId = "subscriber";

	// Towards A, B is a subscriber by the link and a customer by the contract
	QCOMPARE(imtauth::GetLinkedPartyRoleIds(parties, link, "A"), QByteArrayList({"subscriber", "customer"}));

	// The same role is named once; a link without a role leaves the role in the contract
	link.roleAId.clear();
	QCOMPARE(imtauth::GetLinkedPartyRoleIds(parties, link, "B"), QByteArrayList({"supplier"}));
	link.roleBId = "customer";
	QCOMPARE(imtauth::GetLinkedPartyRoleIds(parties, link, "A"), QByteArrayList({"customer"}));

	// An organization outside the link sees no roles
	QVERIFY(imtauth::GetLinkedPartyRoleIds(parties, link, "C").isEmpty());
}


// Internal contracts with the groups of an organization

void CContractTest::testMemberPermissions_data()
{
	QTest::addColumn<QByteArray>("userGroup");
	QTest::addColumn<int>("answer");
	QTest::addColumn<bool>("isAcceptanceRequired");
	QTest::addColumn<bool>("groupLeft");
	QTest::addColumn<int>("now");
	QTest::addColumn<QByteArrayList>("previousPermissions");
	QTest::addColumn<QByteArrayList>("permissions");

	const QByteArray group("G1");
	const int pending = int(imtauth::CMA_PENDING);
	const int accepted = int(imtauth::CMA_ACCEPTED);
	const int declined = int(imtauth::CMA_DECLINED);
	const QByteArrayList none;
	const QByteArrayList oldPermissions{"A", "B"};
	const QByteArrayList newPermissions{"B", "C"};

	QTest::newRow("before replacement starts: old contract only") << group << pending << true << false << 9 << oldPermissions << none;
	QTest::newRow("replacement starts: no rights until accepted") << group << pending << true << false << 10 << none << none;
	QTest::newRow("legacy transition days do not carry permissions") << group << pending << true << false << 12 << none << none;
	QTest::newRow("accepted replacement: new contract only") << group << accepted << true << false << 12 << none << newPermissions;
	QTest::newRow("declined replacement: no rights") << group << declined << true << false << 12 << none << none;
	QTest::newRow("no acceptance required: new contract applies") << group << pending << false << false << 10 << none << newPermissions;
	QTest::newRow("another group: no rights") << QByteArray("G2") << accepted << true << false << 12 << none << none;
	QTest::newRow("withdrawn group: no rights") << group << accepted << true << true << 21 << none << none;
}


void CContractTest::testMemberPermissions()
{
	QFETCH(QByteArray, userGroup);
	QFETCH(int, answer);
	QFETCH(bool, isAcceptanceRequired);
	QFETCH(bool, groupLeft);
	QFETCH(int, now);
	QFETCH(QByteArrayList, previousPermissions);
	QFETCH(QByteArrayList, permissions);

	imtauth::CContractInfo previous;
	FillInternalContract(previous, "old", {"A", "B"}, 0, 0);
	previous.SetPersonalAcceptanceRequired(true);
	previous.SetSupersededBy("new");
	previous.SetSupersededAt(Day(10));

	imtauth::CContractInfo contract;
	FillInternalContract(contract, "new", {"C", "B"}, 5, 10);
	contract.SetPersonalAcceptanceRequired(isAcceptanceRequired);
	contract.SetTransitionPeriodDays(30);

	imtauth::IContractInfo::Reference reference;
	reference.contractId = "old";
	reference.type = imtauth::IContractInfo::RT_SUPERSEDES;
	contract.SetReferences({reference});

	if (groupLeft){
		SetPartyState(contract, "G1", imtauth::IContractInfo::PS_WITHDRAWN, Day(20));
	}

	QCOMPARE(imtauth::GetMemberPermissions(previous, {userGroup}, imtauth::CMA_ACCEPTED, Day(now)), previousPermissions);
	QCOMPARE(imtauth::GetMemberPermissions(contract, {userGroup}, imtauth::ContractMemberAnswer(answer), Day(now)), permissions);
}


void CContractTest::testMemberPermissions_OnlyReadRequiredAnswers()
{
	class TestContractProvider: public imtauth::CContractManagerComp
	{
	public:
		imtauth::IContractMemberAcceptanceUniquePtr GetMemberAcceptance(
					const QByteArray& contractId, const QByteArray& userId, bool* isReadPtr) const override
		{
			++readCount;
			*isReadPtr = isStoreAvailable;
			if (!isStoreAvailable || answer == imtauth::CMA_PENDING){
				return nullptr;
			}

			imtauth::IContractMemberAcceptanceUniquePtr acceptancePtr(new imtauth::CContractMemberAcceptance);
			acceptancePtr->SetContractId(contractId);
			acceptancePtr->SetUserId(userId);
			acceptancePtr->SetAccepted(answer == imtauth::CMA_ACCEPTED);

			return acceptancePtr;
		}

		mutable int readCount = 0;
		bool isStoreAvailable = false;
		imtauth::ContractMemberAnswer answer = imtauth::CMA_PENDING;
	};

	TestContractProvider provider;
	imtauth::CContractInfo contract;
	FillInternalContract(contract, "contract", {"A", "B"}, 0, 0);
	const QSet<QByteArray> groups{"G1"};
	QByteArrayList permissions;

	contract.SetPersonalAcceptanceRequired(false);
	QVERIFY(imtauth::ReadMemberPermissions(provider, contract, "member", groups, Day(1), permissions));
	QCOMPARE(permissions, (QByteArrayList{"A", "B"}));
	QCOMPARE(provider.readCount, 0);

	contract.SetPersonalAcceptanceRequired(true);
	QVERIFY(!imtauth::ReadMemberPermissions(provider, contract, "member", groups, Day(1), permissions));
	QVERIFY(permissions.isEmpty());
	QCOMPARE(provider.readCount, 1);

	provider.isStoreAvailable = true;
	QVERIFY(imtauth::ReadMemberPermissions(provider, contract, "member", groups, Day(1), permissions));
	QVERIFY(permissions.isEmpty());
	QCOMPARE(provider.readCount, 2);

	provider.answer = imtauth::CMA_ACCEPTED;
	QVERIFY(imtauth::ReadMemberPermissions(provider, contract, "member", groups, Day(1), permissions));
	QCOMPARE(permissions, (QByteArrayList{"A", "B"}));

	provider.answer = imtauth::CMA_DECLINED;
	QVERIFY(imtauth::ReadMemberPermissions(provider, contract, "member", groups, Day(1), permissions));
	QVERIFY(permissions.isEmpty());
	QCOMPARE(provider.readCount, 4);
}


void CContractTest::testGroupPermissionTimeWindows()
{
	imtauth::CContractInfo contract;
	FillInternalContract(contract, "timed", {"A", "B"}, 0, 2);
	contract.SetPersonalAcceptanceRequired(false);
	contract.SetValidUntil(Day(8));

	auto first = contract.GetAllocations().first();
	first.validUntil = Day(5);
	auto second = first;
	second.allocationId = "timed-G2";
	second.linkId = "XG2";
	second.granteeTenantId = "G2";
	second.permissionIds = {"B", "C", "B"};
	second.validFrom = Day(3);
	second.validUntil = Day(9);
	contract.SetAllocations({first, second});

	const QSet<QByteArray> bothGroups{"G1", "G2"};
	const auto at = [&](const QSet<QByteArray>& groups, const QDateTime& time) {
		return imtauth::GetMemberPermissions(contract, groups, imtauth::CMA_PENDING, time);
	};

	QVERIFY(at(bothGroups, Day(2).addMSecs(-1)).isEmpty());
	QCOMPARE(at(bothGroups, Day(2)), QByteArrayList({"A", "B"}));
	QCOMPARE(at(bothGroups, Day(3).addMSecs(-1)), QByteArrayList({"A", "B"}));
	QCOMPARE(at(bothGroups, Day(3)), QByteArrayList({"A", "B", "C"}));
	QCOMPARE(at({"G1"}, Day(3)), QByteArrayList({"A", "B"}));
	QCOMPARE(at({"G2"}, Day(3)), QByteArrayList({"B", "C"}));
	QVERIFY(at({"G3"}, Day(3)).isEmpty());
	QCOMPARE(at(bothGroups, Day(5).addMSecs(-1)), QByteArrayList({"A", "B", "C"}));
	QCOMPARE(at(bothGroups, Day(5)), QByteArrayList({"B", "C"}));
	QCOMPARE(at(bothGroups, Day(8).addMSecs(-1)), QByteArrayList({"B", "C"}));
	QVERIFY(at(bothGroups, Day(8)).isEmpty());
}


void CContractTest::testGroupOfferRetirement()
{
	imtauth::CContractInfo expires;
	FillInternalContract(expires, "expires", {"A"}, 0, 0);
	expires.SetPersonalAcceptanceRequired(true);
	expires.SetValidUntil(Day(10));
	QVERIFY(!imtauth::ShouldWithdrawGroupContractOffers(expires, Day(10).addMSecs(-1)));
	QVERIFY(imtauth::ShouldWithdrawGroupContractOffers(expires, Day(10)));

	imtauth::CContractInfo ends;
	FillInternalContract(ends, "ends", {"A"}, 0, 0);
	ends.SetPersonalAcceptanceRequired(true);
	SetPartyState(ends, "X", imtauth::IContractInfo::PS_NOTICE_GIVEN, Day(6));
	QVERIFY(!imtauth::ShouldWithdrawGroupContractOffers(ends, Day(6).addMSecs(-1)));
	QVERIFY(imtauth::ShouldWithdrawGroupContractOffers(ends, Day(6)));

	imtauth::CContractInfo replaces;
	FillInternalContract(replaces, "old", {"A"}, 0, 0);
	replaces.SetPersonalAcceptanceRequired(true);
	replaces.SetSupersededBy("replacement");
	replaces.SetSupersededAt(Day(4));
	QVERIFY(!imtauth::ShouldWithdrawGroupContractOffers(replaces, Day(4).addMSecs(-1)));
	QVERIFY(imtauth::ShouldWithdrawGroupContractOffers(replaces, Day(4)));

	expires.SetPersonalAcceptanceRequired(false);
	QVERIFY(!imtauth::ShouldWithdrawGroupContractOffers(expires, Day(10)));
}


void CContractTest::testInternalContract_PartiesOfTheOrganizationOnly()
{
	imtauth::CContractInfo contract;
	FillInternalContract(contract, "rules", {"A"}, 0, 0);

	QVERIFY(imtauth::IsInternalContract(contract));
	QCOMPARE(imtauth::GetContractPartyTenantIds(contract), QByteArrayList({"X"}));
	QCOMPARE(imtauth::GetContractPartyGroupIds(contract), QByteArrayList({"G1", "G2"}));

	// The groups agree by the answers of their users: X alone concludes it
	QCOMPARE(int(imtauth::ComputeContractState(contract, Day(1)).state), int(imtauth::CS_ACTIVE));

	// An organization contract keeps its hash; the terms of an internal one are in its hash
	imtauth::CContractInfo organizationContract;
	FillContract(organizationContract, true);
	const QByteArray organizationHash = imtauth::ComputeContractContentHash(organizationContract);
	organizationContract.SetPersonalAcceptanceRequired(false);
	QCOMPARE(imtauth::ComputeContractContentHash(organizationContract), organizationHash);

	const QByteArray internalHash = imtauth::ComputeContractContentHash(contract);
	contract.SetPersonalAcceptanceRequired(false);
	QVERIFY(imtauth::ComputeContractContentHash(contract) != internalHash);
}


// Content hash

void CContractTest::testContentHash_IgnoresOrderAndProgress()
{
	imtauth::CContractInfo contract;
	FillContract(contract, false);
	const QByteArray hash = imtauth::ComputeContractContentHash(contract);
	QCOMPARE(hash.size(), 64);

	// The parties in another order, their states and signatures: the same terms
	imtauth::CContractInfo reordered;
	FillContract(reordered, true);
	imtauth::IContractInfo::Parties parties = reordered.GetParties();
	std::reverse(parties.begin(), parties.end());
	imtauth::IContractInfo::Signature signature;
	signature.userId = "user";
	signature.signedAt = s_start;
	parties[0].signatures = {signature};
	reordered.SetParties(parties);
	QCOMPARE(imtauth::ComputeContractContentHash(reordered), hash);

	// A replaced file and a file attached after the conclusion are no terms
	imtauth::IContractInfo::Attachment copy;
	copy.attachmentId = "copy";
	copy.addedAt = Day(1);
	copy.contentHash = "1111";
	imtauth::IContractInfo::Attachment replaced;
	replaced.attachmentId = "old";
	replaced.addedAt = Day(-1);
	replaced.contentHash = "2222";
	replaced.isReplaced = true;
	reordered.SetAttachments({copy, replaced});
	QCOMPARE(imtauth::ComputeContractContentHash(reordered), hash);

	// The permissions a party gives are its own decision, not a term
	imtauth::IContractInfo::Allocation allocation;
	allocation.allocationId = "allocation";
	allocation.linkId = "AB";
	allocation.grantorTenantId = "A";
	allocation.granteeTenantId = "B";

	allocation.permissionIds = {"Read"};
	reordered.SetAllocations({allocation});
	QCOMPARE(imtauth::ComputeContractContentHash(reordered), hash);
}


void CContractTest::testContentHash_FollowsTheTerms()
{
	imtauth::CContractInfo contract;
	FillContract(contract, false);
	const QByteArray hash = imtauth::ComputeContractContentHash(contract);

	imtauth::CContractInfo changed;
	FillContract(changed, false);
	changed.SetTerms("Other terms");
	QVERIFY(imtauth::ComputeContractContentHash(changed) != hash);

	FillContract(changed, false);
	imtauth::IContractInfo::Links links = changed.GetLinks();
	links[0].isSharingAllowed = !links[0].isSharingAllowed;
	changed.SetLinks(links);
	QVERIFY(imtauth::ComputeContractContentHash(changed) != hash);

	FillContract(changed, false);
	imtauth::IContractInfo::Attachment text;
	text.attachmentId = "text";
	text.contentHash = "3333";
	changed.SetAttachments({text});
	const QByteArray textHash = imtauth::ComputeContractContentHash(changed);
	QVERIFY(textHash != hash);
	text.contentHash = "4444";
	changed.SetAttachments({text});
	QVERIFY(imtauth::ComputeContractContentHash(changed) != textHash);
}


// Serialization

void CContractTest::testContractInfo_SerializeRoundTrip()
{
	imtauth::CContractInfo source;
	FillContract(source, true);
	source.SetProductId("ProLife");
	source.SetTermDays(365);
	source.SetAutoRenew(true);
	source.SetRenewalPeriodDays(365);

	imtauth::IContractInfo::Allocation allocation;
	allocation.allocationId = "allocation";
	allocation.linkId = "AB";
	allocation.grantorTenantId = "A";
	allocation.granteeTenantId = "B";
	allocation.templateRoleId = "subscriber";
	allocation.permissionIds = {"Read", "Write"};
	source.SetAllocations({allocation});

	imtauth::IContractInfo::Reference reference;
	reference.contractId = "framework";
	reference.type = imtauth::IContractInfo::RT_FRAMEWORK;
	source.SetReferences({reference});

	iser::CMemoryWriteArchive writeArchive;
	QVERIFY(source.Serialize(writeArchive));

	imtauth::CContractInfo target;
	iser::CMemoryReadArchive readArchive(writeArchive.GetBuffer(), writeArchive.GetBufferSize());
	QVERIFY(target.Serialize(readArchive));
	QVERIFY(target.IsEqual(source));
	QCOMPARE(target.GetProductId(), QByteArray("ProLife"));
	imtauth::CContractInfo copied;
	QVERIFY(copied.CopyFrom(source));
	QCOMPARE(copied.GetProductId(), QByteArray("ProLife"));
	copied.SetProductId("Puma");
	QVERIFY(!copied.IsEqual(source));
	QCOMPARE(imtauth::ComputeContractContentHash(copied), imtauth::ComputeContractContentHash(source));
	QCOMPARE(target.GetAllocations().first().permissionIds, QByteArrayList({"Read", "Write"}));
	QCOMPARE(target.GetAllocations().first().templateRoleId, QByteArray("subscriber"));
	QCOMPARE(int(target.GetReferences().first().type), int(imtauth::IContractInfo::RT_FRAMEWORK));
	QCOMPARE(imtauth::ComputeContractContentHash(target), imtauth::ComputeContractContentHash(source));
}


void CContractTest::testContractTypeInfo_SerializeRoundTrip()
{
	imtauth::CContractTypeInfo source;
	source.SetTypeId("supply");
	source.SetName("Supply");
	source.SetLinkScheme(imtauth::IContractTypeInfo::LS_STAR);
	source.SetStarRoleId("customer");
	source.SetTermDays(365);

	imtauth::IContractInfo::RoleSlot slot;
	slot.roleId = "supplier";
	slot.minCount = 1;
	slot.maxCount = 2;
	source.SetRoleSlots({slot});

	imtauth::IContractTypeInfo::AllocationTemplate allocationTemplate;
	allocationTemplate.grantorRoleId = "supplier";
	allocationTemplate.granteeRoleId = "customer";

	allocationTemplate.permissionIds = {"Read", "Write"};
	source.SetAllocationTemplates({allocationTemplate});

	iser::CMemoryWriteArchive writeArchive;
	QVERIFY(source.Serialize(writeArchive));

	imtauth::CContractTypeInfo target;
	iser::CMemoryReadArchive readArchive(writeArchive.GetBuffer(), writeArchive.GetBufferSize());
	QVERIFY(target.Serialize(readArchive));
	QVERIFY(target.IsEqual(source));
	QCOMPARE(int(target.GetLinkScheme()), int(imtauth::IContractTypeInfo::LS_STAR));
	QCOMPARE(target.GetAllocationTemplates().first().permissionIds, QByteArrayList({"Read", "Write"}));
}


void CContractTest::testContractEventInfo_SerializeRoundTrip()
{
	imtauth::CContractEventInfo source;
	source.SetEventId("event");
	source.SetContractId("contract");
	source.SetEventType(imtauth::IContractEventInfo::ET_SIGNED);
	source.SetUserName("Ann");
	source.SetTime(s_start);
	source.SetRevision(3);
	source.SetPrivate(true);

	iser::CMemoryWriteArchive writeArchive;
	QVERIFY(source.Serialize(writeArchive));

	imtauth::CContractEventInfo target;
	iser::CMemoryReadArchive readArchive(writeArchive.GetBuffer(), writeArchive.GetBufferSize());
	QVERIFY(target.Serialize(readArchive));
	QVERIFY(target.IsEqual(source));
	QCOMPARE(int(target.GetEventType()), int(imtauth::IContractEventInfo::ET_SIGNED));
	QCOMPARE(target.GetTime(), s_start);
}


void CContractTest::testStoredJson_WithoutTheNewFieldsIsRead()
{
	imtauth::CContractInfo contract;
	FillContract(contract, true);
	imtauth::IContractInfo::Allocation allocation;
	allocation.allocationId = "allocation";
	allocation.linkId = "AB";
	allocation.grantorTenantId = "A";
	allocation.granteeTenantId = "B";
	allocation.templateRoleId = "subscriber";
	allocation.permissionIds = {"Read"};
	contract.SetAllocations({allocation});

	imtauth::CContractInfo readContract;
	QVERIFY(ReadWithoutKey(contract, "TemplateRoleId", readContract));
	QCOMPARE(readContract.GetAllocations().size(), 1);
	QVERIFY(readContract.GetAllocations().first().templateRoleId.isEmpty());
	QCOMPARE(readContract.GetAllocations().first().permissionIds, QByteArrayList({"Read"}));

	imtauth::CPartyRoleInfo role;
	role.SetRoleId("subscriber");
	role.SetTemplateProductId("ProLife");
	role.SetGrantedRoleIds({"operator"});
	role.SetTemplateAutoGiven(true);

	imtauth::CPartyRoleInfo readRole;
	QVERIFY(ReadWithoutKey(role, "IsTemplateAutoGiven", readRole));
	QVERIFY(!readRole.IsTemplateAutoGiven());
	QCOMPARE(readRole.GetGrantedRoleIds(), QByteArrayList({"operator"}));

	// A role stored before the template gave roles has none
	QVERIFY(ReadWithoutKey(role, "GrantedRoleIds", readRole));
	QVERIFY(readRole.GetGrantedRoleIds().isEmpty());
	QVERIFY(readRole.IsTemplateAutoGiven());

	// Stored with the fields they are read back
	QVERIFY(ReadWithoutKey(role, QString(), readRole));
	QVERIFY(readRole.IsEqual(role));
}


void CContractTest::testStoredJson_PartyWithoutKindIsAnOrganization()
{
	imtauth::CContractInfo contract;
	FillInternalContract(contract, "rules", {"A"}, 0, 0);
	contract.SetPersonalAcceptanceRequired(false);
	contract.SetTransitionPeriodDays(7);
	imtauth::IContractInfo::Parties parties = contract.GetParties();
	parties[0].state = imtauth::IContractInfo::PS_NOTICE_GIVEN;
	parties[0].withdrawAt = Day(10);
	parties[0].frameworkEndAt = Day(5);
	contract.SetParties(parties);
	contract.SetPendingEndTenantIds({"A", "B"});

	// Stored with the fields they are read back
	imtauth::CContractInfo readContract;
	QVERIFY(ReadWithoutKey(contract, QString(), readContract));
	QVERIFY(readContract.IsEqual(contract));

	// A contract stored before the internal contracts has organizations only
	QVERIFY(ReadWithoutKey(contract, "Kind", readContract));
	QCOMPARE(readContract.GetParties().size(), 3);
	QVERIFY(!imtauth::IsInternalContract(readContract));

	// A party stored before the ends of framework contracts leaves by its own notice only
	QCOMPARE(imtauth::GetPartyLeaveTime(readContract.GetParties()[0]), Day(5));
	QVERIFY(ReadWithoutKey(contract, "FrameworkEndAt", readContract));
	QCOMPARE(imtauth::GetPartyLeaveTime(readContract.GetParties()[0]), Day(10));

	// Nothing waits in a contract stored before
	QCOMPARE(readContract.GetPendingEndTenantIds(), QByteArrayList({"A", "B"}));
	QVERIFY(ReadWithoutKey(contract, "PendingEndTenantIds", readContract));
	QVERIFY(readContract.GetPendingEndTenantIds().isEmpty());

	QVERIFY(ReadWithoutKey(contract, "PersonalAcceptanceRequired", readContract));
	QVERIFY(readContract.IsPersonalAcceptanceRequired());
	QCOMPARE(readContract.GetTransitionPeriodDays(), 7);

	QVERIFY(ReadWithoutKey(contract, "TransitionPeriodDays", readContract));
	QCOMPARE(readContract.GetTransitionPeriodDays(), 30);
	QVERIFY(!readContract.IsPersonalAcceptanceRequired());
}


I_ADD_TEST(CContractTest);


