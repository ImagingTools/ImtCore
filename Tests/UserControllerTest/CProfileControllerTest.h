// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QObject>
#include <QtTest/QtTest>


/**
	The organizations of a user as the account menu reads them from CProfileControllerComp: a page at a time,
	found by name on the server, the current organization first. The permissions it shows are what the user holds,
	also when the request comes through the server of a product.
*/
class CProfileControllerTest: public QObject
{
	Q_OBJECT

private slots:
	void testSelectOrganizations_CurrentFirstThenByName();
	void testSelectOrganizations_ByPartOfTheName();
	void testSelectOrganizations_APage();
	void testSelectOrganizations_WithoutACountAllToTheEnd();
	void testKeepHeldPermissions();
};


