// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QObject>
#include <QtTest/QtTest>

// ACF includes
#include <itest/CStandardTestExecutor.h>


/**
	Tests of the standard types of stored parameters (imtdb::CStandardParamTypes).
*/
class CStoredParamTypeTest: public QObject
{
	Q_OBJECT
private slots:
	// Without a schema of an old version its values are lost
	void EveryVersionHasSchemaTest();
	void ValueIsCopiedTest_data();
	void ValueIsCopiedTest();
	void EveryTypeIsTestedTest();

	void SelectionIsStoredByOptionIdTest();
	void SelectionOfRemovedOptionIsRefusedTest();
	void ListOfOptionsIsNotSelectionTest();
	void NumberIsMigratedFromTextTest();
	void NumberIsLimitedByConstraintsTest();
	void DatabasePasswordIsNotStoredTest();
};


