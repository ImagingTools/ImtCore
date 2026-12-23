// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "CDocumentRevisionBaseSqliteTest.h"


// STL includes
#include <functional>

// Qt includes
#include <QtCore/QFile>
#include <QtCore/QUuid>
#include <QtSql/QSqlDatabase>
#include <QtSql/QSqlError>
#include <QtSql/QSqlQuery>
#include <QtSql/QSqlRecord>

// ACF includes
#include <icomp/CComponentBase.h>
#include <icomp/TMakeComponentWrap.h>
#include <icomp/TSimComponentWrap.h>
#include <icomp/TSimComponentsFactory.h>
#include <imod/IModel.h>
#include <imod/TModelWrap.h>
#include <iprm/CSelectionConstraintsComp.h>
#include <iprm/CTextParam.h>
#include <iprm/ITextParam.h>
#include <iser/ISerializable.h>

// ImtCore includes
#include <imtbase/CDocumentChangeGeneratorCompBase.h>
#include <imtbase/CObjectCollection.h>
#include <imtbase/COperationChanges.h>
#include <imtbase/COperationContext.h>
#include <imtbase/IOperationDescription.h>
#include <imtbase/IRevisionController.h>
#include <imtbase/IRevisionStateProvider.h>
#include <imtbase/UpdateRevisionBase.h>
#include <imtdb/CDocumentActionJournalComp.h>
#include <imtdb/CPostgresXPathExtractorComp.h>
#include <imtdb/CSqlDatabaseDocumentDelegateComp.h>
#include <imtdb/CSqlDatabaseDocumentDelegateLegacyComp.h>
#include <imtdb/CSqlDatabaseObjectCollectionComp.h>
#include <imtdb/CSqliteXPathExtractorComp.h>
#include <imtdb/IDatabaseEngine.h>
#include <imtdb/imtdb.h>


namespace
{


/**
	Engine on one connection to a test database: SQLite in the memory, or the PostgreSQL database of the environment.
*/
class CTestDatabaseEngineComp:
			public icomp::CComponentBase,
			virtual public imtdb::IDatabaseEngine
{
public:
	typedef icomp::CComponentBase BaseClass;

	I_BEGIN_COMPONENT(CTestDatabaseEngineComp);
		I_REGISTER_INTERFACE(imtdb::IDatabaseEngine);
	I_END_COMPONENT;

	bool Open(const QString& driverId, QString& errorMessage)
	{
		m_driverId = driverId.toUtf8();
		m_connectionName = QUuid::createUuid().toString(QUuid::WithoutBraces);
		QSqlDatabase database = QSqlDatabase::addDatabase(driverId, m_connectionName);
		if (driverId == QStringLiteral("QSQLITE")){
			database.setDatabaseName(QStringLiteral(":memory:"));
		}
		else{
			const QString databaseName = qEnvironmentVariable("TEST_PG_DATABASE", QStringLiteral("documentrevision_test"));
			if (!databaseName.endsWith(QStringLiteral("_test"))){
				errorMessage = QStringLiteral("TEST_PG_DATABASE must end with _test");

				return false;
			}

			database.setHostName(qEnvironmentVariable("TEST_PG_HOST"));
			database.setPort(qEnvironmentVariableIntValue("TEST_PG_PORT") > 0 ? qEnvironmentVariableIntValue("TEST_PG_PORT") : 5432);
			database.setUserName(qEnvironmentVariable("TEST_PG_USER", QStringLiteral("postgres")));
			database.setPassword(qEnvironmentVariable("TEST_PG_PASSWORD"));
			database.setDatabaseName(databaseName);
		}

		if (!database.open()){
			errorMessage = database.lastError().text();

			return false;
		}

		return true;
	}

	void Close()
	{
		{
			QSqlDatabase database = QSqlDatabase::database(m_connectionName, false);
			database.close();
		}

		QSqlDatabase::removeDatabase(m_connectionName);
	}

	bool IsSqlite() const
	{
		return m_driverId == QByteArrayLiteral("QSQLITE");
	}

	// reimplemented (imtdb::IDatabaseEngine)
	virtual bool BeginTransaction() const override
	{
		m_isTransactionActive = QSqlDatabase::database(m_connectionName).transaction();

		return m_isTransactionActive;
	}

	virtual bool FinishTransaction() const override
	{
		m_isTransactionActive = false;

		return QSqlDatabase::database(m_connectionName).commit();
	}

	virtual bool CancelTransaction() const override
	{
		m_isTransactionActive = false;

		return QSqlDatabase::database(m_connectionName).rollback();
	}

	virtual bool IsTransactionActive() const override
	{
		return m_isTransactionActive;
	}

	virtual QByteArray GetDatabaseDriverId() const override
	{
		return m_driverId;
	}

	virtual QSqlQuery ExecSqlQuery(const QByteArray& queryString, QSqlError* sqlError = nullptr, bool isForwardOnly = false) const override
	{
		return ExecSqlQuery(queryString, QVariantMap(), sqlError, isForwardOnly);
	}

	virtual QSqlQuery ExecSqlQuery(const QByteArray& queryString, const QVariantMap& bindValues, QSqlError* sqlError = nullptr, bool isForwardOnly = false) const override
	{
		QSqlQuery query(QSqlDatabase::database(m_connectionName));
		query.setForwardOnly(isForwardOnly);
		if (bindValues.isEmpty()){
			query.exec(QString::fromUtf8(queryString));
		}
		else if (query.prepare(QString::fromUtf8(queryString))){
			for (auto iter = bindValues.constBegin(); iter != bindValues.constEnd(); ++iter){
				query.bindValue(iter.key(), iter.value());
			}

			query.exec();
		}

		if (sqlError != nullptr){
			*sqlError = query.lastError();
		}

		return query;
	}

	virtual QSqlQuery ExecSqlQueryFromFile(const QString& filePath, QSqlError* sqlError = nullptr, bool isForwardOnly = false) const override
	{
		return ExecSqlQueryFromFile(filePath, QVariantMap(), sqlError, isForwardOnly);
	}

	virtual QSqlQuery ExecSqlQueryFromFile(const QString& filePath, const QVariantMap& bindValues, QSqlError* sqlError = nullptr, bool isForwardOnly = false) const override
	{
		QFile file(filePath);
		if (!file.open(QFile::ReadOnly)){
			if (sqlError != nullptr){
				*sqlError = QSqlError(QString(), QStringLiteral("File '%1' could not be opened").arg(filePath), QSqlError::StatementError);
			}

			return QSqlQuery();
		}

		return ExecSqlQuery(file.readAll(), bindValues, sqlError, isForwardOnly);
	}

private:
	QByteArray m_driverId;
	QString m_connectionName;
	mutable bool m_isTransactionActive = false;
};


/**
	Change generator of text documents (iprm::ITextParam): one change of the key "Text".
	A test can let another client write the document after the changes were generated, before they are stored.
*/
class CTestTextChangeGeneratorComp: public imtbase::CDocumentChangeGeneratorCompBase
{
public:
	typedef imtbase::CDocumentChangeGeneratorCompBase BaseClass;

