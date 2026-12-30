// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauth/CContractReminderComp.h>


// ImtCore includes
#include <imtauth/ContractState.h>


namespace imtauth
{


namespace
{


// The first check soon after the start, not during it
const int s_firstCheckDelay = 60 * 1000;

// The contracts read at once: every renewing contract is checked
constexpr int s_contractPortionSize = 200;


} // anonymous namespace


// protected methods

// reimplemented (icomp::CComponentBase)

void CContractReminderComp::OnComponentCreated()
{
	BaseClass::OnComponentCreated();

	QObject::connect(&m_timer, &QTimer::timeout, [this](){
		m_timer.setInterval(qMax(1, *m_checkIntervalHoursAttrPtr) * 60 * 60 * 1000);

		RemindParties();
	});

	m_timer.start(s_firstCheckDelay);

	QObject::connect(&m_timeChangesTimer, &QTimer::timeout, [this](){
		AnnounceTimeChanges();

		if (!m_frameworkTimer.isActive()){
			m_frameworkTimer.start(0);
		}
	});

	// Portion by portion, so everything else goes on in between
	m_frameworkTimer.setSingleShot(true);
	QObject::connect(&m_frameworkTimer, &QTimer::timeout, [this](){
		if (m_contractManagerCompPtr->ChangeNextContractsUnderFrameworks()){
			m_frameworkTimer.start(0);
		}
	});

	m_announcedUntil = QDateTime::currentDateTimeUtc();
	m_timeChangesTimer.start(qMax(1, *m_timeChangesIntervalAttrPtr) * 1000);
}


void CContractReminderComp::OnComponentDestroyed()
{
	m_timer.stop();
	m_timeChangesTimer.stop();
	m_frameworkTimer.stop();

	BaseClass::OnComponentDestroyed();
}


// private methods

void CContractReminderComp::AnnounceTimeChanges()
{
	const QDateTime now = QDateTime::currentDateTimeUtc();
	if (now <= m_announcedUntil){
		return;
	}

	if (m_contractManagerCompPtr->AnnounceTimeChanges(m_announcedUntil, now)){
		m_announcedUntil = now;
	}
}


void CContractReminderComp::RemindParties()
{
	const QDateTime now = QDateTime::currentDateTimeUtc();
	bool isComplete = true;
	QByteArray cursor;
	do{
		const QByteArray previousCursor = cursor;
		bool isRead = false;
		const ContractInfoList contracts = m_contractManagerCompPtr->GetContractsEndingWithin(*m_maxReminderDaysAttrPtr, cursor, s_contractPortionSize, &isRead);
		isComplete = isComplete && isRead;

		for (const IContractInfoSharedPtr& contractPtr : contracts){
			for (const IContractInfo::Party& party : contractPtr->GetParties()){
				// The users of a group are reminded to answer, not to sign
				if (party.kind == IContractInfo::PK_ORGANIZATION){
					RemindParty(*contractPtr, party, now);
				}
			}
		}

		// A selection that does not follow the cursor would give the same portion again
		if (!cursor.isEmpty() && cursor <= previousCursor){
			isComplete = false;

			break;
		}
	} while (!cursor.isEmpty());

	if (!isComplete){
		SendWarningMessage(0, QStringLiteral("The contracts could not be read completely: some parties are reminded with the next check"), "CContractReminderComp");
	}
}


void CContractReminderComp::RemindParty(const IContractInfo& contract, const IContractInfo::Party& party, const QDateTime& now)
{
	const ContractStateInfo stateInfo = ComputeContractState(contract, now);

	QList<QPair<QByteArray, QDateTime>> dates;
	if (stateInfo.state == CS_ACTIVE && IsPartyBoundAt(contract, party, now)){
		// A refusal of any party ends a renewing contract with the period it allows
		bool isRenewalRefused = false;
		for (const IContractInfo::Party& otherParty : contract.GetParties()){
			isRenewalRefused = isRenewalRefused || otherParty.nonRenewalNoticeAt.isValid();
		}

		const bool isRenewing = contract.IsAutoRenew() && !isRenewalRefused;

		// The end that is known: a notice, a term that is not renewed or a refused renewal
		dates.append({QByteArrayLiteral("end"), stateInfo.endsAt.isValid() ? stateInfo.endsAt : (isRenewing ? QDateTime() : stateInfo.periodEnd)});

		// The last day to refuse a renewal that still comes
		if (isRenewing && !stateInfo.endsAt.isValid() && stateInfo.periodEnd.isValid() && contract.GetRenewalNoticeDays() > 0){
			dates.append({QByteArrayLiteral("renewal"), stateInfo.periodEnd.addDays(-contract.GetRenewalNoticeDays())});
		}
	}

	bool hasComingDate = false;
	for (const QPair<QByteArray, QDateTime>& date : std::as_const(dates)){
		hasComingDate = hasComingDate || (date.second.isValid() && date.second > now && date.second <= now.addDays(*m_maxReminderDaysAttrPtr));
	}

	if (!hasComingDate){
		return;
	}

	IContractPartyPrivateInfoUniquePtr privateInfoPtr = m_contractManagerCompPtr->GetPrivateInfo(contract.GetContractId(), party.tenantId);
	if (!privateInfoPtr.IsValid()){
		return;
	}

	const int chosenDays = privateInfoPtr->GetReminderDays();
	const int reminderDays = qMin((chosenDays > 0) ? chosenDays : *m_defaultReminderDaysAttrPtr, *m_maxReminderDaysAttrPtr);
	for (const QPair<QByteArray, QDateTime>& date : std::as_const(dates)){
		RemindOfDate(contract, party.tenantId, date.first, date.second, reminderDays, now);
	}
}


void CContractReminderComp::RemindOfDate(
			const IContractInfo& contract,
			const QByteArray& tenantId,
			const QByteArray& kind,
			const QDateTime& date,
			int reminderDays,
			const QDateTime& now)
{
	if (!date.isValid() || now >= date || now < date.addDays(-reminderDays)){
		return;
	}

	const QByteArray reminderKey = kind + QByteArrayLiteral(":") + date.toUTC().toString(Qt::ISODate).toUtf8();
	m_contractManagerCompPtr->RecordReminder(contract.GetContractId(), tenantId, reminderKey);
}


} // namespace imtauth


