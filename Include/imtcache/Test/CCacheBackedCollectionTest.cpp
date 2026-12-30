// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtcache/Test/CCacheBackedCollectionTest.h>


// ACF includes
#include <icomp/CComponentBase.h>
#include <icomp/TSimComponentWrap.h>
#include <itest/CStandardTestExecutor.h>

// ImtCore includes
#include <imtbase/CObjectCollection.h>
#include <imtcache/CCacheBackedCollectionComp.h>


/**
	Collection that counts the calls of the methods under test. It answers GetCollectionStructure with the address
	it was given, which is only compared and never used.
*/
class CSimCountingCollectionComp: public icomp::CComponentBase, public imtbase::CObjectCollection
{
public:
	using BaseClass = icomp::CComponentBase;

	I_BEGIN_COMPONENT(CSimCountingCollectionComp)
		I_REGISTER_INTERFACE(imtbase::IObjectCollection)
	I_END_COMPONENT;

	// reimplemented (imtbase::IObjectCollection)
	virtual imtbase::IHierarchicalStructure* GetCollectionStructure() const override
	{
		++structureCallCount;

		return structurePtr;
	}

	virtual void ResetObjectIds() override
	{
		++resetCallCount;
	}

	imtbase::IHierarchicalStructure* structurePtr = nullptr;
	mutable int structureCallCount = 0;
	int resetCallCount = 0;
};


// private slots

void CCacheBackedCollectionTest::CollectionStructureIsTakenFromSourceTest()
{
	icomp::TSimSharedComponentPtr<CSimCountingCollectionComp> source;
	icomp::TSimSharedComponentPtr<CSimCountingCollectionComp> cache;
	icomp::TSimSharedComponentPtr<imtcache::CCacheBackedCollectionComp> collection;

	int sourceStructureMarker = 0;
	int cacheStructureMarker = 0;
	source->structurePtr = reinterpret_cast<imtbase::IHierarchicalStructure*>(&sourceStructureMarker);
	cache->structurePtr = reinterpret_cast<imtbase::IHierarchicalStructure*>(&cacheStructureMarker);

	source->InitComponent();
	cache->InitComponent();
	collection->SetRef("SourceCollection", source);
	collection->SetRef("CacheCollection", cache);
	collection->InitComponent();

	QCOMPARE(collection->GetCollectionStructure(), source->structurePtr);
	QCOMPARE(source->structureCallCount, 1);
	QCOMPARE(cache->structureCallCount, 0);
}


void CCacheBackedCollectionTest::ResetObjectIdsIsForwardedToSourceTest()
{
	icomp::TSimSharedComponentPtr<CSimCountingCollectionComp> source;
	icomp::TSimSharedComponentPtr<CSimCountingCollectionComp> cache;
	icomp::TSimSharedComponentPtr<imtcache::CCacheBackedCollectionComp> collection;

	source->InitComponent();
	cache->InitComponent();
	collection->SetRef("SourceCollection", source);
	collection->SetRef("CacheCollection", cache);
	collection->InitComponent();

	collection->ResetObjectIds();

	QCOMPARE(source->resetCallCount, 1);
	QCOMPARE(cache->resetCallCount, 0);
}


I_ADD_TEST(CCacheBackedCollectionTest);

