// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QObject>
#include <QtTest/QtTest>


/**
	Opening and saving of a collection document at CCollectionDocumentServiceControllerComp: the organization or the
	personal space of the request must have access to the stored document, and a service without the collection to
	check it in refuses.
*/
class CCollectionDocumentServiceAccessTest: public QObject
{
	Q_OBJECT

private slots:
	void testOpen_data();
	void testOpen();
	void testSave_data();
	void testSave();
	void testWithoutCollection_Refuses();
	void testOrganizationNotChecked_LeavesItToTheHandler();
	void testNewDocument_IsSaved();
};