	I_BEGIN_COMPONENT(CTestTextChangeGeneratorComp);
	I_END_COMPONENT;

	int generationCount = 0;
	std::function<void()> afterGeneration;

	// reimplemented (imtbase::IDocumentChangeGenerator)
	virtual bool GenerateDocumentChanges(
				const QByteArray& operationTypeId,
				const QByteArray& documentId,
				const istd::IChangeable* documentPtr,
				imtbase::CObjectCollection& documentChangeCollection,
				QString& errorMessage,
				const iprm::IParamsSet* paramsPtr) override
	{
		const bool retVal = BaseClass::GenerateDocumentChanges(operationTypeId, documentId, documentPtr, documentChangeCollection, errorMessage, paramsPtr);

		++generationCount;
		if (afterGeneration){
			afterGeneration();
		}

		return retVal;
	}

protected:
	// reimplemented (imtbase::CDocumentChangeGeneratorCompBase)
	virtual bool CompareDocuments(
				const istd::IChangeable& oldDocument,
				const istd::IChangeable& newDocument,
				imtbase::CObjectCollection& documentChangeCollection,
				QString& errorMessage) override
	{
		const auto* oldTextPtr = dynamic_cast<const iprm::ITextParam*>(&oldDocument);
		const auto* newTextPtr = dynamic_cast<const iprm::ITextParam*>(&newDocument);
		if ((oldTextPtr == nullptr) || (newTextPtr == nullptr)){
			errorMessage = QStringLiteral("Not a text document");

			return false;
		}

		InsertTextChange(documentChangeCollection, QByteArrayLiteral("Text"), QStringLiteral("Text"), oldTextPtr->GetText(), newTextPtr->GetText());

		return true;
	}
};


/**
	Legacy delegate that stores the text of the document as it is, without a persistence component.
*/
class CTestLegacyDelegateComp: public imtdb::CSqlDatabaseDocumentDelegateLegacyComp
{
public:
	typedef imtdb::CSqlDatabaseDocumentDelegateLegacyComp BaseClass;

	I_BEGIN_COMPONENT(CTestLegacyDelegateComp);
	I_END_COMPONENT;

protected:
	// reimplemented (imtdb::CSqlDatabaseDocumentDelegateLegacyComp)
	virtual bool WriteDataToMemory(const QByteArray& /*typeId*/, const istd::IChangeable& object, QByteArray& data) const override
	{
		const auto* textPtr = dynamic_cast<const iprm::ITextParam*>(&object);
		if (textPtr == nullptr){
			return false;
		}

		data = textPtr->GetText().toUtf8();

		return true;
	}

	virtual bool ReadDataFromMemory(const QByteArray& /*typeId*/, const QByteArray& data, istd::IChangeable& object) const override
	{
		auto* textPtr = dynamic_cast<iprm::ITextParam*>(&object);
		if (textPtr == nullptr){
			return false;
		}

		textPtr->SetText(QString::fromUtf8(data));

		return true;
	}
};


typedef icomp::TSimSharedComponentPtr<imtdb::CSqlDatabaseObjectCollectionComp> CollectionPtr;


/**
	Document created by the delegates. A component without attributes: the simulated factory of iprm::CTextParamComp
	crashes with MSVC when the fixture is destroyed (initialization of its text attributes without context).
*/
typedef icomp::TMakeComponentWrap<
			imod::TModelWrap<iprm::CTextParam>,
			iprm::ITextParam,
			iser::ISerializable,
			istd::IChangeable,
			imod::IModel> CTestDocumentComp;


struct CFixture
{
	icomp::TSimSharedComponentPtr<CTestDatabaseEngineComp> engine;
	icomp::TSimSharedComponentPtr<iprm::CSelectionConstraintsComp> types;
	icomp::TSimComponentsFactory<CTestDocumentComp> documentFactory;

	// Table "Documents"
	icomp::TSimSharedComponentPtr<imtdb::CSqliteXPathExtractorComp> sqliteExtractor;
	icomp::TSimSharedComponentPtr<imtdb::CPostgresXPathExtractorComp> postgresExtractor;
	icomp::TSimSharedComponentPtr<imtdb::CSqlDatabaseDocumentDelegateComp> delegate;
	CollectionPtr documents;
	CollectionPtr otherClient;
	icomp::TSimSharedComponentPtr<CTestTextChangeGeneratorComp> generator;
	CollectionPtr generatedDocuments;

