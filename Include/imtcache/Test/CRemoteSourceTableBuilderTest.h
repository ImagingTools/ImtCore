// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QObject>
#include <QtCore/QTemporaryDir>
#include <QtTest/QtTest>

// ACF includes
#include <icomp/TSimComponentWrap.h>

// ImtCore includes
#include <imtcache/CSourceCollectionCacheTableBuilderCompBase.h>
#include <imtcache/Test/CSimDuckConnectionProvider.h>
#include <imtcache/Test/CSimPagedCollectionComp.h>


/**
	Cache table of the names of the simulated objects. An object without a name has no row.
*/
class CSimNameTableBuilderComp: public imtcache::CSourceCollectionCacheTableBuilderCompBase
{
public:
	using BaseClass = imtcache::CSourceCollectionCacheTableBuilderCompBase;

	I_BEGIN_COMPONENT(CSimNameTableBuilderComp)
	I_END_COMPONENT;

	bool failAfterMerge = false;

protected:
	// reimplemented (imtcache::CSourceCollectionCacheTableBuilderCompBase)
	virtual QStringList GetColumnNames() const override;
	virtual bool MapRow(const imtbase::IObjectCollectionIterator& iterator, QVariantList& rowValues) const override;
	virtual bool RemoveDeletedRows(
				imtduckdb::IDuckConnection& connection,
				const QDateTime& lastSourceUpdateTime,
				BuildResult& result) const override;
};


/**
	Tests of a cache table read from a remote collection in pages while the objects of the collection change: a changed object
	comes in two pages, and its row has the last of the read states, for a full rebuild and for an update.
*/
class CRemoteSourceTableBuilderTest: public QObject
{
	Q_OBJECT

private slots:
	void init();

	void RebuildTakesTheLastStateOfAChangedObjectTest();
	void RebuildLeavesOutAnObjectThatLostItsRowTest();
	void RebuildSucceedsWhileTheCacheIsReadTest();
	void UpdateTakesTheLastStateOfAChangedObjectTest();
	void UpdateRemovesRowsLostBetweenPagesTest();
	void FailedUpdateRollsBackLostRowsTest();

private:
	/**
		The names in the cache by the numbers of the objects, as "1:name", in the order of the numbers.
	*/
	QStringList GetCachedNames(imtduckdb::IDuckConnection& connection) const;

private:
	QTemporaryDir m_scriptDir;
	std::unique_ptr<CSimDuckConnectionProvider> m_providerPtr;
	std::unique_ptr<imtduckdb::IDuckConnection> m_connectionPtr;
	icomp::TSimSharedComponentPtr<CSimPagedCollectionComp> m_collectionPtr;
	icomp::TSimSharedComponentPtr<CSimNameTableBuilderComp> m_builderPtr;
};

