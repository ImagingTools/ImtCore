// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ImtCore includes
#include <imtauth/CAuditMessage.h>
#include <imtauth/IAuditLog.h>


namespace imtauth
{


/**
	IDs of the events of the log type Application (\see AuditLogTypes::s_application).
*/
namespace ApplicationAuditEvents
{

/// The name, the description, the owner or the permission scope of the organization changed
static const inline QByteArray s_organizationChanged = QByteArrayLiteral("OrganizationChanged");
static const inline QByteArray s_organizationActivated = QByteArrayLiteral("OrganizationActivated");
static const inline QByteArray s_organizationDeactivated = QByteArrayLiteral("OrganizationDeactivated");
static const inline QByteArray s_memberAdded = QByteArrayLiteral("MemberAdded");
static const inline QByteArray s_memberRemoved = QByteArrayLiteral("MemberRemoved");
static const inline QByteArray s_memberPermissionsChanged = QByteArrayLiteral("MemberPermissionsChanged");
static const inline QByteArray s_ownershipTransferred = QByteArrayLiteral("OwnershipTransferred");
/// The organization set another one up for its partner
static const inline QByteArray s_partnerOrganizationCreated = QByteArrayLiteral("PartnerOrganizationCreated");
/// The permission scope of an organization was changed by the one that set it up
static const inline QByteArray s_partnerPermissionsChanged = QByteArrayLiteral("PartnerPermissionsChanged");
static const inline QByteArray s_invitationCreated = QByteArrayLiteral("InvitationCreated");
static const inline QByteArray s_invitationResent = QByteArrayLiteral("InvitationResent");
static const inline QByteArray s_invitationRevoked = QByteArrayLiteral("InvitationRevoked");
static const inline QByteArray s_invitationAccepted = QByteArrayLiteral("InvitationAccepted");
static const inline QByteArray s_invitationRejected = QByteArrayLiteral("InvitationRejected");
static const inline QByteArray s_connectionRequested = QByteArrayLiteral("ConnectionRequested");
static const inline QByteArray s_connectionApproved = QByteArrayLiteral("ConnectionApproved");
static const inline QByteArray s_connectionRejected = QByteArrayLiteral("ConnectionRejected");
static const inline QByteArray s_connectionRequestCancelled = QByteArrayLiteral("ConnectionRequestCancelled");
static const inline QByteArray s_connectionRemoved = QByteArrayLiteral("ConnectionRemoved");
static const inline QByteArray s_connectionCodeRenewed = QByteArrayLiteral("ConnectionCodeRenewed");
/// Connections by the code were allowed or forbidden
static const inline QByteArray s_connectionsByCodeChanged = QByteArrayLiteral("ConnectionsByCodeChanged");

} // namespace ApplicationAuditEvents


/**
	Write a message to an audit log if it is set.
	\param tenantId		Organization of the message; empty for a message of the server.
	\param actorId		Who acted: the login of the user.
	\param subjectId	What the event is about.
	\param text			Short description for a reader, without secrets.
*/
inline bool WriteAuditMessage(
			IAuditLog* auditLogPtr,
			const QByteArray& logTypeId,
			const QByteArray& tenantId,
			const QByteArray& eventId,
			const QByteArray& actorId,
			const QByteArray& subjectId,
			const QString& text = QString(),
			istd::IInformationProvider::InformationCategory category = istd::IInformationProvider::IC_INFO,
			bool isFailure = false)
{
	if (auditLogPtr == nullptr){
		return false;
	}

	CAuditMessage message(logTypeId, category, eventId, text, QStringLiteral("Server"));
	message.SetTenantId(tenantId);
	message.SetActorId(actorId);
	message.SetSubjectId(subjectId);
	message.SetFailure(isFailure);

	return auditLogPtr->AddAuditMessage(message);
}


} // namespace imtauth