	// Tables "LegacyDocuments" and "LegacyRevisions"
	icomp::TSimSharedComponentPtr<CTestLegacyDelegateComp> legacyDelegate;
	CollectionPtr legacyDocuments;
	CollectionPtr legacyOtherClient;
	icomp::TSimSharedComponentPtr<CTestTextChangeGeneratorComp> legacyGenerator;
	CollectionPtr legacyGeneratedDocuments;
};


CFixture* s_fixturePtr = nullptr;
const QByteArray s_documentTypeId = QByteArrayLiteral("Document");


// Executes the statements of a write as the collection does: in one transaction, which is rolled back at the first error
bool ExecuteInTransaction(const QByteArray& query)
{
	CTestDatabaseEngineComp& engine = s_fixturePtr->engine.GetImpl();
	if (!engine.BeginTransaction()){
		return false;
	}

	const QStringList statements = imtdb::SplitSqlStatements(QString::fromUtf8(query));
	for (QString statement: statements){
		if (statement.isEmpty()){
			continue;
		}

		QSqlError sqlError;
		engine.ExecSqlQuery(statement.replace('\b', ';').toUtf8(), &sqlError);
		if (sqlError.type() != QSqlError::NoError){
			engine.CancelTransaction();

			return false;
		}
	}

	return engine.FinishTransaction();
}


bool Exec(const QString& statement)
{
	QSqlError sqlError;
	s_fixturePtr->engine->ExecSqlQuery(statement.toUtf8(), &sqlError);
	if (sqlError.type() != QSqlError::NoError){
		qWarning() << statement << sqlError.text();

		return false;
	}

	return true;
}


void InitCollection(CollectionPtr& collection, const icomp::IComponentSharedPtr& delegate, const icomp::IComponentSharedPtr& generator = icomp::IComponentSharedPtr())
{
	collection->SetRef("DatabaseEngine", s_fixturePtr->engine);
	collection->SetRef("ObjectDelegate", delegate);
	if (generator){
		collection->SetRef("DocumentChangeGenerator", generator);
	}
	collection->InitComponent();
}


imtbase::IObjectCollection& Documents()
{
	return s_fixturePtr->documents.GetImpl();
}


imtbase::IObjectCollection& OtherClient()
{
	return s_fixturePtr->otherClient.GetImpl();
}


imtbase::IObjectCollection& GeneratedDocuments()
{
	return s_fixturePtr->generatedDocuments.GetImpl();
}


CTestTextChangeGeneratorComp& Generator()
{
	return s_fixturePtr->generator.GetImpl();
}


} // anonymous namespace


// private slots

void CDocumentRevisionBaseSqliteTest::initTestCase_data()
{
	QTest::addColumn<QString>("driverId");

	QTest::newRow("SQLite") << QStringLiteral("QSQLITE");
	QTest::newRow("PostgreSQL") << QStringLiteral("QPSQL");
}


void CDocumentRevisionBaseSqliteTest::init()
{
	QFETCH_GLOBAL(QString, driverId);
	if ((driverId == QStringLiteral("QPSQL")) && qEnvironmentVariableIsEmpty("TEST_PG_HOST")){
		QSKIP("TEST_PG_HOST is not set");
	}

	s_fixturePtr = new CFixture;

	s_fixturePtr->engine->InitComponent();

	QString errorMessage;
	QVERIFY2(s_fixturePtr->engine->Open(driverId, errorMessage), qPrintable(errorMessage));

	const bool isSqlite = s_fixturePtr->engine->IsSqlite();
	if (!isSqlite){
		QVERIFY(Exec(QStringLiteral(R"(DROP TABLE IF EXISTS "Documents", "LegacyDocuments", "LegacyRevisions")")));
	}

	// The tables of the legacy delegate are made by the products; the revisions refer to their document (NOT NULL)
	QVERIFY(Exec(QStringLiteral(
				R"(CREATE TABLE "LegacyDocuments" ("Id" TEXT PRIMARY KEY, "TypeId" TEXT, "Name" TEXT, "Description" TEXT, )"
				R"("Added" TEXT, "LastRevisionId" TEXT))")));
	QVERIFY(Exec(QStringLiteral(
				R"(CREATE TABLE "LegacyRevisions" ("Id" TEXT PRIMARY KEY, "DocumentId" TEXT NOT NULL, "Document" TEXT, )"
				R"("RevisionNumber" INTEGER, "Comment" TEXT, "LastModified" TEXT, "Checksum" BIGINT, "OwnerName" TEXT, )"
				R"("SoftwareVersion" TEXT, "Changes" TEXT))")));

	s_fixturePtr->types->InsertMultiAttr("OptionIds", s_documentTypeId);
	s_fixturePtr->types->InsertMultiAttr("OptionNames", QStringLiteral("Document"));
	s_fixturePtr->types->InitComponent();

	auto& delegate = s_fixturePtr->delegate;
	s_fixturePtr->sqliteExtractor->InitComponent();
	s_fixturePtr->postgresExtractor->InitComponent();

	delegate->SetRef("DatabaseEngine", s_fixturePtr->engine);
	if (isSqlite){
		delegate->SetRef("SqlJsonXPathExtractor", s_fixturePtr->sqliteExtractor);
	}
	else{
		delegate->SetRef("SqlJsonXPathExtractor", s_fixturePtr->postgresExtractor);
	}
	delegate->SetRef("ObjectTypes", s_fixturePtr->types);
	delegate->InsertMultiFactory("DocumentFactories", &s_fixturePtr->documentFactory);
	delegate->SetIdAttr("TableName", "Documents");
	delegate->SetBoolAttr("AutoCreateTable", true);
	delegate->SetIdAttr("CreateTableScriptPath", isSqlite ? ":/SQL/SQLite/CreateCollectionTable.sql" : ":/SQL/Postgres/CreateCollectionTable.sql");
	delegate->SetBoolAttr("UseDataMetaInfo", false);
	delegate->SetBoolAttr("UseTenantEntityBindings", false);
	delegate->InitComponent();

	InitCollection(s_fixturePtr->documents, delegate);
	InitCollection(s_fixturePtr->otherClient, delegate);

	// The generator compares with the documents as the collection without generator reads them
	s_fixturePtr->generator->SetRef("ObjectCollection", s_fixturePtr->documents);
	s_fixturePtr->generator->InitComponent();
	InitCollection(s_fixturePtr->generatedDocuments, delegate, s_fixturePtr->generator);

	auto& legacyDelegate = s_fixturePtr->legacyDelegate;
	legacyDelegate->SetRef("DatabaseEngine", s_fixturePtr->engine);
	legacyDelegate->SetRef("ObjectTypes", s_fixturePtr->types);
	legacyDelegate->InsertMultiFactory("DocumentFactories", &s_fixturePtr->documentFactory);
	legacyDelegate->SetIdAttr("TableName", "LegacyDocuments");
	legacyDelegate->SetIdAttr("RevisionsTableName", "LegacyRevisions");
	legacyDelegate->SetIdAttr("RevisionChangesColumnId", "Changes");
	legacyDelegate->InitComponent();

	InitCollection(s_fixturePtr->legacyDocuments, legacyDelegate);
	InitCollection(s_fixturePtr->legacyOtherClient, legacyDelegate);

	s_fixturePtr->legacyGenerator->SetRef("ObjectCollection", s_fixturePtr->legacyDocuments);
	s_fixturePtr->legacyGenerator->InitComponent();
	InitCollection(s_fixturePtr->legacyGeneratedDocuments, legacyDelegate, s_fixturePtr->legacyGenerator);
}


