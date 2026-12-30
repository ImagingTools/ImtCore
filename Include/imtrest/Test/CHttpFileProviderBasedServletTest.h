// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QObject>
#include <QtTest/QtTest>


/**
	Test of the position and the size limit that a request names to imtrest::CHttpFileProviderBasedServletComp:
	valid values reach the data provider, invalid ones are answered with "bad request" and never reach it.
	The name of a missing file is a text in the answer, not a part of the page.
*/
class CHttpFileProviderBasedServletTest: public QObject
{
	Q_OBJECT

private slots:
	void ValidRangeReachesTheProviderTest_data();
	void ValidRangeReachesTheProviderTest();
	void InvalidRangeIsRefusedTest_data();
	void InvalidRangeIsRefusedTest();
	void MissingFileIsNotFoundTest();
	void NameOfAMissingFileIsEscapedTest();
};


