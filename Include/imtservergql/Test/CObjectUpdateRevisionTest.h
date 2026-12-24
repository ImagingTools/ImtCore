// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtTest/QtTest>


/**
	The revision of an object in the requests of a collection controller: the representation tells it, an update made
	from an older one is refused, an update without it is written as before.
*/
class CObjectUpdateRevisionTest: public QObject
{
	Q_OBJECT

private slots:
	void RepresentationTellsTheRevisionTest();
	void UpdateFromTheStoredRevisionTellsTheNewOneTest();
	void UpdateFromAnOlderRevisionIsRefusedTest();
	void UpdateWithoutARevisionIsWrittenTest();
	void RenamingUpdateIsOneRevisionTest_data();
	void RenamingUpdateIsOneRevisionTest();
};