void CDocumentRevisionBaseSqliteTest::cleanup()
{
	if (s_fixturePtr == nullptr){
		return;
	}

	s_fixturePtr->generator->afterGeneration = nullptr;
	s_fixturePtr->legacyGenerator->afterGeneration = nullptr;
	s_fixturePtr->engine->Close();

	delete s_fixturePtr;
	s_fixturePtr = nullptr;
}


void CDocumentRevisionBaseSqliteTest::WriteAgainstTheCurrentRevisionsTest()
{
	const QByteArray documentId = InsertDocument(Documents(), QStringLiteral("A"));
	QVERIFY(!documentId.isEmpty());
	QCOMPARE(GetRevisionState(Documents(), documentId), Revisions(1, 1));

	QVERIFY(WriteDocument(Documents(), documentId, QStringLiteral("B"), Revisions(1, 1)));
	QCOMPARE(Documents().GetLastOperationStatus(), imtbase::IObjectCollection::OS_OK);

	QCOMPARE(GetRevisionState(Documents(), documentId), Revisions(2, 2));
	QCOMPARE(GetDocumentText(Documents(), documentId), QStringLiteral("B"));
	QCOMPARE(GetRowStates(documentId), QStringList({QStringLiteral("InActive"), QStringLiteral("Active")}));
}


// Another client wrote revision 2 after this write was prepared against revision 1
void CDocumentRevisionBaseSqliteTest::WriteAfterAnotherRevisionWasWrittenIsRefusedTest()
{
	const QByteArray documentId = InsertDocument(Documents(), QStringLiteral("A"));
	QVERIFY(!documentId.isEmpty());

	QVERIFY(WriteDocument(OtherClient(), documentId, QStringLiteral("B")));
	QCOMPARE(GetRevisionState(Documents(), documentId), Revisions(2, 2));

	QVERIFY(!WriteDocument(Documents(), documentId, QStringLiteral("C"), Revisions(1, 1)));
	QCOMPARE(Documents().GetLastOperationStatus(), imtbase::IObjectCollection::OS_CONFLICT);

	QCOMPARE(GetRevisionState(Documents(), documentId), Revisions(2, 2));
	QCOMPARE(GetDocumentText(Documents(), documentId), QStringLiteral("B"));
	QCOMPARE(GetRowStates(documentId).count(), 2);

	// Prepared against the revisions it replaces, the write is made
	QVERIFY(WriteDocument(Documents(), documentId, QStringLiteral("C"), Revisions(2, 2)));
	QCOMPARE(GetRevisionState(Documents(), documentId), Revisions(3, 3));
	QCOMPARE(GetDocumentText(Documents(), documentId), QStringLiteral("C"));
}


// Another client activated revision 1 again after this write was prepared against revision 2: no new revision number
void CDocumentRevisionBaseSqliteTest::WriteAfterAnOlderRevisionWasActivatedIsRefusedTest()
{
	const QByteArray documentId = InsertDocument(Documents(), QStringLiteral("A"));
	QVERIFY(!documentId.isEmpty());
	QVERIFY(WriteDocument(Documents(), documentId, QStringLiteral("B")));

	const imtbase::IRevisionController* revisionControllerPtr = Documents().GetRevisionController();
	QVERIFY(revisionControllerPtr != nullptr);
	QVERIFY(revisionControllerPtr->RestoreRevision(OtherClient(), documentId, 1));
	QCOMPARE(GetRevisionState(Documents(), documentId), Revisions(1, 2));

	QVERIFY(!WriteDocument(Documents(), documentId, QStringLiteral("C"), Revisions(2, 2)));
	QCOMPARE(Documents().GetLastOperationStatus(), imtbase::IObjectCollection::OS_CONFLICT);

	QCOMPARE(GetRevisionState(Documents(), documentId), Revisions(1, 2));
	QCOMPARE(GetDocumentText(Documents(), documentId), QStringLiteral("A"));
	QCOMPARE(GetRowStates(documentId).count(), 2);

	QVERIFY(WriteDocument(Documents(), documentId, QStringLiteral("C"), Revisions(1, 2)));
	QCOMPARE(GetRevisionState(Documents(), documentId), Revisions(3, 3));
	QCOMPARE(GetDocumentText(Documents(), documentId), QStringLiteral("C"));
}


// Another client deleted the document after this write was prepared: no revision number changes, only the state of the row
void CDocumentRevisionBaseSqliteTest::WriteAfterTheDocumentWasDeletedIsRefusedTest()
{
	// Deleted before the write: the collection does not find the document and makes no query
	const QByteArray documentId = InsertDocument(Documents(), QStringLiteral("A"));
	QVERIFY(!documentId.isEmpty());

	QVERIFY(OtherClient().RemoveElements({documentId}));
	QCOMPARE(GetRevisionState(Documents(), documentId), Revisions(1, 1, false));

	QVERIFY(!WriteDocument(Documents(), documentId, QStringLiteral("B"), Revisions(1, 1)));
	QCOMPARE(GetRevisionState(Documents(), documentId), Revisions(1, 1, false));
	QCOMPARE(GetRowStates(documentId), QStringList({QStringLiteral("Disabled")}));

	// Deleted between making the query and writing it: the query itself refuses the row
	const QByteArray secondId = InsertDocument(Documents(), QStringLiteral("A"));
	QVERIFY(!secondId.isEmpty());

	iprm::CTextParam document;
	document.SetText(QStringLiteral("B"));
	imtbase::COperationContext context;
	context.SetUpdateRevisionBase(Revisions(1, 1));
	const imtdb::IDatabaseObjectDelegate::NewObjectQuery objectQuery =
				s_fixturePtr->delegate->CreateUpdateObjectQueryWithParameters(Documents(), secondId, document, &context);
	QVERIFY(!objectQuery.query.isEmpty());

	QVERIFY(OtherClient().RemoveElements({secondId}));
	QVERIFY(!ExecuteInTransaction(objectQuery.query));

	QCOMPARE(GetRevisionState(Documents(), secondId), Revisions(1, 1, false));
	QCOMPARE(GetRowStates(secondId), QStringList({QStringLiteral("Disabled")}));
}


