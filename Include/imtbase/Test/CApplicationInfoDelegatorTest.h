// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QObject>
#include <QtTest/QtTest>


/**
	Test of imtbase::CApplicationInfoDelegatorComp without an application info: it answers that no version is known.
*/
class CApplicationInfoDelegatorTest: public QObject
{
	Q_OBJECT

private slots:
	void NoVersionIsKnownWithoutApplicationInfoTest();
};


