// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ACF includes
#include <istd/IChangeable.h>

// ImtCore includes
#include <imtauth/ITenantInvitation.h>


namespace imtauth
{


class ITenantInvitationManager: virtual public istd::IChangeable
{
public:
	typedef QByteArrayList InvitationIds;
	typedef QList<ITenantInvitation::TenantInvitationStatus> Statuses;

	virtual InvitationIds GetInvitationsByTenant(const QByteArray& tenantId, const Statuses& statuses = Statuses()) const = 0;
	/**
		\param isReadPtr [optional] False when the storage could not be read completely, so the list may miss some.
	*/
	virtual InvitationIds GetInvitationsByUser(const QByteArray& userId, const Statuses& statuses = Statuses(), bool* isReadPtr = nullptr) const = 0;
	virtual ITenantInvitationUniquePtr GetInvitation(const QByteArray& invitationId) const = 0;
	virtual ITenantInvitationUniquePtr FindPendingInvitation(const QByteArray& userId, const QByteArray& tenantId) const = 0;
	/**
		Invite the user to the organization. The user has one pending invitation to it at a time; an expired one is stored
		as expired and gives way to the new one.
		\return The ID of the invitation, empty on failure.
	*/
	virtual QByteArray CreateInvitation(const QByteArray& invitedByUserId, const QByteArray& userId, const QByteArray& tenantId) = 0;
	virtual QByteArray AcceptInvitation(const QByteArray& invitationId, const QByteArray& userId) = 0;
	virtual bool RejectInvitation(const QByteArray& invitationId, const QByteArray& userId) = 0;

	/**
		Only a pending invitation is revoked or sent again. An expired one is over: the user is invited again instead.
	*/
	virtual bool RevokeInvitation(const QByteArray& invitationId, const QByteArray& revokedByUserId) = 0;
	virtual bool ResendInvitation(const QByteArray& invitationId) = 0;
	/**
		Revoke the pending invitations to the organization the user sent; called before the user stops being its member.
		\param revokedUserIdsPtr	If set, receives the invited users of the invitations this call revoked, also when it fails.
		\return False when an invitation could not be read or revoked, so one may still be accepted.
	*/
	virtual bool RevokeInvitationsSentBy(
				const QByteArray& tenantId,
				const QByteArray& invitedByUserId,
				const QByteArray& revokedByUserId,
				QByteArrayList* revokedUserIdsPtr = nullptr) = 0;
	virtual ITenantInvitation::TenantInvitationStatus GetEffectiveStatus(const ITenantInvitation& invitation) const = 0;
};


} // namespace imtauth

