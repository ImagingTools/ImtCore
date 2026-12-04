// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QHash>
#include <QtCore/QMutex>

// ACF includes
#include <ilog/TLoggerCompWrap.h>
#include <iprm/IEnableableParam.h>

// ImtCore includes
#include <imtrest/IRequestRateLimiter.h>


namespace imtrest
{


/**
	Fixed-window limit per client and bucket, kept in memory.
	The number of tracked clients is bounded: when the table is full, the windows that ended are dropped; if it is still
	full, a new client is refused in the sensitive bucket and accepted in the general one, so a flood of addresses can
	neither grow the memory nor open the sign-in. The table is scanned again only when its earliest window can have
	ended, so a flood while it is full does not scan it for each request.

	\ingroup Rest
*/
class CRequestRateLimiterComp:
			public ilog::CLoggerComponentBase,
			virtual public IRequestRateLimiter
{
public:
	typedef ilog::CLoggerComponentBase BaseClass;

	I_BEGIN_COMPONENT(CRequestRateLimiterComp);
		I_REGISTER_INTERFACE(IRequestRateLimiter);
		I_ASSIGN(m_generalLimitAttrPtr, "GeneralLimit", "Requests of a client per window, all requests (0 - no limit)", true, 600);
		I_ASSIGN(m_sensitiveLimitAttrPtr, "SensitiveLimit", "Sign-in and similar requests of a client per window (0 - no limit)", true, 10);
		I_ASSIGN(m_windowSecsAttrPtr, "WindowSecs", "Length of the window in seconds", true, 60);
		I_ASSIGN(m_maxClientsAttrPtr, "MaxClients", "Clients tracked at most", true, 100000);
		I_ASSIGN(m_enabledAttrPtr, "Enabled", "Limit on; used when EnabledParam is not set", true, false);
		I_ASSIGN(m_enabledParamCompPtr, "EnabledParam", "Switches the limit on or off, a setting; takes precedence over Enabled", false, "EnabledParam");
	I_END_COMPONENT;

	CRequestRateLimiterComp();

	// reimplemented (IRequestRateLimiter)
	virtual bool AcceptRequest(const QByteArray& clientKey, Bucket bucket, qint64& retryAfterSecs) override;

	/**
		Current time in seconds; a test may replace it.
	*/
	virtual qint64 GetCurrentSecsSinceEpoch() const;

private:
	struct Window
	{
		qint64 startTime = 0;
		int count = 0;
	};

	void DropEndedWindows(qint64 now);
	void UpdateNextEndTime(qint64 endTime);

	I_ATTR(int, m_generalLimitAttrPtr);
	I_ATTR(int, m_sensitiveLimitAttrPtr);
	I_ATTR(int, m_windowSecsAttrPtr);
	I_ATTR(int, m_maxClientsAttrPtr);
	I_ATTR(bool, m_enabledAttrPtr);
	I_REF(iprm::IEnableableParam, m_enabledParamCompPtr);

	QMutex m_mutex;
	QHash<QByteArray, Window> m_windows;
	qint64 m_lastWarningTime;

	/// Earliest time at which a tracked window can have ended (not later than the real one)
	qint64 m_nextEndTime;
};


} // namespace imtrest


