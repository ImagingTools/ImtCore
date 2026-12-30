// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtcache/Test/CRemoteSourceTableBuilderTest.h>


// Qt includes
#include <QtCore/QFile>
#include <QtCore/QTimeZone>
#include <QtSql/QSqlQuery>

// ACF includes
#include <itest/CStandardTestExecutor.h>


constexpr int s_itemCount	= 5;
constexpr int s_pageSize	= 2;


static QByteArray GetItemId(int number)
{
	return QStringLiteral("00000000-0000-0000-0000-%1").arg(number, 12, 10, QLatin1Char('0')).toUtf8();
}


static QDateTime GetTime(int minute)
{
	return QDateTime(QDate(2026, 1, 1), QTime(0, 0), QTimeZone::utc()).addSecs(minute * 60);
}


// protected methods of the class CSimNameTableBuilderComp

// reimplemented (imtcache::CSourceCollectionCacheTableBuilderCompBase)

QStringList CSimNameTableBuilderComp::GetColumnNames() const
{
	return {QStringLiteral("Number"), QStringLiteral("DocumentId"), QStringLiteral("Name")};
}


bool CSimNameTableBuilderComp::PreparePage(const imtbase::IObjectCollection& page, QString& errorMessage) const
{
	calls << QStringLiteral("page:%1").arg(page.GetElementsCount());
	if (isPreparationFailing){
		errorMessage = QStringLiteral("no answer");
	}

	return !isPreparationFailing;
}


bool CSimNameTableBuilderComp::MapRow(const imtbase::IObjectCollectionIterator& iterator, QVariantList& rowValues) const
{
	calls << QStringLiteral("row");

	const QByteArray itemId = iterator.GetObjectId();
	const QString name = iterator.GetElementInfo(imtbase::ICollectionInfo::EIT_NAME).toString();
	rowValues = {itemId.right(12).toULongLong(), QString::fromUtf8(itemId), name};

	return !name.isEmpty();
}


bool CSimNameTableBuilderComp::RemoveDeletedRows(
			imtduckdb::IDuckConnection& connection,
			const QDateTime& lastSourceUpdateTime,
			BuildResult& result) const
{
	return !failAfterMerge && BaseClass::RemoveDeletedRows(connection, lastSourceUpdateTime, result);
}


// private slots of the class CRemoteSourceTableBuilderTest

void CRemoteSourceTableBuilderTest::init()
{
	const QString scriptPath = m_scriptDir.filePath(QStringLiteral("CreateTable.sql"));
	QFile scriptFile(scriptPath);
	QVERIFY(scriptFile.open(QFile::WriteOnly));
	scriptFile.write(R"(CREATE TABLE "${TableName}" ("Number" UBIGINT NOT NULL, "DocumentId" UUID PRIMARY KEY, "Name" VARCHAR))");
	scriptFile.close();

	m_connectionPtr.reset();
	m_providerPtr = std::make_unique<CSimDuckConnectionProvider>();
	m_connectionPtr = m_providerPtr->CreateConnection();
	QVERIFY(m_connectionPtr != nullptr);

	m_collectionPtr.reset(new icomp::TSimComponentWrap<CSimPagedCollectionComp>);
	m_collectionPtr->InitComponent();
	for (int number = 1; number <= s_itemCount; ++number){
		m_collectionPtr->SetItem(GetItemId(number), QStringLiteral("old"), GetTime(number));
	}

	InitBuilder(false);
}


/**
	The test object lives until the process exits, and DuckDB must not be closed as late as that.
*/
void CRemoteSourceTableBuilderTest::cleanup()
{
	m_builderPtr.reset();
	m_collectionPtr.reset();
	m_connectionPtr.reset();
	m_providerPtr.reset();
}


