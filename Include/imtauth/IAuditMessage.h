// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QByteArray>

// ACF includes
#include <istd/IInformationProvider.h>


namespace imtauth
{


/**
	IDs of the types of the audit log. A log type is a separate trail of the same table; a product may add its own.
*/
namespace AuditLogTypes
{

/// What the users did in the application: changes of organizations, their members, connections and data
static const inline QByteArray s_application = QByteArrayLiteral("Application");
/// Security relevant events: sign-ins, lockouts, tokens, passwords, rights (\see ISecurityAuditLog)
static const inline QByteArray s_security = QByteArrayLiteral("Security");

} // namespace AuditLogTypes


/**
	Fields of a collection of audit messages the messages are selected and sorted by: the columns of its table.
*/
namespace AuditMessageFields
{

static const inline QByteArray s_logType = QByteArrayLiteral("LogType");
static const inline QByteArray s_tenantId = QByteArrayLiteral("TenantId");
/// istd::IInformationProvider::InformationCategory as a number
static const inline QByteArray s_category = QByteArrayLiteral("Category");
static const inline QByteArray s_eventId = QByteArrayLiteral("EventId");
static const inline QByteArray s_actorId = QByteArrayLiteral("ActorId");
static const inline QByteArray s_subjectId = QByteArrayLiteral("SubjectId");
static const inline QByteArray s_text = QByteArrayLiteral("Text");
/// Time of the message in UTC
static const inline QByteArray s_time = QByteArrayLiteral("Time");

} // namespace AuditMessageFields


/**
	A message of the audit log: an ilog message (category, ID, text, source, time) with the context it was written in.
	The category is the severity of the event, the text is a short description without secrets.

	\ingroup Authentication
*/
class IAuditMessage: virtual public istd::IInformationProvider
{
public:
	/**
		Type of the log the message belongs to, one of AuditLogTypes.
	*/
	virtual QByteArray GetLogTypeId() const = 0;

	/**
		Organization the message belongs to; empty for a message of the server.
	*/
	virtual QByteArray GetTenantId() const = 0;

	/**
		Kind of the event, such as one of SecurityAuditEvents.
	*/
	virtual QByteArray GetEventId() const = 0;

	/**
		Who acted: login or ID of the user, empty if unknown.
	*/
	virtual QByteArray GetActorId() const = 0;

	/**
		What the event is about: login of the affected account, ID of an organization, a token, a role or a setting.
	*/
	virtual QByteArray GetSubjectId() const = 0;

	/**
		Product the request was made for, if any.
	*/
	virtual QByteArray GetProductId() const = 0;

	/**
		True when the operation failed or was refused.
	*/
	virtual bool IsFailure() const = 0;
};


} // namespace imtauth