// Another client restored the deleted document after this write was prepared against the deleted one
void CDocumentRevisionBaseSqliteTest::WriteAfterTheDocumentWasRestoredIsRefusedTest()
{
	const QByteArray documentId = InsertDocument(Documents(), QStringLiteral("A"));
	QVERIFY(!documentId.isEmpty());
	QVERIFY(OtherClient().RemoveElements({documentId}));

	const imtbase::IUpdateRevisionBase::RevisionState deletedState = GetRevisionState(Documents(), documentId);
	QCOMPARE(deletedState, Revisions(1, 1, false));

	QVERIFY(OtherClient().RestoreObjects({documentId}));
	QCOMPARE(GetRevisionState(Documents(), documentId), Revisions(1, 1));

	QVERIFY(!WriteDocument(Documents(), documentId, QStringLiteral("B"), deletedState));
	QCOMPARE(Documents().GetLastOperationStatus(), imtbase::IObjectCollection::OS_CONFLICT);
	QCOMPARE(GetRowStates(documentId), QStringList({QStringLiteral("Active")}));
	QCOMPARE(GetDocumentText(Documents(), documentId), QStringLiteral("A"));

	QVERIFY(WriteDocument(Documents(), documentId, QStringLiteral("B"), Revisions(1, 1)));
	QCOMPARE(GetDocumentText(Documents(), documentId), QStringLiteral("B"));
}


// A write without known revisions replaces whatever is current, as before
void CDocumentRevisionBaseSqliteTest::WriteWithoutRevisionBaseIsNotCheckedTest()
{
	const QByteArray documentId = InsertDocument(Documents(), QStringLiteral("A"));
	QVERIFY(!documentId.isEmpty());

	QVERIFY(WriteDocument(OtherClient(), documentId, QStringLiteral("B")));
	QVERIFY(WriteDocument(Documents(), documentId, QStringLiteral("C")));
	QCOMPARE(Documents().GetLastOperationStatus(), imtbase::IObjectCollection::OS_OK);

	QCOMPARE(GetRevisionState(Documents(), documentId), Revisions(3, 3));
	QCOMPARE(GetDocumentText(Documents(), documentId), QStringLiteral("C"));
}


// Another client writes revision 2 after the collection generated the changes against revision 1: the write is repeated
void CDocumentRevisionBaseSqliteTest::GeneratedChangesDescribeTheReplacedRevisionTest()
{
	const QByteArray documentId = InsertDocument(Documents(), QStringLiteral("A"));
	QVERIFY(!documentId.isEmpty());

	bool isWritten = false;
	Generator().afterGeneration = [&isWritten, documentId, this](){
		if (!isWritten){
			isWritten = true;
			QVERIFY(WriteDocument(OtherClient(), documentId, QStringLiteral("B")));
		}
	};

	QVERIFY(WriteDocument(GeneratedDocuments(), documentId, QStringLiteral("C")));
	QCOMPARE(GeneratedDocuments().GetLastOperationStatus(), imtbase::IObjectCollection::OS_OK);
	QVERIFY(isWritten);
	QCOMPARE(Generator().generationCount, 2);

	QCOMPARE(GetRevisionState(Documents(), documentId), Revisions(3, 3));
	QCOMPARE(GetDocumentText(Documents(), documentId), QStringLiteral("C"));

	// Compared with the revision it replaced, not with the one that was current when the write started
	QCOMPARE(GetTextChange(Documents(), documentId, 3), qMakePair(QStringLiteral("B"), QStringLiteral("C")));
}


// A document that another client changes every time is not written after the third attempt
void CDocumentRevisionBaseSqliteTest::GeneratedWriteIsRepeatedAtMostThreeTimesTest()
{
	const QByteArray documentId = InsertDocument(Documents(), QStringLiteral("A"));
	QVERIFY(!documentId.isEmpty());

	int writeCount = 0;
	Generator().afterGeneration = [&writeCount, documentId, this](){
		++writeCount;
		QVERIFY(WriteDocument(OtherClient(), documentId, QStringLiteral("B%1").arg(writeCount)));
	};

	QVERIFY(!WriteDocument(GeneratedDocuments(), documentId, QStringLiteral("C")));
	QCOMPARE(GeneratedDocuments().GetLastOperationStatus(), imtbase::IObjectCollection::OS_CONFLICT);
	QCOMPARE(Generator().generationCount, 3);

	QCOMPARE(GetRevisionState(Documents(), documentId), Revisions(4, 4));
	QCOMPARE(GetDocumentText(Documents(), documentId), QStringLiteral("B3"));
}


// A caller that read the revisions itself is told about the conflict: the collection does not take newer revisions instead
void CDocumentRevisionBaseSqliteTest::RevisionBaseOfTheCallerIsKeptByTheGeneratingCollectionTest()
{
	const QByteArray documentId = InsertDocument(Documents(), QStringLiteral("A"));
	QVERIFY(!documentId.isEmpty());
	QVERIFY(WriteDocument(OtherClient(), documentId, QStringLiteral("B")));

	QVERIFY(!WriteDocument(GeneratedDocuments(), documentId, QStringLiteral("C"), Revisions(1, 1)));
	QCOMPARE(GeneratedDocuments().GetLastOperationStatus(), imtbase::IObjectCollection::OS_CONFLICT);
	QCOMPARE(Generator().generationCount, 1);
	QCOMPARE(GetDocumentText(Documents(), documentId), QStringLiteral("B"));

	QVERIFY(WriteDocument(GeneratedDocuments(), documentId, QStringLiteral("C"), Revisions(2, 2)));
	QCOMPARE(GetDocumentText(Documents(), documentId), QStringLiteral("C"));
	QCOMPARE(GetTextChange(Documents(), documentId, 3), qMakePair(QStringLiteral("B"), QStringLiteral("C")));
}


