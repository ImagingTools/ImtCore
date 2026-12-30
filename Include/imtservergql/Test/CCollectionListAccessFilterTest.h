// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtTest/QtTest>


/**
	The organization filter of the lists and counts of a collection controller: it is set for every request, with view
	parameters, with selection parameters, with an empty input and without an input. A list without it would show the
	objects of all organizations. Settings of the access that contradict each other are reported at the start.
*/
class CCollectionListAccessFilterTest: public QObject
{
	Q_OBJECT

private slots:
	void ListGetsTheTenantFilterTest_data();
	void ListGetsTheTenantFilterTest();
	void CountGetsTheTenantFilterTest_data();
	void CountGetsTheTenantFilterTest();
	void AccessSettingsThatContradictAreReportedTest_data();
	void AccessSettingsThatContradictAreReportedTest();
};


