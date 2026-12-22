// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


#include <QtTest/QtTest>


class CFileDownloaderTest: public QObject
{
	Q_OBJECT

private slots:
	void DownloadsTheFileTest();
	void PartFileIsContinuedTest();
	void PartFileOfAnotherVersionStartsAnewTest();
	void PartFileOfAnotherPathStartsAnewTest();
	void CompletePartFileOfAnotherPathIsNotTakenTest();
	void LinkWithoutEntityTagStartsAnewTest();
	void ChangedFileIsDownloadedWithANewLinkTest();
	void RefusedLinkIsRenewedTest_data();
	void RefusedLinkIsRenewedTest();
	void LinkRenewalsAreLimitedTest();
	void FailedLinkFailsTheDownloadTest();
	void WrongChecksumDiscardsThePartTest();
	void OversizedFileDiscardsThePartTest();
	void FileOfAnotherSizeRefusesTheLinkTest_data();
	void FileOfAnotherSizeRefusesTheLinkTest();
	void CompletePartFileIsNotDownloadedAgainTest();
	void CompletePartFileOfALinkWithoutSizeTest();
	void TooLongPartFileStartsAnewTest();
	void UnreplaceableFileKeepsThePartTest();
	void AlternativeUrlIsTriedTest();
	void ServerErrorTriesTheNextUrlTest();
	void SilentServerTimesOutTest();
	void ZeroIdleTimeoutIsNoTimeoutTest();
	void CancelStopsTheDownloadTest();
	void CancelWithTheLastBytesKeepsThePreviousFileTest();
};
