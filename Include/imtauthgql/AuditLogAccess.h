// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QByteArray>
#include <QtCore/QString>

// ImtCore includes
#include <imtauth/IAuditLog.h>
#include <imtgql/CGqlRequest.h>


namespace imtauthgql
{


/**
	Who made the request: the login, as in the sign-in event; the user object ID only if the context has no user.
*/
QByteArray GetAuditActorId(const imtgql::CGqlRequest& gqlRequest);

/**
	Write an event of the log type Application of the organization, made by the user of the request.
*/
void WriteApplicationAuditMessage(
			imtauth::IAuditLog* auditLogPtr,
			const imtgql::CGqlRequest& gqlRequest,
			const QByteArray& tenantId,
			const QByteArray& eventId,
			const QByteArray& subjectId,
			const QString& text = QString());


} // namespace imtauthgql