void CRemoteSourceTableBuilderTest::RebuildTakesTheLastStateOfAChangedObjectTest()
{
	// The first object is changed twice, each time after the page it was in
	m_collectionPtr->onPageGiven = [this](int pageCount){
		if (pageCount <= 2){
			m_collectionPtr->SetItem(GetItemId(1), QStringLiteral("new %1").arg(pageCount), GetTime(5 + pageCount * 10));
			m_collectionPtr->SetItem(GetItemId(5 + pageCount), QStringLiteral("added"), GetTime(6 + pageCount * 10));
		}
	};

	const imtcache::ICacheTableBuilder::BuildResult result = m_builderPtr->Rebuild(*m_connectionPtr);

	QVERIFY2(result.isOk, qPrintable(result.errorMessage));
	QCOMPARE(GetCachedNames(*m_connectionPtr), QStringList({
				QStringLiteral("1:new 2"), QStringLiteral("2:old"), QStringLiteral("3:old"), QStringLiteral("4:old"),
				QStringLiteral("5:old"), QStringLiteral("6:added"), QStringLiteral("7:added")}));
	QCOMPARE(result.rowsWritten, 7);
	QCOMPARE(result.lastSourceUpdateTime, GetTime(26));
}


void CRemoteSourceTableBuilderTest::RebuildLeavesOutAnObjectThatLostItsRowTest()
{
	m_collectionPtr->onPageGiven = [this](int pageCount){
		if (pageCount == 1){
			m_collectionPtr->SetItem(GetItemId(2), QString(), GetTime(10));
		}
	};

	const imtcache::ICacheTableBuilder::BuildResult result = m_builderPtr->Rebuild(*m_connectionPtr);

	QVERIFY2(result.isOk, qPrintable(result.errorMessage));
	QCOMPARE(GetCachedNames(*m_connectionPtr), QStringList({
				QStringLiteral("1:old"), QStringLiteral("3:old"), QStringLiteral("4:old"), QStringLiteral("5:old")}));
	QCOMPARE(result.rowsWritten, 4);
}


/**
	DuckDB keeps a deleted key as long as a transaction may still see it.
*/
void CRemoteSourceTableBuilderTest::RebuildSucceedsWhileTheCacheIsReadTest()
{
	QVERIFY(m_builderPtr->Rebuild(*m_connectionPtr).isOk);

	const std::unique_ptr<imtduckdb::IDuckConnection> readerPtr = m_providerPtr->CreateConnection();
	QVERIFY(readerPtr->BeginTransaction());
	QCOMPARE(GetCachedNames(*readerPtr).size(), s_itemCount);

	bool isChanged = false;
	m_collectionPtr->onPageGiven = [this, &isChanged](int /*pageCount*/){
		if (!isChanged){
			isChanged = true;
			m_collectionPtr->SetItem(GetItemId(1), QStringLiteral("new"), GetTime(10));
		}
	};

	const imtcache::ICacheTableBuilder::BuildResult result = m_builderPtr->Rebuild(*m_connectionPtr);
	readerPtr->CancelTransaction();

	QVERIFY2(result.isOk, qPrintable(result.errorMessage));
	QCOMPARE(GetCachedNames(*m_connectionPtr).value(0), QStringLiteral("1:new"));
}


void CRemoteSourceTableBuilderTest::UpdateTakesTheLastStateOfAChangedObjectTest()
{
	const imtcache::ICacheTableBuilder::BuildResult built = m_builderPtr->Rebuild(*m_connectionPtr);
	QVERIFY2(built.isOk, qPrintable(built.errorMessage));

	for (int number = 1; number <= 3; ++number){
		m_collectionPtr->SetItem(GetItemId(number), QStringLiteral("new"), GetTime(10 + number));
	}

	bool isChanged = false;
	m_collectionPtr->onPageGiven = [this, &isChanged](int /*pageCount*/){
		if (!isChanged){
			isChanged = true;
			m_collectionPtr->SetItem(GetItemId(1), QStringLiteral("newest"), GetTime(20));
		}
	};

	const imtcache::ICacheTableBuilder::BuildResult result = m_builderPtr->ApplyChanges(*m_connectionPtr, built.lastSourceUpdateTime);

	QVERIFY2(result.isOk, qPrintable(result.errorMessage));
	QCOMPARE(GetCachedNames(*m_connectionPtr), QStringList({
				QStringLiteral("1:newest"), QStringLiteral("2:new"), QStringLiteral("3:new"), QStringLiteral("4:old"), QStringLiteral("5:old")}));
	QCOMPARE(result.rowsWritten, 3);
	QCOMPARE(result.lastSourceUpdateTime, GetTime(20));
}


