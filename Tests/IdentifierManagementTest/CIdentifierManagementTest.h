// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once

// Qt includes
#include <QtCore/QObject>
#include <QtTest/QtTest>


/**
	Identifiers of users and roles are unique without regard to case (IEC 62443-4-2 CR 1.4).
*/
class CIdentifierManagementTest: public QObject
{
	Q_OBJECT

private slots:
	void testLogin_CaseIsIgnored();
	void testLogin_WildcardsAndPrefixes();
	void testLogin_NonAsciiAndBackslash();
	void testLogin_CollectionWithoutKeyColumn();
	void testLogin_CollectionIgnoringTheFilter();
	void testLogin_FailedReadsRefuse();
	void testMail_CaseIsIgnoredAndUnique();
	void testMail_CollectionIgnoringTheFilter();
	void testSignInName_LoginBeforeMail();
	void testSignInName_FailedReadsFindNobody();
	void testRoleId_UniqueInProduct();
	void testKeyColumn_data();
	void testKeyColumn();
};