// The context that the collection makes for the generated changes keeps the document action of the caller
void CDocumentRevisionBaseSqliteTest::DocumentActionOfTheCallerIsKeptByTheGeneratingCollectionTest()
{
	icomp::TSimSharedComponentPtr<imtdb::CDocumentActionJournalComp> journal;
	journal->SetRef("DatabaseEngine", s_fixturePtr->engine);
	if (s_fixturePtr->engine->IsSqlite()){
		journal->SetRef("SqlJsonXPathExtractor", s_fixturePtr->sqliteExtractor);
	}
	else{
		journal->SetRef("SqlJsonXPathExtractor", s_fixturePtr->postgresExtractor);
	}
	journal->SetIntAttr("RetentionDays", 0);
	journal->InitComponent();

	const QByteArray tenantId = QByteArrayLiteral("tenant-a");
	const QByteArray documentActionId = journal->BeginDocumentAction(tenantId, QByteArrayLiteral("alice"), QByteArrayLiteral("test"), QStringLiteral("Write"));
	QVERIFY(!documentActionId.isEmpty());

	const QByteArray documentId = InsertDocument(Documents(), QStringLiteral("A"));
	QVERIFY(!documentId.isEmpty());

	iprm::CTextParam document;
	document.SetText(QStringLiteral("B"));

	imtbase::COperationContext context;
	context.SetTenantId(tenantId);
	context.SetDocumentActionId(documentActionId);
	QVERIFY(GeneratedDocuments().SetObjectData(documentId, document, istd::IChangeable::CM_WITHOUT_REFS, &context));
	QCOMPARE(Generator().generationCount, 1);

	QList<imtdb::IDocumentActionJournal::Entry> entries;
	QVERIFY(journal->GetEntries(tenantId, documentActionId, entries));
	QCOMPARE(entries.size(), 1);
	QCOMPARE(entries.at(0).operation, imtdb::IDocumentActionJournal::EO_UPDATED);
	QCOMPARE(entries.at(0).documentId, documentId);
	QCOMPARE(entries.at(0).revisionBefore, qlonglong(1));
	QCOMPARE(entries.at(0).revisionAfter, qlonglong(2));

	// The revision that the caller expects is kept too: a write against another revision is refused
	document.SetText(QStringLiteral("C"));
	context.SetExpectedRevision(documentId, 1);
	QVERIFY(!GeneratedDocuments().SetObjectData(documentId, document, istd::IChangeable::CM_WITHOUT_REFS, &context));
	QCOMPARE(GetDocumentText(Documents(), documentId), QStringLiteral("B"));

	QVERIFY(journal->GetEntries(tenantId, documentActionId, entries));
	QCOMPARE(entries.size(), 1);
}


// The GraphQL controllers read the revisions through the generator before they generate the changes themselves
void CDocumentRevisionBaseSqliteTest::CallerGeneratedWriteAfterAnotherRevisionIsRefusedTest()
{
	const QByteArray documentId = InsertDocument(Documents(), QStringLiteral("A"));
	QVERIFY(!documentId.isEmpty());

	iprm::CTextParam document;
	document.SetText(QStringLiteral("C"));

	imtbase::COperationContext context;
	QVERIFY(imtbase::SetUpdateRevisionBase(&Generator(), documentId, context));
	QCOMPARE(context.GetUpdateRevisionBase(), Revisions(1, 1));

	auto* changesPtr = dynamic_cast<imtbase::CObjectCollection*>(context.GetChangesCollection());
	QVERIFY(changesPtr != nullptr);
	QString errorMessage;
	QVERIFY2(Generator().GenerateDocumentChanges(QByteArrayLiteral("Update"), documentId, &document, *changesPtr, errorMessage, nullptr), qPrintable(errorMessage));
	QCOMPARE(Generator().generationCount, 1);

	QVERIFY(WriteDocument(OtherClient(), documentId, QStringLiteral("B")));

	// Changes of the caller are kept and not generated again, the conflict goes back to the caller
	QVERIFY(!GeneratedDocuments().SetObjectData(documentId, document, istd::IChangeable::CM_WITHOUT_REFS, &context));
	QCOMPARE(GeneratedDocuments().GetLastOperationStatus(), imtbase::IObjectCollection::OS_CONFLICT);
	QCOMPARE(Generator().generationCount, 1);
	QCOMPARE(GetDocumentText(Documents(), documentId), QStringLiteral("B"));

	// A provider without revisions leaves the write unchecked, and the base of an earlier read is not kept
	QVERIFY(!imtbase::SetUpdateRevisionBase(nullptr, documentId, context));
	QVERIFY(!context.GetUpdateRevisionBase().IsValid());
}


void CDocumentRevisionBaseSqliteTest::LegacyWriteAfterAnotherRevisionWasWrittenIsRefusedTest()
{
	imtbase::IObjectCollection& documents = s_fixturePtr->legacyDocuments.GetImpl();
	imtbase::IObjectCollection& otherClient = s_fixturePtr->legacyOtherClient.GetImpl();

	const QByteArray documentId = InsertDocument(documents, QStringLiteral("A"));
	QVERIFY(!documentId.isEmpty());
	QCOMPARE(GetRevisionState(documents, documentId), Revisions(1, 1));

	QVERIFY(WriteDocument(otherClient, documentId, QStringLiteral("B")));
	QCOMPARE(GetRevisionState(documents, documentId), Revisions(2, 2));

	QVERIFY(!WriteDocument(documents, documentId, QStringLiteral("C"), Revisions(1, 1)));
	QCOMPARE(documents.GetLastOperationStatus(), imtbase::IObjectCollection::OS_CONFLICT);
	QCOMPARE(GetRevisionState(documents, documentId), Revisions(2, 2));
	QCOMPARE(GetDocumentText(documents, documentId), QStringLiteral("B"));

	QVERIFY(WriteDocument(documents, documentId, QStringLiteral("C"), Revisions(2, 2)));
	QCOMPARE(GetRevisionState(documents, documentId), Revisions(3, 3));
	QCOMPARE(GetDocumentText(documents, documentId), QStringLiteral("C"));
}


