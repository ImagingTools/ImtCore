// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QObject>
#include <QtTest/QtTest>

// ACF includes
#include <itest/CStandardTestExecutor.h>


class CJsonSchemaTest: public QObject
{
	Q_OBJECT
private slots:
	void CheckTest_data();
	void CheckTest();
	void ErrorNamesPlaceButNotValueTest();
	// A keyword that is not checked must not look like it is
	void NotSupportedSchemaIsRefusedTest_data();
	void NotSupportedSchemaIsRefusedTest();
	void SchemaThatIsNotReadAcceptsNothingTest();
};


