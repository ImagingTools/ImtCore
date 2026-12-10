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

// ImtCore includes
#include <imtbase/CObjectCollection.h>
#include <imtbase/TFilterableCollectionWrap.h>


/**
	Tests of the filters that a collection in memory applies through TFilterableCollectionWrap.
*/
class CFilterableCollectionWrapTest: public QObject
{
	Q_OBJECT

private slots:
	void init();
	void cleanup();

	void ObjectIdFilterInSelectsTheListedObjectsTest();
	void ObjectIdFilterNotInExcludesTheListedObjectsTest();
	void ObjectIdFilterWithoutIdsTest();
	void SetOperationMakesNoSelectionTest();
	void ParameterOfAnotherTypeMakesNoSelectionTest();

private:
	using FilterableCollection = imtbase::TFilterableCollectionWrap<imtbase::CObjectCollection>;

	/**
		The IDs that the collection selects with \a selectionParams, in no particular order.
	*/
	QSet<QByteArray> SelectIds(const iprm::IParamsSet& selectionParams) const;

private:
	std::unique_ptr<FilterableCollection> m_collectionPtr;
	QByteArray m_alphaId;
	QByteArray m_betaId;
	QByteArray m_gammaId;
};