void CRemoteSourceTableBuilderTest::UpdateRemovesRowsLostBetweenPagesTest()
{
	const imtcache::ICacheTableBuilder::BuildResult built = m_builderPtr->Rebuild(*m_connectionPtr);
	QVERIFY2(built.isOk, qPrintable(built.errorMessage));

	// Both objects lose their names after the first page. There is nothing left to upsert.
	m_collectionPtr->SetItem(GetItemId(1), QStringLiteral("changed"), GetTime(11));
	m_collectionPtr->SetItem(GetItemId(2), QStringLiteral("changed"), GetTime(12));
	bool isChanged = false;
	m_collectionPtr->onPageGiven = [this, &isChanged](int /*pageCount*/){
		if (!isChanged){
			isChanged = true;
			m_collectionPtr->SetItem(GetItemId(1), QString(), GetTime(21));
			m_collectionPtr->SetItem(GetItemId(2), QString(), GetTime(22));
		}
	};

	const imtcache::ICacheTableBuilder::BuildResult result = m_builderPtr->ApplyChanges(*m_connectionPtr, built.lastSourceUpdateTime);

	QVERIFY2(result.isOk, qPrintable(result.errorMessage));
	QVERIFY(!result.wasFullRebuild);
	QCOMPARE(GetCachedNames(*m_connectionPtr), QStringList({QStringLiteral("3:old"), QStringLiteral("4:old"), QStringLiteral("5:old")}));
	QCOMPARE(result.rowsWritten, 0);
	QCOMPARE(result.rowsDeleted, 2);
	QCOMPARE(result.lastSourceUpdateTime, GetTime(22));

	QSqlQuery changes = m_connectionPtr->ExecSqlQuery(QByteArrayLiteral(
				R"(SELECT "KeyId" FROM "CacheChange" WHERE "TableName" = 'Names' AND "KeyId" IS NOT NULL ORDER BY "KeyId")"));
	QVERIFY(changes.next());
	QCOMPARE(changes.value(0).toInt(), 1);
	QVERIFY(changes.next());
	QCOMPARE(changes.value(0).toInt(), 2);
	QVERIFY(!changes.next());
}


void CRemoteSourceTableBuilderTest::FailedUpdateRollsBackLostRowsTest()
{
	const imtcache::ICacheTableBuilder::BuildResult built = m_builderPtr->Rebuild(*m_connectionPtr);
	QVERIFY2(built.isOk, qPrintable(built.errorMessage));
	const QStringList initialNames = GetCachedNames(*m_connectionPtr);

	m_collectionPtr->SetItem(GetItemId(1), QStringLiteral("changed"), GetTime(11));
	m_collectionPtr->SetItem(GetItemId(2), QStringLiteral("changed"), GetTime(12));
	m_collectionPtr->onPageGiven = [this](int /*pageCount*/){
		m_collectionPtr->SetItem(GetItemId(1), QString(), GetTime(21));
	};

	// Simulate failure after merging an upsert and a removal.
	m_builderPtr->failAfterMerge = true;
	const imtcache::ICacheTableBuilder::BuildResult result = m_builderPtr->ApplyChanges(*m_connectionPtr, built.lastSourceUpdateTime);

	QVERIFY(!result.isOk);
	QCOMPARE(result.rowsWritten, 1);
	QCOMPARE(result.rowsDeleted, 1);
	QCOMPARE(GetCachedNames(*m_connectionPtr), initialNames);
	QSqlQuery changes = m_connectionPtr->ExecSqlQuery(QByteArrayLiteral(
				R"(SELECT count(*) FROM "CacheChange" WHERE "TableName" = 'Names' AND "KeyId" IS NOT NULL)"));
	QVERIFY(changes.next());
	QCOMPARE(changes.value(0).toInt(), 0);
}


void CRemoteSourceTableBuilderTest::EachPageIsPreparedBeforeItsRowsTest()
{
	const imtcache::ICacheTableBuilder::BuildResult result = m_builderPtr->Rebuild(*m_connectionPtr);

	QVERIFY2(result.isOk, qPrintable(result.errorMessage));
	QCOMPARE(m_builderPtr->calls, QStringList({
				QStringLiteral("page:2"), QStringLiteral("row"), QStringLiteral("row"),
				QStringLiteral("page:2"), QStringLiteral("row"), QStringLiteral("row"),
				QStringLiteral("page:1"), QStringLiteral("row")}));
}


