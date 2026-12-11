// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// STL includes
#include <memory>

// Qt includes
#include <QtCore/QObject>
#include <QtTest/QtTest>

// ACF includes
#include <itest/CStandardTestExecutor.h>

// ImtCore includes
#include <imtbase/IObjectCollection.h>
#include <imtdb/IDatabaseEngine.h>

// Test includes
#include "CEngines.h"


/**
	Tests of a write of a document that was prepared against known revisions (imtdb::IUpdateRevisionBase) on a SQLite
	database: the write is refused as a conflict if another revision was written or activated in the meantime, so that the
	changes stored with the new revision always describe the revision that it replaced.
	The collection is the component Documents of the composition Partitura/DatabaseEnginesTest.acc.
*/
class CDocumentRevisionBaseSqliteTest: public QObject
{
	Q_OBJECT

private slots:
	void init();
	void cleanup();

	void WriteAgainstTheCurrentRevisionsTest();
	void WriteAfterAnotherRevisionWasWrittenIsRefusedTest();
	void WriteAfterAnOlderRevisionWasActivatedIsRefusedTest();
	void WriteWithoutRevisionBaseIsNotCheckedTest();

private:
	/**
		Insert a document with the text \a text through the collection.
		\return ID of the document, empty if it could not be written.
	*/
	QByteArray InsertDocument(const QString& text) const;

	/**
		Write the text \a text to the document. If \a currentRevision is not negative, the write is prepared against the
		current revision \a currentRevision and the last revision \a lastRevision.
	*/
	bool WriteDocument(const QByteArray& documentId, const QString& text, qint64 currentRevision = -1, qint64 lastRevision = -1) const;

	/**
		Text of the current revision of the document, as the collection reads it.
	*/
	QString GetDocumentText(const QByteArray& documentId) const;

	/**
		Revision number of the current row (Active or Disabled) of the document, -1 if it has none.
	*/
	qint64 GetCurrentRevision(const QByteArray& documentId) const;

	/**
		Number of rows of the document in the table.
	*/
	int GetRowCount(const QByteArray& documentId) const;

private:
	std::unique_ptr<CEngines> m_enginesPtr;
	imtdb::IDatabaseEngine* m_enginePtr = nullptr;
	imtbase::IObjectCollection* m_documentsPtr = nullptr;
};


