// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ImtCore includes
#include <imtauth/IUserInfo.h>
#include <imtbase/IObjectCollection.h>
#include <imtgql/CGqlRequestContextManager.h>
#include <imtgql/IGqlContext.h>
#include <imtnotify/INotificationSender.h>


namespace imtauthgql
{


/**
	Notifications of the organization events for the notification center.
	They belong to no product: an organization is shared by every product of the user.
*/
namespace TenantNotification
{


static const inline QByteArray s_tenantTypeId = QByteArrayLiteral("Tenant");

// The labels and icons of the types are in TenantNotificationTypes.acc
static const inline QByteArray s_invitationReceived = QByteArrayLiteral("imtauth.InvitationReceived");
static const inline QByteArray s_invitationAccepted = QByteArrayLiteral("imtauth.InvitationAccepted");
static const inline QByteArray s_invitationRejected = QByteArrayLiteral("imtauth.InvitationRejected");
static const inline QByteArray s_invitationRevoked = QByteArrayLiteral("imtauth.InvitationRevoked");
static const inline QByteArray s_ownershipReceived = QByteArrayLiteral("imtauth.OwnershipReceived");
static const inline QByteArray s_ownershipTransferred = QByteArrayLiteral("imtauth.OwnershipTransferred");
static const inline QByteArray s_membershipPermissionsChanged = QByteArrayLiteral("imtauth.MembershipPermissionsChanged");
static const inline QByteArray s_membershipEnded = QByteArrayLiteral("imtauth.MembershipEnded");
static const inline QByteArray s_memberLeft = QByteArrayLiteral("imtauth.MemberLeft");
static const inline QByteArray s_crossTenantMessageReceived = QByteArrayLiteral("imtauth.CrossTenantMessageReceived");
static const inline QByteArray s_connectionRequestReceived = QByteArrayLiteral("imtauth.ConnectionRequestReceived");
static const inline QByteArray s_connectionRequestApproved = QByteArrayLiteral("imtauth.ConnectionRequestApproved");
static const inline QByteArray s_connectionRequestRejected = QByteArrayLiteral("imtauth.ConnectionRequestRejected");
static const inline QByteArray s_connectionRemoved = QByteArrayLiteral("imtauth.ConnectionRemoved");
static const inline QByteArray s_contractInvitationReceived = QByteArrayLiteral("imtauth.ContractInvitationReceived");
static const inline QByteArray s_contractChangesRequested = QByteArrayLiteral("imtauth.ContractChangesRequested");
static const inline QByteArray s_contractTermsChanged = QByteArrayLiteral("imtauth.ContractTermsChanged");
static const inline QByteArray s_contractPartyRemoved = QByteArrayLiteral("imtauth.ContractPartyRemoved");
static const inline QByteArray s_contractSigned = QByteArrayLiteral("imtauth.ContractSigned");
static const inline QByteArray s_contractDeclined = QByteArrayLiteral("imtauth.ContractDeclined");
static const inline QByteArray s_contractConcluded = QByteArrayLiteral("imtauth.ContractConcluded");
static const inline QByteArray s_contractCancelled = QByteArrayLiteral("imtauth.ContractCancelled");
static const inline QByteArray s_contractNoticeGiven = QByteArrayLiteral("imtauth.ContractNoticeGiven");
static const inline QByteArray s_contractNoticeRevoked = QByteArrayLiteral("imtauth.ContractNoticeRevoked");
static const inline QByteArray s_contractRenewalStopped = QByteArrayLiteral("imtauth.ContractRenewalStopped");
static const inline QByteArray s_contractWithdrawn = QByteArrayLiteral("imtauth.ContractWithdrawn");
static const inline QByteArray s_contractPermissionsWithdrawn = QByteArrayLiteral("imtauth.ContractPermissionsWithdrawn");
static const inline QByteArray s_contractPermissionsReceived = QByteArrayLiteral("imtauth.ContractPermissionsReceived");
static const inline QByteArray s_contractSuperseded = QByteArrayLiteral("imtauth.ContractSuperseded");
static const inline QByteArray s_contractDocumentsReceived = QByteArrayLiteral("imtauth.ContractDocumentsReceived");
static const inline QByteArray s_contractDocumentSharesChanged = QByteArrayLiteral("imtauth.ContractDocumentSharesChanged");
static const inline QByteArray s_contractDocumentSharesRevoked = QByteArrayLiteral("imtauth.ContractDocumentSharesRevoked");
static const inline QByteArray s_contractDocumentSharesDeclined = QByteArrayLiteral("imtauth.ContractDocumentSharesDeclined");
static const inline QByteArray s_contractEndsSoon = QByteArrayLiteral("imtauth.ContractEndsSoon");
static const inline QByteArray s_contractRenewalDeadline = QByteArrayLiteral("imtauth.ContractRenewalDeadline");
static const inline QByteArray s_contractTermsOffered = QByteArrayLiteral("imtauth.ContractTermsOffered");
// The labels and icons of these types are in ContractProposalNotificationTypes.acc
static const inline QByteArray s_contractProposalReceived = QByteArrayLiteral("imtauth.ContractProposalReceived");
static const inline QByteArray s_contractProposalAccepted = QByteArrayLiteral("imtauth.ContractProposalAccepted");
static const inline QByteArray s_contractProposalDeclined = QByteArrayLiteral("imtauth.ContractProposalDeclined");
// A proposal of a user, opened among the proposals of the organization
static const inline QByteArray s_contractProposalTypeId = QByteArrayLiteral("ContractProposal");
// A proposal of the user, opened among the proposals of the user
static const inline QByteArray s_myContractProposalTypeId = QByteArrayLiteral("MyContractProposal");
// The labels and icons of these types are in PeopleContractNotificationTypes.acc
static const inline QByteArray s_contractTermsAccepted = QByteArrayLiteral("imtauth.ContractTermsAccepted");
static const inline QByteArray s_contractTermsRefused = QByteArrayLiteral("imtauth.ContractTermsRefused");
static const inline QByteArray s_contractAudienceRemoved = QByteArrayLiteral("imtauth.ContractAudienceRemoved");
static const inline QByteArray s_contractAudienceIncluded = QByteArrayLiteral("imtauth.ContractAudienceIncluded");
static const inline QByteArray s_userContractEnded = QByteArrayLiteral("imtauth.UserContractEnded");
static const inline QByteArray s_userContractNoticeGiven = QByteArrayLiteral("imtauth.UserContractNoticeGiven");
// The labels and icons of these types are in UserConnectionNotificationTypes.acc
static const inline QByteArray s_userConnectionRequested = QByteArrayLiteral("imtauth.UserConnectionRequested");
static const inline QByteArray s_userConnectionInvited = QByteArrayLiteral("imtauth.UserConnectionInvited");
static const inline QByteArray s_userConnectionRequestAccepted = QByteArrayLiteral("imtauth.UserConnectionRequestAccepted");
static const inline QByteArray s_userConnectionRequestDeclined = QByteArrayLiteral("imtauth.UserConnectionRequestDeclined");
static const inline QByteArray s_userConnectionInvitationAccepted = QByteArrayLiteral("imtauth.UserConnectionInvitationAccepted");
static const inline QByteArray s_userConnectionInvitationDeclined = QByteArrayLiteral("imtauth.UserConnectionInvitationDeclined");
static const inline QByteArray s_userConnectionRemovedByUser = QByteArrayLiteral("imtauth.UserConnectionRemovedByUser");
static const inline QByteArray s_userConnectionRemovedByOrganization = QByteArrayLiteral("imtauth.UserConnectionRemovedByOrganization");
// A connection request of a user, opened among the connected users of the organization
static const inline QByteArray s_userConnectionRequestTypeId = QByteArrayLiteral("UserConnectionRequest");
// An organization connected with the user, opened among the organizations of the user
static const inline QByteArray s_myConnectionTypeId = QByteArrayLiteral("MyConnection");


/**
	Send a notification about an organization to several users at once, as Send does to one.
*/
inline bool SendToUsers(
			imtnotify::INotificationSender* senderPtr,
			const QByteArrayList& userIds,
			const QByteArray& tenantId,
			const QByteArray& typeId,
			const imtnotify::ObjectLinkInfo& subject,
			const QByteArray& groupKey = QByteArray(),
			istd::IInformationProvider::InformationCategory severity = istd::IInformationProvider::IC_INFO,
			const imtnotify::ObjectLinkInfo& actor = imtnotify::ObjectLinkInfo(),
			const imtnotify::NotificationArguments& arguments = imtnotify::NotificationArguments(),
			const QByteArray& productId = QByteArray(),
			const QByteArray& dedupKey = QByteArray())
{
	if (senderPtr == nullptr){
		return false;
	}

	if (userIds.isEmpty()){
		return true;
	}

	imtnotify::INotificationSender::Audience audience;
	audience.tenantId = tenantId;
	audience.productId = productId;
	audience.userIds = userIds;

	imtnotify::INotificationSender::Message message;
	message.typeId = typeId;
	message.severity = severity;
	message.subject = subject;
	message.groupKey = groupKey;
	message.actor = actor;
	message.arguments = arguments;
	message.dedupKey = dedupKey;

	return senderPtr->Send(audience, message);
}


/**
	Send a notification about an organization to one user.
	\param tenantId	the organization whose inbox gets it; empty for a personal notification, e.g. an invitation
					to an organization the user is not a member of yet.
	\param groupKey	the notification is withdrawn by it once it is no longer true; may be empty.
	\param dedupKey	a notification with this key is stored once until it is withdrawn; may be empty.
*/
inline bool Send(
			imtnotify::INotificationSender* senderPtr,
			const QByteArray& userId,
			const QByteArray& tenantId,
			const QByteArray& typeId,
			const imtnotify::ObjectLinkInfo& subject,
			const QByteArray& groupKey = QByteArray(),
			istd::IInformationProvider::InformationCategory severity = istd::IInformationProvider::IC_INFO,
			const imtnotify::ObjectLinkInfo& actor = imtnotify::ObjectLinkInfo(),
			const imtnotify::NotificationArguments& arguments = imtnotify::NotificationArguments(),
			const QByteArray& productId = QByteArray(),
			const QByteArray& dedupKey = QByteArray())
{
	if (senderPtr == nullptr || userId.isEmpty()){
		return false;
	}

	imtnotify::INotificationSender::Audience audience;
	audience.tenantId = tenantId;
	audience.productId = productId;
	audience.userIds = {userId};

	imtnotify::INotificationSender::Message message;
	message.typeId = typeId;
	message.severity = severity;
	message.subject = subject;
	message.groupKey = groupKey;
	message.actor = actor;
	message.arguments = arguments;
	message.dedupKey = dedupKey;

	return senderPtr->Send(audience, message);
}


inline imtnotify::ObjectLinkInfo UserLink(const QByteArray& userId, const QString& userName)
{
	imtnotify::ObjectLinkInfo retVal;
	retVal.id = userId;
	retVal.typeId = QByteArrayLiteral("User");
	retVal.name = userName;

	return retVal;
}


/**
	The name of a user, empty if the user cannot be read.
*/
inline QString FindUserName(const imtbase::IObjectCollection* userCollectionPtr, const QByteArray& userId)
{
	imtbase::IObjectCollection::DataPtr userDataPtr;
	if (userCollectionPtr == nullptr || userId.isEmpty() || !userCollectionPtr->GetObjectData(userId, userDataPtr)){
		return QString();
	}

	const imtauth::IUserInfo* userInfoPtr = dynamic_cast<const imtauth::IUserInfo*>(userDataPtr.GetPtr());

	return userInfoPtr != nullptr ? userInfoPtr->GetName() : QString();
}


/**
	The user whose request made the change: the actor of its notifications, who is not told about the own action.
	The name comes from the users: the user of a request context may have none. Empty outside of a request.
*/
inline imtnotify::ObjectLinkInfo RequestUserLink(const imtbase::IObjectCollection* userCollectionPtr)
{
	const imtgql::IGqlContext* contextPtr = imtgql::CGqlRequestContextManager::GetContext();
	if (contextPtr == nullptr || contextPtr->GetUserId().isEmpty()){
		return imtnotify::ObjectLinkInfo();
	}

	const QByteArray userId = contextPtr->GetUserId();
	const imtauth::IUserInfo* userInfoPtr = contextPtr->GetUserInfo();
	QString userName = userInfoPtr != nullptr ? userInfoPtr->GetName() : QString();
	if (userName.isEmpty()){
		userName = FindUserName(userCollectionPtr, userId);
	}

	return UserLink(userId, userName);
}


/**
	Withdraw a group from every inbox of the tenant.
*/
inline bool Withdraw(imtnotify::INotificationSender* senderPtr, const QByteArray& tenantId, const QByteArray& groupKey, const QByteArray& productId = QByteArray())
{
	if (senderPtr == nullptr){
		return false;
	}

	imtnotify::INotificationSender::Audience audience;
	audience.tenantId = tenantId;
	audience.productId = productId;

	return senderPtr->Withdraw(audience, groupKey);
}


inline imtnotify::ObjectLinkInfo TenantLink(const QByteArray& tenantId, const QString& tenantName)
{
	imtnotify::ObjectLinkInfo retVal;
	retVal.id = tenantId;
	retVal.typeId = s_tenantTypeId;
	retVal.name = tenantName;

	return retVal;
}


} // namespace TenantNotification


} // namespace imtauthgql


