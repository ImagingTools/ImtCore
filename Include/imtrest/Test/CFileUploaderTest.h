// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


#include <QtTest/QtTest>


class CFileUploaderTest: public QObject
{
	Q_OBJECT

private slots:
	void UploadsTheFileInChunksTest();
	void EmptyFileIsOneEmptyChunkTest();
	void GivenSha256IsTakenTest();
	void UploadGoesOnFromTheOffsetOfTheResourceTest();
	void ConflictGoesOnFromTheToldOffsetTest();
	void ConflictsAreLimitedTest();
	void RefusedTicketIsRenewedTest_data();
	void RefusedTicketIsRenewedTest();
	void TicketRenewalsAreLimitedTest();
	void RefusedRenewalEndsTheUploadTest();
	void RefusedRenewalOfCommittedUploadCompletesItTest();
	void RefusedRenewalWithUnknownStateKeepsTheUploadTest();
	void UnavailableRenewalKeepsTheUploadTest();
	void AlternativeUrlIsTriedTest();
	void UnavailableProxyIsLeftForTheNextUrlTest_data();
	void UnavailableProxyIsLeftForTheNextUrlTest();
	void NoReachableUrlKeepsTheUploadTest();
	void AcceptedContentIsConfirmedLaterTest();
	void UnconfirmedUploadFailsAfterTheCommitTimeoutTest();
	void DamagedChunkIsSentAgainTest();
	void WrongContentEndsTheUploadTest();
	void RefusedUploadFailsWithItsMessageTest();
	void LostOpeningAnswerIsRecoveredTest();
	void KeyOfTheCallerRecoversTheUploadTest();
	void CommittedUploadUnknownToTheResourceIsCompletedTest();
	void OpenUploadLostByTheResourceIsCancelledTest();
	void EndedUploadIsNotContinuedTest();
	void ReadOnlyResourceKeepsTheUploadTest();
	void FullResourceCancelsTheUploadTest();
	void FileOfAnotherSizeIsNotContinuedTest();
	void UncancelledUploadStaysForTheNextCallTest();
	void UnknownUploadIsNotKeptForCancellationTest();
	void UploadWithoutResourceIsCancelledTest();
	void CancelKeepsTheUploadForTheNextCallTest();
	void UnreadableFileFailsTest();
};
