// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// STL includes
#include <memory>

// Qt includes
#include <QtCore/QObject>
#include <QtCore/QSet>
#include <QtTest/QtTest>

// ACF includes
#include <iprm/IParamsSet.h>
#include <itest/CStandardTestExecutor.h>

// ImtCore includes
#include <imtbase/IObjectCollection.h>
#include <imtdb/IDatabaseEngine.h>

// Test includes
#include "CEngines.h"


/**
	Tests of the selection of a document collection on a SQLite database: the WHERE clause that the delegate assembles
	from the conditions of the document table and from the complex filter. The documents are written to the table directly.
	The collection is the component Documents of the composition Partitura/DatabaseEnginesTest.acc.
*/
class CDocumentSelectionSqliteTest: public QObject
{
	Q_OBJECT

private slots:
	void init();
	void cleanup();

	void ActiveDocumentsAreSelectedByDefaultTest();
	void DocumentFilterSelectsTheGivenStatesTest();
	void TextFilterSelectsMatchingActiveDocumentsTest();
	void FailingConditionFailsTheSelectionTest();
	void ParameterOfAnotherTypeFailsTheSelectionTest();
	void ObjectIdFilterInSelectsTheListedDocumentsTest();
	void ObjectIdFilterNotInExcludesTheListedDocumentsTest();
	void ObjectIdFilterWithoutIdsTest();
	void ObjectIdAndDocumentIdFiltersApplyTogetherTest();
	void RemovalOfASetTakesTheListedDocumentsOnlyTest();
	void RemovalOfASetWithoutConditionsIsRefusedTest();
	void RestoreOfASetTakesTheSelectedDocumentsOnlyTest();
	void RestoreOfASetWithoutConditionsIsRefusedTest();

private:
	/**
		Write a document of the given state to the table of the collection.
		\return ID of the document, empty if it could not be written.
	*/
	QByteArray InsertDocument(const QString& name, const QString& state) const;

	/**
		The IDs that the collection selects with \a selectionParamsPtr, in no particular order.
	*/
	QSet<QByteArray> SelectIds(const iprm::IParamsSet* selectionParamsPtr) const;

private:
	std::unique_ptr<CEngines> m_enginesPtr;
	imtdb::IDatabaseEngine* m_enginePtr = nullptr;
	imtbase::IObjectCollection* m_documentsPtr = nullptr;
};

