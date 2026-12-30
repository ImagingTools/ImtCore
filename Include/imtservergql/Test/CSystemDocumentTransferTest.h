// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtTest/QtTest>


/**
	The transfer of documents to the space of the system documents and back: only the superuser outside of a permission
	boundary makes a document a system one, whatever ID the client gives the space, and turns it back into a document of
	a space; everyone else finds no system document in the own space.
*/
class CSystemDocumentTransferTest: public QObject
{
	Q_OBJECT

private slots:
	void SuperuserMakesSystemDocumentsTest();
	void MemberDoesNotMakeSystemDocumentsTest();
	void SuperuserTurnsSystemDocumentsBackTest();
	void MemberDoesNotMoveSystemDocumentsTest();
	void SuperuserTokenDoesNotMakeSystemDocumentsTest();
};


