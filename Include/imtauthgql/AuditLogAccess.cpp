// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauthgql/AuditLogAccess.h>


// ImtCore includes
#include <imtauth/AuditLog.h>
#include <imtauth/IUserInfo.h>
#include <imtgql/IGqlContext.h>


namespace imtauthgql
{


QByteArray GetAuditActorId(const imtgql::CGqlRequest& gqlRequest)
{
	const imtgql::IGqlContext* gqlContextPtr = gqlRequest.GetRequestContext();
	if (gqlContextPtr == nullptr){
		return QByteArray();
	}

	const imtauth::IUserInfo* userInfoPtr = gqlContextPtr->GetUserInfo();

	return (userInfoPtr != nullptr && !userInfoPtr->GetId().isEmpty()) ? userInfoPtr->GetId() : gqlContextPtr->GetUserId();
}


void WriteApplicationAuditMessage(
			imtauth::IAuditLog* auditLogPtr,
			const imtgql::CGqlRequest& gqlRequest,
			const QByteArray& tenantId,
			const QByteArray& eventId,
			const QByteArray& subjectId,
			const QString& text)
{
	if (auditLogPtr == nullptr || tenantId.isEmpty()){
		return;
	}

	imtauth::WriteAuditMessage(
				auditLogPtr,
				imtauth::AuditLogTypes::s_application,
				tenantId,
				eventId,
				GetAuditActorId(gqlRequest),
				subjectId,
				text);
}


} // namespace imtauthgql


