// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtTest/QtTest>


/**
	The collection information of a role read from its record. No database is needed.
*/
class CRoleDatabaseDelegateTest: public QObject
{
	Q_OBJECT

private slots:
	void NameAndDescriptionComeFromTheDocumentTest();
};