void CDocumentRevisionBaseSqliteTest::LegacyWriteAfterTheDocumentWasDeletedIsRefusedTest()
{
	imtbase::IObjectCollection& documents = s_fixturePtr->legacyDocuments.GetImpl();
	imtbase::IObjectCollection& otherClient = s_fixturePtr->legacyOtherClient.GetImpl();

	const QByteArray documentId = InsertDocument(documents, QStringLiteral("A"));
	QVERIFY(!documentId.isEmpty());

	QVERIFY(otherClient.RemoveElements({documentId}));

	QVERIFY(!WriteDocument(documents, documentId, QStringLiteral("B"), Revisions(1, 1)));
	QCOMPARE(documents.GetLastOperationStatus(), imtbase::IObjectCollection::OS_CONFLICT);

	QSqlError sqlError;
	QSqlQuery query = s_fixturePtr->engine->ExecSqlQuery(
				QStringLiteral(R"(SELECT COUNT(*) FROM "LegacyRevisions" WHERE "DocumentId" = '%1')").arg(QString::fromUtf8(documentId)).toUtf8(),
				&sqlError);
	QVERIFY2(sqlError.type() == QSqlError::NoError, qPrintable(sqlError.text()));
	QVERIFY(query.next());
	QCOMPARE(query.value(0).toInt(), 1);
}


void CDocumentRevisionBaseSqliteTest::LegacyGeneratedChangesDescribeTheReplacedRevisionTest()
{
	imtbase::IObjectCollection& documents = s_fixturePtr->legacyDocuments.GetImpl();
	imtbase::IObjectCollection& generatedDocuments = s_fixturePtr->legacyGeneratedDocuments.GetImpl();
	CTestTextChangeGeneratorComp& generator = s_fixturePtr->legacyGenerator.GetImpl();

	const QByteArray documentId = InsertDocument(documents, QStringLiteral("A"));
	QVERIFY(!documentId.isEmpty());

	bool isWritten = false;
	generator.afterGeneration = [&isWritten, documentId, this](){
		if (!isWritten){
			isWritten = true;
			QVERIFY(WriteDocument(s_fixturePtr->legacyOtherClient.GetImpl(), documentId, QStringLiteral("B")));
		}
	};

	QVERIFY(WriteDocument(generatedDocuments, documentId, QStringLiteral("C")));
	QVERIFY(isWritten);
	QCOMPARE(generator.generationCount, 2);

	QCOMPARE(GetRevisionState(documents, documentId), Revisions(3, 3));
	QCOMPARE(GetDocumentText(documents, documentId), QStringLiteral("C"));
	QCOMPARE(GetTextChange(documents, documentId, 3), qMakePair(QStringLiteral("B"), QStringLiteral("C")));
}


void CDocumentRevisionBaseSqliteTest::LegacyTextsWithPlaceMarkersAreStoredAsTypedTest()
{
	imtbase::IObjectCollection& documents = s_fixturePtr->legacyDocuments.GetImpl();

	const auto readValue = [](const QString& query){
		QSqlError sqlError;
		QSqlQuery sqlQuery = s_fixturePtr->engine->ExecSqlQuery(query.toUtf8(), &sqlError);

		return sqlQuery.next() ? sqlQuery.value(0).toString() : QStringLiteral("<failed>");
	};

	const QString name = QStringLiteral("Name '%1 %2 %3 %4 %5 %6 %7 %8");
	const QString description = QStringLiteral("Description '%1 %2 %3 %4 %5 %6 %7 %8");
	iprm::CTextParam document;
	document.SetText(QStringLiteral("A"));
	const QByteArray documentId = documents.InsertNewObject(s_documentTypeId, name, description, &document);
	QVERIFY(!documentId.isEmpty());
	QCOMPARE(readValue(QStringLiteral(R"(SELECT "Name" FROM "LegacyDocuments")")), name);
	QCOMPARE(readValue(QStringLiteral(R"(SELECT "Description" FROM "LegacyDocuments")")), description);

	const QString newName = QStringLiteral("Renamed '%1 %2 %3 %4");
	QVERIFY(documents.SetElementName(documentId, newName));
	QCOMPARE(readValue(QStringLiteral(R"(SELECT "Name" FROM "LegacyDocuments")")), newName);

	const QString comment = QStringLiteral("Comment '%1 %2 %3 %4 %5 %6 %7");
	imtbase::COperationContext context;
	context.SetOperationDescription(comment);
	document.SetText(QStringLiteral("B"));
	QVERIFY(documents.SetObjectData(documentId, document, istd::IChangeable::CM_WITHOUT_REFS, &context));
	QCOMPARE(readValue(QStringLiteral(R"(SELECT "Comment" FROM "LegacyRevisions" WHERE "RevisionNumber" = 2)")), comment);

	const QString backupComment = QStringLiteral("Backup '%1 %2 %3 %4");
	QCOMPARE(s_fixturePtr->legacyDelegate->BackupRevision(documents, documentId, backupComment), 2);
	QCOMPARE(readValue(QStringLiteral(R"(SELECT "Comment" FROM "LegacyRevisions" WHERE "RevisionNumber" = 2)")), backupComment);
}


void CDocumentRevisionBaseSqliteTest::LegacyRevisionsAreListedForTheGivenDocumentOnlyTest()
{
	imtbase::IObjectCollection& documents = s_fixturePtr->legacyDocuments.GetImpl();

	const QByteArray documentId = InsertDocument(documents, QStringLiteral("A"));
	QVERIFY(!documentId.isEmpty());
	QVERIFY(WriteDocument(documents, documentId, QStringLiteral("B")));
	QVERIFY(!InsertDocument(documents, QStringLiteral("Other")).isEmpty());

	const imtbase::IRevisionController::RevisionInfoList revisions = s_fixturePtr->legacyDelegate->GetRevisionInfoList(documents, documentId);
	QCOMPARE(int(revisions.size()), 2);
	QCOMPARE(int(revisions[0].revision), 2);
	QCOMPARE(int(revisions[1].revision), 1);

	// The ID is a value and not a part of the statement
	QVERIFY(s_fixturePtr->legacyDelegate->GetRevisionInfoList(documents, "x' OR '1' = '1").isEmpty());
}


