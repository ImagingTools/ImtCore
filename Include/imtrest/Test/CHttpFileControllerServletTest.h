// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QObject>
#include <QtTest/QtTest>


/**
	Test of the answers of imtrest::CHttpFileControllerServletComp to an upload: the name of a file that exists already
	is a text in the answer, not a part of the page.
*/
class CHttpFileControllerServletTest: public QObject
{
	Q_OBJECT

private slots:
	void NewFileIsStoredTest();
	void NameOfAnExistingFileIsEscapedTest();
};


