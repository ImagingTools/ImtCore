// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QObject>
#include <QtTest/QtTest>


/**
	The removal of the users the directory does not have any more by CLdapUserCollectionControllerComp.
*/
class CLdapUserCollectionControllerTest: public QObject
{
	Q_OBJECT

private slots:
	void testMissingUsers_AreRemovedTogether();
	void testMissingUsers_FailedReadRemovesNothing();
	void testMissingUsers_NothingMissingRemovesNothing();
};
