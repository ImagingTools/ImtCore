// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


#include <QtTest/QtTest>


class CWebSocketCredentialsTest: public QObject
{
	Q_OBJECT

private slots:
	void RegistrationWithoutChange();
	void AcknowledgementFollowsTheDialect_data();
	void AcknowledgementFollowsTheDialect();
	void RefusedCredentialsAreNotRegistered_data();
	void RefusedCredentialsAreNotRegistered();
	void AccessChangesLongerThanThreeChecksAreWaitedOut();
	void RegistrationRollback_data();
	void RegistrationRollback();
	void RegistrationKeptWithSameAccess();
	void CheckOfSubscription_data();
	void CheckOfSubscription();
	void AnonymousSubscription();
	void RegistrationRefusalIsTyped_data();
	void RegistrationRefusalIsTyped();
	void NoCheckWithoutChangeBeforeTheControl();
	void PassedSessionDeadlineIsNotUnknown();
	void ChangeOfTheAccessChecksAgain();
	void AccessChangeIsToldBothWays();
	void SameAccessIsNotTold();
	void ChangeOfAUserChecksItsSubscriptionsOnly();
	void ChangeOfAnOrganizationChecksItsSubscriptionsOnly();
	void ChangesDuringACheckCoalesce();
	void CheckDoesNotTriggerItself();
	void GraceEndsAsTemporarilyUnavailable();
	void HungCheckHoldsBackNothing();
	void RemovalDuringACheck();
	void LateAnswerAfterSubscribingAgain();
	void ExhaustedPoolHoldsBackNothing();
	void ExpiredQueuedCheckDoesNotReadTheSource();
	void StopWithChecksRunning();
	void ChangedServerTokenChecksAgain();
	void MoreAccessKeepsTheSubscription();
	void MoreAccessKeepsTheCacheFresh();
	void SharedRemovalRefreshesOnlyAffectedTenants();
	void SystemDocumentChangeRefreshesEveryTenant_data();
	void SystemDocumentChangeRefreshesEveryTenant();
	void RecipientChannelOutlivesANarrowing_data();
	void RecipientChannelOutlivesANarrowing();
	void RecipientChannelEndsWhenRefused();
	void RecipientChannelEndsWithTheGrace();
	void RecipientChannelsAreDeclaredByCommand();
	void RefusalOfTheFirstControllerIsFinal();
	void MoreAccessDuringTheRegistration();
	void RecipientChannelEndsForAnotherRecipient();
	void DataSpaceCollectionNotifications_data();
	void DataSpaceCollectionNotifications();
	void PublisherReadPermissions_data();
	void PublisherReadPermissions();
	void CollectionNotificationContainsOnlyIdentifiers_data();
	void CollectionNotificationContainsOnlyIdentifiers();
	void ReconnectInvalidatesCacheAndRechecksAccess();
	void ForwardedRefusalKeepsItsCode();
	void BridgeTellsTheAccessChangeBeforeItsMessage();
	void SharedBridgeSubscriptionsDeliverOnceAndStopAtLastRelease();
	void ForwardedStartIsConfirmedByTheServerBehind();
	void EndedForChangedAccessStartsAgainAtOnce_data();
	void EndedForChangedAccessStartsAgainAtOnce();
	void ForwardedHttpRefusal_data();
	void ForwardedHttpRefusal();
};
