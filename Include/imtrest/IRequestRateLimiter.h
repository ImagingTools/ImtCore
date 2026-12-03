// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QByteArray>

// ACF includes
#include <istd/IPolymorphic.h>


namespace imtrest
{


/**
	Limit of the requests of a client (mostly its IP address) within a time window, shared by all workers of a server.

	\ingroup Rest
*/
class IRequestRateLimiter: virtual public istd::IPolymorphic
{
public:
	enum Bucket
	{
		/// Every request
		B_GENERAL,
		/// Requests of sign-in, second factor, password recovery and registration
		B_SENSITIVE
	};

	/**
		Count a request of a client and tell whether it is within the limit.
		\param retryAfterSecs	Seconds until the client may send again, if the request is refused.
	*/
	virtual bool AcceptRequest(const QByteArray& clientKey, Bucket bucket, qint64& retryAfterSecs) = 0;
};


} // namespace imtrest