void CRemoteSourceTableBuilderTest::FailedPreparationFailsTheBuildTest()
{
	m_builderPtr->isPreparationFailing = true;

	const imtcache::ICacheTableBuilder::BuildResult result = m_builderPtr->Rebuild(*m_connectionPtr);

	QVERIFY(!result.isOk);
	QVERIFY2(result.errorMessage.contains(QStringLiteral("no answer")), qPrintable(result.errorMessage));
	QVERIFY(!m_builderPtr->calls.contains(QStringLiteral("row")));
}


/**
	The rows of removed objects are found by the ids of the source: an update without changes reads the one empty page of the
	changes and no page of the whole collection.
*/
void CRemoteSourceTableBuilderTest::UpdateRemovesRowsMissingFromSourceByIdsTest()
{
	InitBuilder(true);
	const imtcache::ICacheTableBuilder::BuildResult built = m_builderPtr->Rebuild(*m_connectionPtr);
	QVERIFY2(built.isOk, qPrintable(built.errorMessage));

	m_collectionPtr->RemoveItem(GetItemId(2));
	m_collectionPtr->RemoveItem(GetItemId(4));
	const int pageCount = m_collectionPtr->GetPageCount();

	const imtcache::ICacheTableBuilder::BuildResult result = m_builderPtr->ApplyChanges(*m_connectionPtr, built.lastSourceUpdateTime);

	QVERIFY2(result.isOk, qPrintable(result.errorMessage));
	QCOMPARE(GetCachedNames(*m_connectionPtr), QStringList({
				QStringLiteral("1:old"), QStringLiteral("3:old"), QStringLiteral("5:old")}));
	QCOMPARE(m_collectionPtr->GetPageCount() - pageCount, 1);
}


void CRemoteSourceTableBuilderTest::UpdateKeepsRowsIfTheIdsCannotBeReadTest()
{
	InitBuilder(true);
	const imtcache::ICacheTableBuilder::BuildResult built = m_builderPtr->Rebuild(*m_connectionPtr);
	QVERIFY2(built.isOk, qPrintable(built.errorMessage));

	m_collectionPtr->isIdReadFailing = true;

	const imtcache::ICacheTableBuilder::BuildResult result = m_builderPtr->ApplyChanges(*m_connectionPtr, built.lastSourceUpdateTime);

	QVERIFY(!result.isOk);
	QCOMPARE(GetCachedNames(*m_connectionPtr).size(), s_itemCount);
}


// private methods

void CRemoteSourceTableBuilderTest::InitBuilder(bool areDeletionsDetected)
{
	m_builderPtr.reset(new icomp::TSimComponentWrap<CSimNameTableBuilderComp>);
	m_builderPtr->SetRef("SourceCollection", m_collectionPtr);
	m_builderPtr->SetIdAttr("TableName", QByteArrayLiteral("Names"));
	m_builderPtr->SetIdAttr("CreateTableScriptPath", m_scriptDir.filePath(QStringLiteral("CreateTable.sql")).toUtf8());
	m_builderPtr->SetIdAttr("ObjectIdColumn", QByteArrayLiteral("DocumentId"));
	m_builderPtr->SetIdAttr("ModificationTimeField", QByteArrayLiteral("LastModified"));
	m_builderPtr->SetIdAttr("SourceIdField", QByteArrayLiteral("Id"));
	m_builderPtr->SetIdAttr("StateFilterParamId", QByteArrayLiteral("State"));
	m_builderPtr->SetIntAttr("RemoteSourcePageSize", s_pageSize);
	m_builderPtr->SetBoolAttr("ReconcileDeletions", areDeletionsDetected);
	m_builderPtr->SetBoolAttr("DetectDeletions", areDeletionsDetected);
	m_builderPtr->InitComponent();
}


QStringList CRemoteSourceTableBuilderTest::GetCachedNames(imtduckdb::IDuckConnection& connection) const
{
	QStringList retVal;
	QSqlQuery query = connection.ExecSqlQuery(QByteArrayLiteral(R"(SELECT "Number", "Name" FROM "Names" ORDER BY "Number")"));
	while (query.next()){
		retVal << query.value(0).toString() + ':' + query.value(1).toString();
	}

	return retVal;
}


I_ADD_TEST(CRemoteSourceTableBuilderTest);

