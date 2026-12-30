// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtTest/QtTest>


/**
	The kinds of tenants in their names and stored values: every known kind goes there and back, an unknown one is refused
	and leaves the output as it is.
*/
class CTenantTypeTest: public QObject
{
	Q_OBJECT

private slots:
	void KnownKindsGoThereAndBackTest_data();
	void KnownKindsGoThereAndBackTest();
	void UnknownKindIsRefusedTest();
};


