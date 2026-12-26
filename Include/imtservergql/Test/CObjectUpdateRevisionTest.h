// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtTest/QtTest>


/**
	An update that also renames the object makes one revision, if its changes tell the new name.
*/
class CObjectUpdateRevisionTest: public QObject
{
	Q_OBJECT

private slots:
	void RenamingUpdateIsOneRevisionTest_data();
	void RenamingUpdateIsOneRevisionTest();
};


