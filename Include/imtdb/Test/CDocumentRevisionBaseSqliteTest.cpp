// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "CDocumentRevisionBaseSqliteTest.h"


// Qt includes
#include <QtCore/QVariantMap>
#include <QtSql/QSqlError>
#include <QtSql/QSqlQuery>
#include <QtSql/QSqlRecord>

// ACF includes
#include <iprm/CTextParam.h>
#include <iprm/ITextParam.h>

// ImtCore includes
#include <imtbase/COperationContext.h>
#include <imtbase/IRevisionController.h>
#include <imtdb/IUpdateRevisionBase.h>


namespace
{


class CRevisionBaseContext: public imtbase::COperationContext, virtual public imtdb::IUpdateRevisionBase
{
public:
	RevisionState revisionBase;

	// reimplemented (imtdb::IUpdateRevisionBase)
	virtual RevisionState GetUpdateRevisionBase() const override
	{
		return revisionBase;
	}
};


} // namespace


// private slots

void CDocumentRevisionBaseSqliteTest::init()
{
	m_enginesPtr = std::make_unique<CEngines>();
	QVERIFY(m_enginesPtr->IsValid());

	m_enginePtr = m_enginesPtr->GetCommonEngine();
	QVERIFY(m_enginePtr != nullptr);

	m_documentsPtr = m_enginesPtr->GetDocuments();
	QVERIFY(m_documentsPtr != nullptr);

	// The collection creates its table when it is used first
	QCOMPARE(m_documentsPtr->GetElementsCount(), 0);
}


void CDocumentRevisionBaseSqliteTest::cleanup()
{
	m_documentsPtr = nullptr;
	m_enginePtr = nullptr;
	m_enginesPtr.reset();
}


void CDocumentRevisionBaseSqliteTest::WriteAgainstTheCurrentRevisionsTest()
{
	const QByteArray documentId = InsertDocument(QStringLiteral("A"));
	QVERIFY(!documentId.isEmpty());
	QCOMPARE(GetCurrentRevision(documentId), 1);

	QVERIFY(WriteDocument(documentId, QStringLiteral("B"), 1, 1));
	QCOMPARE(m_documentsPtr->GetLastOperationStatus(), imtbase::IObjectCollection::OS_OK);

	QCOMPARE(GetCurrentRevision(documentId), 2);
	QCOMPARE(GetDocumentText(documentId), QStringLiteral("B"));
	QCOMPARE(GetRowCount(documentId), 2);
}


// Another client wrote revision 2 after this write was prepared against revision 1
void CDocumentRevisionBaseSqliteTest::WriteAfterAnotherRevisionWasWrittenIsRefusedTest()
{
	const QByteArray documentId = InsertDocument(QStringLiteral("A"));
	QVERIFY(!documentId.isEmpty());

	QVERIFY(WriteDocument(documentId, QStringLiteral("B")));
	QCOMPARE(GetCurrentRevision(documentId), 2);

	QVERIFY(!WriteDocument(documentId, QStringLiteral("C"), 1, 1));
	QCOMPARE(m_documentsPtr->GetLastOperationStatus(), imtbase::IObjectCollection::OS_CONFLICT);

	QCOMPARE(GetCurrentRevision(documentId), 2);
	QCOMPARE(GetDocumentText(documentId), QStringLiteral("B"));
	QCOMPARE(GetRowCount(documentId), 2);

	// Prepared against the revisions it replaces, the write is made
	QVERIFY(WriteDocument(documentId, QStringLiteral("C"), 2, 2));
	QCOMPARE(GetCurrentRevision(documentId), 3);
	QCOMPARE(GetDocumentText(documentId), QStringLiteral("C"));
}


// Another client activated revision 1 again after this write was prepared against revision 2: no new revision number
void CDocumentRevisionBaseSqliteTest::WriteAfterAnOlderRevisionWasActivatedIsRefusedTest()
{
	const QByteArray documentId = InsertDocument(QStringLiteral("A"));
	QVERIFY(!documentId.isEmpty());
	QVERIFY(WriteDocument(documentId, QStringLiteral("B")));

	const imtbase::IRevisionController* revisionControllerPtr = m_documentsPtr->GetRevisionController();
	QVERIFY(revisionControllerPtr != nullptr);
	QVERIFY(revisionControllerPtr->RestoreRevision(*m_documentsPtr, documentId, 1));
	QCOMPARE(GetCurrentRevision(documentId), 1);

	QVERIFY(!WriteDocument(documentId, QStringLiteral("C"), 2, 2));
	QCOMPARE(m_documentsPtr->GetLastOperationStatus(), imtbase::IObjectCollection::OS_CONFLICT);

	QCOMPARE(GetCurrentRevision(documentId), 1);
	QCOMPARE(GetDocumentText(documentId), QStringLiteral("A"));
	QCOMPARE(GetRowCount(documentId), 2);

	QVERIFY(WriteDocument(documentId, QStringLiteral("C"), 1, 2));
	QCOMPARE(GetCurrentRevision(documentId), 3);
	QCOMPARE(GetDocumentText(documentId), QStringLiteral("C"));
}


