// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauth/CSecurityAlertNotifierComp.h>


// Qt includes
#include <QtCore/QRegularExpression>
#include <QtCore/QStringList>

// ImtCore includes
#include <imtauth/CSecurityAuditLogComp.h>
#include <imtauth/SecurityAudit.h>


namespace imtauth
{


namespace
{


// Lines of one letter; the audit trail has every event
constexpr int s_maxAlerts = 100;

// Whoever fails to sign in chooses the name in the letter, so it gets no room for a text of his own
constexpr int s_maxAccountLength = 64;


} // anonymous namespace


// public methods

// reimplemented (ISecurityAuditLog)

void CSecurityAlertNotifierComp::ReportSecurityEvent(const Event& event) const
{
	const bool isSignIn = event.eventId == SecurityAuditEvents::s_signIn && event.outcome == O_SUCCESS;
	const bool isLocked = event.eventId == SecurityAuditEvents::s_accountLocked;
	const bool isCritical = GetSecurityEventSeverity(event) == S_CRITICAL;
	if ((!isSignIn && !isLocked && !isCritical) || GetRecipients().isEmpty()){
		return;
	}

	const QDateTime time = QDateTime::currentDateTimeUtc();

	QMutexLocker locker(&m_mutex);

	if (isLocked){
		AddAlert(QStringLiteral("Account locked after too many invalid sign-in attempts"), event, time);
	}
	else if (isCritical){
		AddAlert(QStringLiteral("Critical event %1 (%2)").arg(QString::fromUtf8(event.eventId), event.details), event, time);
	}
	else if (IsSignInTooFrequent(event.subjectId, time)){
		AddAlert(QStringLiteral("Unusually frequent sign-ins"), event, time);
	}
}


// protected methods

// reimplemented (icomp::CComponentBase)

void CSecurityAlertNotifierComp::OnComponentCreated()
{
	BaseClass::OnComponentCreated();

	QObject::connect(&m_timer, &QTimer::timeout, [this](){
		SendAlerts();
	});

	m_timer.start(qMax(1, *m_checkIntervalAttrPtr));
}


void CSecurityAlertNotifierComp::OnComponentDestroyed()
{
	m_timer.stop();

	BaseClass::OnComponentDestroyed();
}


// private methods

QStringList CSecurityAlertNotifierComp::GetRecipients() const
{
	static const QRegularExpression separators(QStringLiteral("[,;\\s]+"));

	QStringList retVal;
	if (m_recipientsParamCompPtr.IsValid()){
		for (const QString& address : m_recipientsParamCompPtr->GetText().split(separators, Qt::SkipEmptyParts)){
			if (address.contains(QLatin1Char('@'))){
				retVal << address;
			}
		}
	}

	return retVal;
}


int CSecurityAlertNotifierComp::GetMaxSignIns() const
{
	if (m_maxSignInsParamCompPtr.IsValid()){
		const imath::CVarVector values = m_maxSignInsParamCompPtr->GetValues();
		if (values.GetElementsCount() > 0){
			return qRound(values[0]);
		}
	}

	return *m_maxSignInsAttrPtr;
}


bool CSecurityAlertNotifierComp::IsSignInTooFrequent(const QByteArray& accountId, const QDateTime& time) const
{
	const int maxSignIns = GetMaxSignIns();
	if (maxSignIns <= 0 || accountId.isEmpty()){
		return false;
	}

	const qint64 now = time.toSecsSinceEpoch();
	const qint64 periodStart = now - *m_signInPeriodAttrPtr;

	QList<qint64>& signInTimes = m_signInTimes[accountId];
	while (!signInTimes.isEmpty() && signInTimes.first() < periodStart){
		signInTimes.removeFirst();
	}

	signInTimes.append(now);
	if (signInTimes.size() < maxSignIns){
		return false;
	}

	m_signInTimes.remove(accountId);

	return true;
}


void CSecurityAlertNotifierComp::AddAlert(const QString& text, const Event& event, const QDateTime& time) const
{
	for (Alert& alert : m_alerts){
		if (alert.accountId == event.subjectId && alert.productId == event.productId && alert.text == text){
			++alert.count;
			alert.lastTime = time;

			return;
		}
	}

	if (m_alerts.size() >= s_maxAlerts){
		++m_omittedAlertCount;

		return;
	}

	Alert alert;
	alert.text = text;
	alert.accountId = event.subjectId;
	alert.productId = event.productId;
	alert.count = 1;
	alert.firstTime = time;
	alert.lastTime = time;
	m_alerts.append(alert);
}


void CSecurityAlertNotifierComp::SendAlerts()
{
	const QDateTime now = QDateTime::currentDateTimeUtc();

	ForgetOldSignIns(now);

	if (m_lastMailTime.isValid() && m_lastMailTime.secsTo(now) < *m_mailIntervalAttrPtr){
		return;
	}

	QList<Alert> alerts;
	int omittedCount = 0;
	{
		QMutexLocker locker(&m_mutex);

		alerts.swap(m_alerts);
		std::swap(omittedCount, m_omittedAlertCount);
	}

	if (alerts.isEmpty()){
		return;
	}

	m_lastMailTime = now;

	if (!m_smtpClientCompPtr.IsValid() || !m_smtpMessageCreatorCompPtr.IsValid()){
		SendErrorMessage(0, QStringLiteral("A security alert could not be sent: no mail client is set"), "CSecurityAlertNotifierComp");

		return;
	}

	const QString body = CreateBody(alerts, omittedCount);
	for (const QString& recipient : GetRecipients()){
		istd::TDelPtr<imtmail::ISmtpMessage> messagePtr = m_smtpMessageCreatorCompPtr->CreateMessage();
		bool isSent = messagePtr.IsValid();
		if (isSent){
			messagePtr->SetSubject(*m_subjectAttrPtr);
			messagePtr->SetBody(body);
			messagePtr->SetTo(recipient);

			isSent = m_smtpClientCompPtr->SendEmail(*messagePtr);
		}

		if (!isSent){
			SendErrorMessage(0, QStringLiteral("A security alert could not be sent"), "CSecurityAlertNotifierComp");
		}
	}
}


void CSecurityAlertNotifierComp::ForgetOldSignIns(const QDateTime& time)
{
	const qint64 periodStart = time.toSecsSinceEpoch() - *m_signInPeriodAttrPtr;

	QMutexLocker locker(&m_mutex);

	m_signInTimes.removeIf([periodStart](QHash<QByteArray, QList<qint64>>::iterator iter){
		return iter.value().isEmpty() || iter.value().last() < periodStart;
	});
}


QString CSecurityAlertNotifierComp::CreateBody(const QList<Alert>& alerts, int omittedCount) const
{
	const QString timeFormat = QStringLiteral("yyyy-MM-dd HH:mm:ss");

	QStringList lines;
	lines << *m_introductionAttrPtr << QString();

	for (const Alert& alert : alerts){
		QString line = QStringLiteral("%1  %2").arg(
					alert.firstTime.toString(timeFormat),
					CSecurityAuditLogComp::SanitizeText(alert.text, CSecurityAuditLogComp::MAX_FIELD_LENGTH));
		if (!alert.accountId.isEmpty()){
			line += QStringLiteral("; account: \"%1\"").arg(CSecurityAuditLogComp::SanitizeText(QString::fromUtf8(alert.accountId), s_maxAccountLength));
		}

		if (!alert.productId.isEmpty()){
			line += QStringLiteral("; product: %1").arg(CSecurityAuditLogComp::SanitizeText(QString::fromUtf8(alert.productId), s_maxAccountLength));
		}

		if (alert.count > 1){
			line += QStringLiteral("; %1 times, last at %2").arg(alert.count).arg(alert.lastTime.toString(timeFormat));
		}

		lines << line;
	}

	if (omittedCount > 0){
		lines << QString() << QStringLiteral("%1 further alerts are not listed.").arg(omittedCount);
	}

	lines << QString() << QStringLiteral("See the security audit trail of the server for all events.");

	return lines.join(QLatin1Char('\n'));
}


} // namespace imtauth


