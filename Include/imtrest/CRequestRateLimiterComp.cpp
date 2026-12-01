// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtrest/CRequestRateLimiterComp.h>


// Qt includes
#include <QtCore/QDateTime>


namespace imtrest
{


// public methods

CRequestRateLimiterComp::CRequestRateLimiterComp()
	:m_lastWarningTime(0)
{
}


// reimplemented (IRequestRateLimiter)

bool CRequestRateLimiterComp::AcceptRequest(const QByteArray& clientKey, Bucket bucket, qint64& retryAfterSecs)
{
	retryAfterSecs = 0;

	if (m_enabledParamCompPtr.IsValid() && !m_enabledParamCompPtr->IsEnabled()){
		return true;
	}

	const int limit = (bucket == B_SENSITIVE) ? *m_sensitiveLimitAttrPtr : *m_generalLimitAttrPtr;
	if (limit <= 0){
		return true;
	}

	const qint64 windowSecs = qMax(1, *m_windowSecsAttrPtr);
	const qint64 now = GetCurrentTime();
	const QByteArray key = QByteArray::number(int(bucket)) + ':' + clientKey;

	QMutexLocker locker(&m_mutex);

	auto iter = m_windows.find(key);
	if (iter == m_windows.end()){
		if (m_windows.size() >= qMax(1, *m_maxClientsAttrPtr)){
			DropEndedWindows(now);
		}

		if (m_windows.size() >= qMax(1, *m_maxClientsAttrPtr)){
			if (now - m_lastWarningTime >= windowSecs){
				m_lastWarningTime = now;
				locker.unlock();
				SendWarningMessage(0, QStringLiteral("Too many clients for the request limit; sensitive requests of new clients are refused"), "CRequestRateLimiterComp");
				locker.relock();
			}

			retryAfterSecs = windowSecs;

			return bucket != B_SENSITIVE;
		}

		iter = m_windows.insert(key, Window());
	}

	Window& window = iter.value();
	if (now - window.startTime >= windowSecs || now < window.startTime){
		window.startTime = now;
		window.count = 0;
	}

	if (window.count >= limit){
		retryAfterSecs = qMax<qint64>(1, window.startTime + windowSecs - now);

		return false;
	}

	++window.count;

	return true;
}


qint64 CRequestRateLimiterComp::GetCurrentTime() const
{
	return QDateTime::currentSecsSinceEpoch();
}


// private methods

void CRequestRateLimiterComp::DropEndedWindows(qint64 now)
{
	const qint64 windowSecs = qMax(1, *m_windowSecsAttrPtr);
	for (auto iter = m_windows.begin(); iter != m_windows.end();){
		if (now - iter.value().startTime >= windowSecs){
			iter = m_windows.erase(iter);
		}
		else{
			++iter;
		}
	}
}


} // namespace imtrest


