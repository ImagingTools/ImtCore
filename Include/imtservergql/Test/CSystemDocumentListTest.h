// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtTest/QtTest>


/**
	The system documents in the lists of a collection controller: the list selects all documents, so that it holds them,
	marks them as system documents and gives the access level of the request: the superuser outside of organizations
	changes them, everyone else reads them. If the spaces of the documents cannot be read, all of them are only read.
*/
class CSystemDocumentListTest: public QObject
{
	Q_OBJECT

private slots:
	void ListOfTransferableDocumentsSelectsAllDocumentsTest();
	void MemberReadsTheSystemDocumentsTest();
	void SuperuserChangesTheSystemDocumentsTest();
	void CollectionWithoutTransfersMarksNothingTest();
	void UnreadableSpacesGiveTheDocumentsForReadingTest();
	void SuperuserTokenReadsTheSystemDocumentsTest();
};