// A write without known revisions replaces whatever is current, as before
void CDocumentRevisionBaseSqliteTest::WriteWithoutRevisionBaseIsNotCheckedTest()
{
	const QByteArray documentId = InsertDocument(QStringLiteral("A"));
	QVERIFY(!documentId.isEmpty());

	QVERIFY(WriteDocument(documentId, QStringLiteral("B")));
	QVERIFY(WriteDocument(documentId, QStringLiteral("C")));
	QCOMPARE(m_documentsPtr->GetLastOperationStatus(), imtbase::IObjectCollection::OS_OK);

	QCOMPARE(GetCurrentRevision(documentId), 3);
	QCOMPARE(GetDocumentText(documentId), QStringLiteral("C"));
}


// private methods

QByteArray CDocumentRevisionBaseSqliteTest::InsertDocument(const QString& text) const
{
	iprm::CTextParam document;
	document.SetText(text);

	return m_documentsPtr->InsertNewObject(QByteArrayLiteral("Document"), text, QString(), &document);
}


bool CDocumentRevisionBaseSqliteTest::WriteDocument(const QByteArray& documentId, const QString& text, qint64 currentRevision, qint64 lastRevision) const
{
	iprm::CTextParam document;
	document.SetText(text);

	if (currentRevision < 0){
		return m_documentsPtr->SetObjectData(documentId, document);
	}

	CRevisionBaseContext context;
	context.revisionBase.currentRevision = currentRevision;
	context.revisionBase.lastRevision = lastRevision;

	return m_documentsPtr->SetObjectData(documentId, document, istd::IChangeable::CM_WITHOUT_REFS, &context);
}


QString CDocumentRevisionBaseSqliteTest::GetDocumentText(const QByteArray& documentId) const
{
	imtbase::IObjectCollection::DataPtr dataPtr;
	if (!m_documentsPtr->GetObjectData(documentId, dataPtr) || !dataPtr.IsValid()){
		return QString();
	}

	const iprm::ITextParam* textParamPtr = dynamic_cast<const iprm::ITextParam*>(dataPtr.GetPtr());

	return (textParamPtr != nullptr) ? textParamPtr->GetText() : QString();
}


qint64 CDocumentRevisionBaseSqliteTest::GetCurrentRevision(const QByteArray& documentId) const
{
	QVariantMap values;
	values.insert(QStringLiteral(":DocumentId"), QString::fromUtf8(documentId));

	QSqlError sqlError;
	QSqlQuery query = m_enginePtr->ExecSqlQuery(
				QByteArrayLiteral(
							R"(SELECT json_extract("RevisionInfo", '$.RevisionNumber') AS "Revision" FROM "Documents" )"
							R"(WHERE "DocumentId" = :DocumentId AND "State" <> 'InActive')"),
				values,
				&sqlError);
	if (sqlError.type() != QSqlError::NoError || !query.next()){
		return -1;
	}

	return query.record().value(QStringLiteral("Revision")).toLongLong();
}


int CDocumentRevisionBaseSqliteTest::GetRowCount(const QByteArray& documentId) const
{
	QVariantMap values;
	values.insert(QStringLiteral(":DocumentId"), QString::fromUtf8(documentId));

	QSqlError sqlError;
	QSqlQuery query = m_enginePtr->ExecSqlQuery(
				QByteArrayLiteral(R"(SELECT COUNT(*) AS "Count" FROM "Documents" WHERE "DocumentId" = :DocumentId)"),
				values,
				&sqlError);
	if (sqlError.type() != QSqlError::NoError || !query.next()){
		return -1;
	}

	return query.record().value(QStringLiteral("Count")).toInt();
}


I_ADD_TEST(CDocumentRevisionBaseSqliteTest);


