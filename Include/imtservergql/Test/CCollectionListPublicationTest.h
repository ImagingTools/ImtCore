// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtTest/QtTest>


/**
	The publication fields of the list items of a collection controller: a public document tells the spaces other than its
	owner what its publication allows, and they get the access level of the publication in place of the owner level.
*/
class CCollectionListPublicationTest: public QObject
{
	Q_OBJECT

private slots:
	void OwnDocumentsKeepTheOwnerLevelTest();
	void OthersGetTheLevelOfThePublicationTest();
	void ListWithoutPublicationHasNoPublicationFieldsTest();
};


