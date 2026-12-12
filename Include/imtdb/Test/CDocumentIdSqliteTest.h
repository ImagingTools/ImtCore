// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// STL includes
#include <memory>

// Qt includes
#include <QtCore/QObject>
#include <QtCore/QSet>
#include <QtTest/QtTest>

// ACF includes
#include <itest/CStandardTestExecutor.h>

// ImtCore includes
#include <imtbase/IObjectCollection.h>
#include <imtdb/IDatabaseEngine.h>

// Test includes
#include "CEngines.h"


/**
	Tests of the statements of the document delegate that take document IDs from the client: removal, restore and rename.
	An ID is a value, never a part of the statement: an ID with a quote takes its own document, an ID made to change the
	statement takes none. The collection is the component Documents of the composition Partitura/DatabaseEnginesTest.acc.
*/
class CDocumentIdSqliteTest: public QObject
{
	Q_OBJECT

private slots:
	void init();
	void cleanup();

	void RemovalOfAQuotedIdTest();
	void RemovalByAnInjectedIdKeepsTheOtherDocumentsTest();
	void RestoreOfAQuotedIdTest();
	void RestoreByAnInjectedIdKeepsTheOtherDocumentsTest();
	void RenameOfAQuotedIdTest();
	void RenameByAnInjectedIdKeepsTheOtherNamesTest();
	void NameWithAQuoteIsStoredAsItIsTest();
	void DescriptionWithAQuoteIsStoredAsItIsTest();

private:
	/**
		Write a document with the given ID and state to the table of the collection.
	*/
	bool InsertDocument(const QByteArray& documentId, const QString& name, const QString& state) const;

	/**
		The IDs of the active documents, in no particular order.
	*/
	QSet<QByteArray> GetActiveIds() const;

	QString GetName(const QByteArray& documentId) const;
	QString GetDescription(const QByteArray& documentId) const;
	QString GetColumnValue(const QByteArray& documentId, const QByteArray& column) const;

private:
	std::unique_ptr<CEngines> m_enginesPtr;
	imtdb::IDatabaseEngine* m_enginePtr = nullptr;
	imtbase::IObjectCollection* m_documentsPtr = nullptr;
};


