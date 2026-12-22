// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QObject>


/**
	Unit test for the changelog of an operation (imtbase::COperationChanges).
*/
class COperationChangesTest: public QObject
{
	Q_OBJECT

private slots:
	void testNoChanges();
	void testRoundTrip();
	void testInvalidJson();
};


