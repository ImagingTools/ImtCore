// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtTest/QtTest>


/**
	The system documents in the removal and the restore of a collection controller: the removal of a set leaves them,
	a removed one is restored by the superuser only, also in an organization. If the spaces of the documents cannot be
	read, nothing is removed or restored and no access is told.
*/
class CSystemDocumentRemovalTest: public QObject
{
	Q_OBJECT

private slots:
	void SetRemovalLeavesTheSystemDocumentsTest();
	void SetOfSystemDocumentsIsRefusedTest();
	void SetRemovalIsRefusedWithoutTheSpacesTest();
	void SetRemovalChecksTheAccessToTheObjectsTest();
	void SuperuserRestoresSystemDocumentsInAnOrganizationTest();
	void MemberDoesNotRestoreSystemDocumentsTest();
	void RestoreIsRefusedWithoutTheSpacesTest();
	void DocumentAccessIsRefusedWithoutTheSpacesTest();
	void DocumentAccessIsRefusedWhenTheDocumentsCannotBeReadTest();
};


