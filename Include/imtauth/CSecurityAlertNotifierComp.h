// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QDateTime>
#include <QtCore/QHash>
#include <QtCore/QList>
#include <QtCore/QMutex>
#include <QtCore/QTimer>

// ACF includes
#include <ilog/TLoggerCompWrap.h>
#include <iprm/ITextParam.h>

// ACF-Solutions includes
#include <imeas/INumericValue.h>

// ImtCore includes
#include <imtauth/ISecurityAuditLog.h>
#include <imtmail/ISmtpClient.h>
#include <imtmail/ISmtpMessageCreator.h>


namespace imtauth
{


/**
	Tells the security officer by e-mail about signs of an attack. It gets the events of the security audit trail
	(reference SecurityAlertNotifier of CSecurityAuditLogComp) and picks:
	- an account locked after too many wrong passwords or codes;
	- an account that signs in unusually often: MaxSignIns successful sign-ins within SignInPeriod;
	- every critical event, such as a stolen refresh token.

	The first alert is sent at once. Further ones are collected and sent together, at most one letter per MailInterval,
	so an attack on many accounts does not flood the mailbox. Without a recipient nothing is collected.

	Events come from any thread. They are only noted there; the letters are sent by a timer in the thread the component
	was created in, so the component must be created at the start of the server (ComponentsToInitialize).

	\ingroup Authentication
*/
class CSecurityAlertNotifierComp:
			public ilog::CLoggerComponentBase,
			virtual public ISecurityAuditLog
{
public:
	typedef ilog::CLoggerComponentBase BaseClass;

	I_BEGIN_COMPONENT(CSecurityAlertNotifierComp);
		I_REGISTER_INTERFACE(ISecurityAuditLog);
		I_ASSIGN(m_smtpClientCompPtr, "SmtpClient", "SMTP client", true, "SmtpClient");
		I_ASSIGN(m_smtpMessageCreatorCompPtr, "SmtpMessageCreator", "SMTP message creator", true, "SmtpMessageCreator");
		I_ASSIGN(m_recipientsParamCompPtr, "RecipientsParam", "E-mail addresses of the security officers, separated by commas, a setting of the server; empty: no alerts", true, "RecipientsParam");
		I_ASSIGN(m_maxSignInsAttrPtr, "MaxSignIns", "Successful sign-ins of one account within SignInPeriod that are reported (0 = off)", true, 10);
		I_ASSIGN(m_maxSignInsParamCompPtr, "MaxSignInsParam", "Successful sign-ins of one account that are reported, a setting of the server; MaxSignIns when unset", false, "MaxSignInsParam");
		I_ASSIGN(m_signInPeriodAttrPtr, "SignInPeriod", "Period in seconds the sign-ins of an account are counted in", true, 10 * 60);
		I_ASSIGN(m_mailIntervalAttrPtr, "MailInterval", "Shortest time in seconds between two letters", true, 10 * 60);
		I_ASSIGN(m_checkIntervalAttrPtr, "CheckInterval", "Time in milliseconds between two looks for alerts to send", true, 5000);
		I_ASSIGN(m_subjectAttrPtr, "Subject", "Subject of the letter", true, "Security alert");
		I_ASSIGN(m_introductionAttrPtr, "Introduction", "Text above the list of the alerts", true, "The server noticed the following security events. The times are in UTC.");
	I_END_COMPONENT;

	// reimplemented (ISecurityAuditLog)
	virtual void ReportSecurityEvent(const Event& event) const override;

protected:
	// reimplemented (icomp::CComponentBase)
	virtual void OnComponentCreated() override;
	virtual void OnComponentDestroyed() override;

private:
	/// Equal events of one account are one line of the letter
	struct Alert
	{
		QString text;
		QByteArray accountId;
		QByteArray productId;
		int count = 0;
		QDateTime firstTime;
		QDateTime lastTime;
	};

	QStringList GetRecipients() const;
	int GetMaxSignIns() const;
	/**
		Count a successful sign-in.
		\return \c true if the account reached the limit; its sign-ins are then counted from the beginning.
	*/
	bool IsSignInTooFrequent(const QByteArray& accountId, const QDateTime& time) const;
	void AddAlert(const QString& text, const Event& event, const QDateTime& time) const;
	void SendAlerts();
	void ForgetOldSignIns(const QDateTime& time);
	QString CreateBody(const QList<Alert>& alerts, int omittedCount) const;

private:
	I_REF(imtmail::ISmtpClient, m_smtpClientCompPtr);
	I_REF(imtmail::ISmtpMessageCreator, m_smtpMessageCreatorCompPtr);
	I_REF(iprm::ITextParam, m_recipientsParamCompPtr);
	I_ATTR(int, m_maxSignInsAttrPtr);
	I_REF(imeas::INumericValue, m_maxSignInsParamCompPtr);
	I_ATTR(int, m_signInPeriodAttrPtr);
	I_ATTR(int, m_mailIntervalAttrPtr);
	I_ATTR(int, m_checkIntervalAttrPtr);
	I_TEXTATTR(m_subjectAttrPtr);
	I_TEXTATTR(m_introductionAttrPtr);

	QTimer m_timer;
	QDateTime m_lastMailTime;

	mutable QMutex m_mutex;
	mutable QList<Alert> m_alerts;
	/// Alerts beyond the longest letter
	mutable int m_omittedAlertCount = 0;
	/// Account -> times of its successful sign-ins, in seconds since epoch
	mutable QHash<QByteArray, QList<qint64>> m_signInTimes;
};


} // namespace imtauth


