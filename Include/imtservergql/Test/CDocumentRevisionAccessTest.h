// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtTest/QtTest>


/**
	The space check of the document revisions: a member of an organization reads the revisions of a system document but
	neither restores nor deletes them; the superuser outside of organizations does everything; a document the request may
	not read is reported as missing. The system documents are checked without the tenant filter as well.
*/
class CDocumentRevisionAccessTest: public QObject
{
	Q_OBJECT

private slots:
	void MemberReadsTheRevisionsOfSystemDocumentsTest();
	void MemberDoesNotChangeTheRevisionsOfSystemDocumentsTest();
	void SuperuserChangesTheRevisionsOfSystemDocumentsTest();
	void DocumentOfAnotherSpaceIsMissingTest();
	void CheckIsOffWithoutTheTenantFilterTest();
	void SystemDocumentsAreCheckedWithoutTheTenantFilterTest();
	void UnreadableSpaceIsRefusedWithoutTheTenantFilterTest();
	void CollectionWithoutSpacesHasNoSystemDocumentsTest();
	void SuperuserTokenDoesNotChangeTheRevisionsOfSystemDocumentsTest();
	void RulesOfTheCollectionApplyToTheRevisionsTest();
};


