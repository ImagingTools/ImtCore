// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


#include <QtTest/QtTest>


class CRemoteFileSystemStructureProviderTest: public QObject
{
	Q_OBJECT

private slots:
	void LargeSizesSurviveTheWireTest();
	void LastModifiedSurvivesTheWireTest();
	void ServerErrorReachesTheCallerTest();
	void RequestsEveryFieldOfTheListingTest();
	void DownloadLinkSurvivesTheWireTest();
	void DownloadLinkWithUrlOnlySurvivesTheWireTest();
	void DownloadLinkErrorReachesTheCallerTest();
	void RequestsEveryFieldOfTheLinkTest();
	void StatListsTheParentFolderTest_data();
	void StatListsTheParentFolderTest();
	void StatOfTheRootListsTheRootTest_data();
	void StatOfTheRootListsTheRootTest();
	void StatMatchesTheWholePathTest();
	void StatToleratesATrailingSeparatorTest_data();
	void StatToleratesATrailingSeparatorTest();
	void StatDoesNotConvertBackslashesTest();
	void SessionContextReplacesTheCallerContextTest();
	void WithoutSessionTheCallerContextGoesOnTest();
	void RefusedTokenIsReplacedOnceTest();
	void TokenRefusedAgainFailsTest();
	void RefusedSignInSendsNothingTest();
	void UpstreamUnauthorizedOfTheCallerIsForwardedTest();
	void UpstreamUnauthorizedOfTheSessionIsNotForwardedTest();
	void UploadProxyAuthenticationTest_data();
	void UploadProxyAuthenticationTest();
	void UnreachableServiceGivesAGeneralErrorTest();
	void MissingApiClientGivesAGeneralErrorTest();
	void FolderSurvivesTheWireTest();
	void FolderErrorReachesTheCallerTest();
	void UploadRequestSurvivesTheWireTest();
	void UploadDescriptorSurvivesTheWireTest();
	void RequestsEveryFieldOfTheDescriptorTest();
	void UploadRefusalReachesTheCallerTest();
	void RenewedTicketSurvivesTheWireTest();
	void CancelSurvivesTheWireTest();
	void UploadStateSurvivesTheWireTest();
	void UploadErrorOfTheServiceIsAnInternalErrorTest();
	void UnreachableServiceGivesAnInternalErrorTest();
	void UploadsGoWithTheSessionTest();
	void WritingOperationsGoAsMutationsTest();
};
