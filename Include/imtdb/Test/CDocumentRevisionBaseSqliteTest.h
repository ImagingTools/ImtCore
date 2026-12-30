// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QObject>
#include <QtTest/QtTest>

// ACF includes
#include <itest/CStandardTestExecutor.h>

// ImtCore includes
#include <imtbase/IObjectCollection.h>
#include <imtbase/IUpdateRevisionBase.h>


/**
	Tests of a write of a document that was prepared against known revisions (imtbase::IUpdateRevisionBase): the write is
	refused as a conflict if another revision was written or activated in the meantime, or the document was deleted or
	restored, so that the changes stored with the new revision always describe the revision that it replaced.

	The components (engine, delegates, collections and a change generator of text documents) are made in the test, on a
	SQLite database in the memory and, if TEST_PG_HOST is set, on the PostgreSQL database of the environment
	(TEST_PG_PORT, TEST_PG_USER, TEST_PG_PASSWORD, TEST_PG_DATABASE ending with "_test").
*/
class CDocumentRevisionBaseSqliteTest: public QObject
{
	Q_OBJECT

private slots:
	void initTestCase_data();
	void init();
	void cleanup();

	// A revision base that the caller gives
	void WriteAgainstTheCurrentRevisionsTest();
	void WriteAfterAnotherRevisionWasWrittenIsRefusedTest();
	void WriteAfterAnOlderRevisionWasActivatedIsRefusedTest();
	void WriteAfterTheDocumentWasDeletedIsRefusedTest();
	void WriteAfterTheDocumentWasRestoredIsRefusedTest();
	void WriteWithoutRevisionBaseIsNotCheckedTest();

	// Changes that the collection generates
	void GeneratedChangesDescribeTheReplacedRevisionTest();
	void GeneratedWriteIsRepeatedAtMostThreeTimesTest();
	void RevisionBaseOfTheCallerIsKeptByTheGeneratingCollectionTest();
	void DocumentActionOfTheCallerIsKeptByTheGeneratingCollectionTest();

	// Changes that the caller generates, as the GraphQL controllers do
	void CallerGeneratedWriteAfterAnotherRevisionIsRefusedTest();

	// The legacy delegate (documents and revisions in two tables)
	void LegacyWriteAfterAnotherRevisionWasWrittenIsRefusedTest();
	void LegacyWriteAfterTheDocumentWasDeletedIsRefusedTest();
	void LegacyGeneratedChangesDescribeTheReplacedRevisionTest();
	void LegacyTextsWithPlaceMarkersAreStoredAsTypedTest();
	void LegacyRevisionsAreListedForTheGivenDocumentOnlyTest();
	void LegacyRevisionIsRestoredTest();

private:
	/**
		Insert a document with the text \a text into \a collection.
		\return ID of the document, empty if it could not be written.
	*/
	QByteArray InsertDocument(imtbase::IObjectCollection& collection, const QString& text) const;

	/**
		Write the text \a text to the document through \a collection, with a context that has the revision base
		\a revisionBase (not valid: the default, no check).
	*/
	bool WriteDocument(
				imtbase::IObjectCollection& collection,
				const QByteArray& documentId,
				const QString& text,
				const imtbase::IUpdateRevisionBase::RevisionState& revisionBase = imtbase::IUpdateRevisionBase::RevisionState()) const;

	/**
		Text of the current revision of the document, as \a collection reads it.
	*/
	QString GetDocumentText(const imtbase::IObjectCollection& collection, const QByteArray& documentId) const;

	/**
		Revisions of the document as \a collection reads them (imtbase::IRevisionStateProvider).
	*/
	imtbase::IUpdateRevisionBase::RevisionState GetRevisionState(const imtbase::IObjectCollection& collection, const QByteArray& documentId) const;

	/**
		Old and new value of the text in the changelog of the revision \a revision, empty if there is no such change.
	*/
	QPair<QString, QString> GetTextChange(const imtbase::IObjectCollection& collection, const QByteArray& documentId, qint64 revision) const;

	/**
		State of the rows of the document in the table "Documents", ordered by the revision number.
	*/
	QStringList GetRowStates(const QByteArray& documentId) const;

	static imtbase::IUpdateRevisionBase::RevisionState Revisions(qint64 currentRevision, qint64 lastRevision, bool isCurrentActive = true);
};


