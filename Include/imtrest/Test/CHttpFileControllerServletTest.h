// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QObject>
#include <QtTest/QtTest>


/**
	Test of the answers of imtrest::CHttpFileControllerServletComp: the name of a file that exists already is a text in the
	answer to an upload, not a part of the page; an uploaded page is saved by the browser, not opened as a page of the application.
*/
class CHttpFileControllerServletTest: public QObject
{
	Q_OBJECT

private slots:
	void NewFileIsStoredTest();
	void NameOfAnExistingFileIsEscapedTest();
	void UploadedPageIsNotShownInPlaceTest_data();
	void UploadedPageIsNotShownInPlaceTest();
	void AnswerForMissingFileIsNoDownloadTest();
};


