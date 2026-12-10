// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QObject>
#include <QtTest/QtTest>


class CComplexCollectionFilterHelperTest: public QObject
{
	Q_OBJECT

private slots:
	void SetSortingOrderKeepsTextFilterTest();
	void SetTextFilterKeepsSortingTest();
	void SetSortingOrderOfUnknownFieldTest();
	void AddCollectionFilterTest();
	void AddCollectionFilterKeepsFieldsTest();
	void AddCollectionFilterWithoutTextFieldsTest();
};


