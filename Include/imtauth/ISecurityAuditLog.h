// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QByteArray>
#include <QtCore/QString>

// ACF includes
#include <istd/IPolymorphic.h>


namespace imtauth
{


/**
	Trail of security relevant events: sign-ins, lockouts, tokens, password and rights changes, configuration changes.
	An event carries identifiers and a short text, never a password, a token or a hash.

	\ingroup Authentication
*/
class ISecurityAuditLog: virtual public istd::IPolymorphic
{
public:
	enum Outcome
	{
		O_SUCCESS,
		O_FAILURE
	};

	struct Event
	{
		/// Kind of the event, one of the IDs in SecurityAuditEvents
		QByteArray eventId;
		Outcome outcome = O_SUCCESS;
		/// Who acted: login or ID of the user, empty if unknown
		QByteArray actorId;
		/// What the event is about: login of the affected account, ID of a token, role or setting
		QByteArray subjectId;
		/// Product the request was made for, if any
		QByteArray productId;
		/// Short text for a reader, without secrets
		QString details;
	};

	virtual void ReportSecurityEvent(const Event& event) const = 0;
};


} // namespace imtauth