void CDocumentRevisionBaseSqliteTest::LegacyRevisionIsRestoredTest()
{
	imtbase::IObjectCollection& documents = s_fixturePtr->legacyDocuments.GetImpl();

	const QByteArray documentId = InsertDocument(documents, QStringLiteral("A"));
	QVERIFY(!documentId.isEmpty());
	QVERIFY(WriteDocument(documents, documentId, QStringLiteral("B")));

	QVERIFY(s_fixturePtr->legacyDelegate->RestoreRevision(documents, documentId, 1));
	QCOMPARE(GetRevisionState(documents, documentId), Revisions(1, 2));
	QCOMPARE(GetDocumentText(documents, documentId), QStringLiteral("A"));
	QVERIFY(!s_fixturePtr->legacyDelegate->RestoreRevision(documents, documentId, 5));
}


// private methods

QByteArray CDocumentRevisionBaseSqliteTest::InsertDocument(imtbase::IObjectCollection& collection, const QString& text) const
{
	iprm::CTextParam document;
	document.SetText(text);

	return collection.InsertNewObject(s_documentTypeId, text, QString(), &document);
}


bool CDocumentRevisionBaseSqliteTest::WriteDocument(
			imtbase::IObjectCollection& collection,
			const QByteArray& documentId,
			const QString& text,
			const imtbase::IUpdateRevisionBase::RevisionState& revisionBase) const
{
	iprm::CTextParam document;
	document.SetText(text);

	imtbase::COperationContext context;
	context.SetUpdateRevisionBase(revisionBase);

	return collection.SetObjectData(documentId, document, istd::IChangeable::CM_WITHOUT_REFS, &context);
}


QString CDocumentRevisionBaseSqliteTest::GetDocumentText(const imtbase::IObjectCollection& collection, const QByteArray& documentId) const
{
	imtbase::IObjectCollection::DataPtr dataPtr;
	if (!collection.GetObjectData(documentId, dataPtr) || !dataPtr.IsValid()){
		return QString();
	}

	const auto* textParamPtr = dynamic_cast<const iprm::ITextParam*>(dataPtr.GetPtr());

	return (textParamPtr != nullptr) ? textParamPtr->GetText() : QString();
}


imtbase::IUpdateRevisionBase::RevisionState CDocumentRevisionBaseSqliteTest::GetRevisionState(
			const imtbase::IObjectCollection& collection,
			const QByteArray& documentId) const
{
	imtbase::IUpdateRevisionBase::RevisionState retVal;

	const auto* providerPtr = dynamic_cast<const imtbase::IRevisionStateProvider*>(&collection);
	if ((providerPtr == nullptr) || !providerPtr->GetRevisionState(documentId, retVal)){
		qWarning() << "Revisions of" << documentId << "could not be read";
	}

	return retVal;
}


QPair<QString, QString> CDocumentRevisionBaseSqliteTest::GetTextChange(
			const imtbase::IObjectCollection& collection,
			const QByteArray& documentId,
			qint64 revision) const
{
	const imtbase::IRevisionController* revisionControllerPtr = collection.GetRevisionController();
	if (revisionControllerPtr == nullptr){
		return QPair<QString, QString>();
	}

	const imtbase::IRevisionController::RevisionInfoList revisions = revisionControllerPtr->GetRevisionInfoList(collection, documentId);
	for (const imtbase::IRevisionController::RevisionInfo& revisionInfo : revisions){
		if (revisionInfo.revision != revision){
			continue;
		}

		imtbase::CObjectCollection changes;
		if (!imtbase::COperationChanges::FromJson(revisionInfo.changes, changes)){
			qWarning() << "Changelog of revision" << revision << "could not be read:" << revisionInfo.changes;

			return QPair<QString, QString>();
		}

		for (const QByteArray& changeId : changes.GetElementIds()){
			imtbase::IObjectCollection::DataPtr dataPtr;
			if (changes.GetObjectData(changeId, dataPtr)){
				const auto* changePtr = dynamic_cast<const imtbase::IOperationDescription*>(dataPtr.GetPtr());
				if ((changePtr != nullptr) && (changePtr->GetKey() == QByteArrayLiteral("Text"))){
					return qMakePair(QString::fromUtf8(changePtr->GetOldValue()), QString::fromUtf8(changePtr->GetNewValue()));
				}
			}
		}
	}

	return QPair<QString, QString>();
}


QStringList CDocumentRevisionBaseSqliteTest::GetRowStates(const QByteArray& documentId) const
{
	const QString revisionExpression = s_fixturePtr->engine->IsSqlite()
				? QStringLiteral(R"(CAST(json_extract("RevisionInfo", '$.RevisionNumber') AS INTEGER))")
				: QStringLiteral(R"((("RevisionInfo"->>'RevisionNumber')::int))");

	QSqlError sqlError;
	QSqlQuery query = s_fixturePtr->engine->ExecSqlQuery(
				QStringLiteral(R"(SELECT "State" FROM "Documents" WHERE "DocumentId" = '%1' ORDER BY %2)")
							.arg(QString::fromUtf8(documentId), revisionExpression).toUtf8(),
				&sqlError);
	if (sqlError.type() != QSqlError::NoError){
		qWarning() << sqlError.text();

		return QStringList();
	}

	QStringList retVal;
	while (query.next()){
		retVal << query.value(0).toString();
	}

	return retVal;
}


imtbase::IUpdateRevisionBase::RevisionState CDocumentRevisionBaseSqliteTest::Revisions(qint64 currentRevision, qint64 lastRevision, bool isCurrentActive)
{
	imtbase::IUpdateRevisionBase::RevisionState retVal;
	retVal.currentRevision = currentRevision;
	retVal.lastRevision = lastRevision;
	retVal.isCurrentActive = isCurrentActive;

	return retVal;
}


I_ADD_TEST(CDocumentRevisionBaseSqliteTest);


