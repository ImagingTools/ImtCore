// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "CDocumentIdSqliteTest.h"


// Qt includes
#include <QtCore/QDateTime>
#include <QtCore/QVariantMap>
#include <QtSql/QSqlError>
#include <QtSql/QSqlQuery>


static const QByteArray s_quotedId = QByteArrayLiteral("o'brien");
static const QByteArray s_injectedId = QByteArrayLiteral("x') OR ('1'='1");
static const QByteArray s_injectedConditionId = QByteArrayLiteral("x' OR '1'='1");


// private slots

void CDocumentIdSqliteTest::init()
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


void CDocumentIdSqliteTest::cleanup()
{
	m_documentsPtr = nullptr;
	m_enginePtr = nullptr;
	m_enginesPtr.reset();
}


void CDocumentIdSqliteTest::RemovalOfAQuotedIdTest()
{
	QVERIFY(InsertDocument(s_quotedId, QStringLiteral("Quoted"), QStringLiteral("Active")));
	QVERIFY(InsertDocument(QByteArrayLiteral("other"), QStringLiteral("Other"), QStringLiteral("Active")));

	QVERIFY(m_documentsPtr->RemoveElements({s_quotedId}));
	QCOMPARE(GetActiveIds(), QSet<QByteArray>({QByteArrayLiteral("other")}));
}


void CDocumentIdSqliteTest::RemovalByAnInjectedIdKeepsTheOtherDocumentsTest()
{
	QVERIFY(InsertDocument(QByteArrayLiteral("a"), QStringLiteral("Alpha"), QStringLiteral("Active")));
	QVERIFY(InsertDocument(QByteArrayLiteral("b"), QStringLiteral("Beta"), QStringLiteral("Active")));

	m_documentsPtr->RemoveElements({s_injectedId});

	QCOMPARE(GetActiveIds(), QSet<QByteArray>({QByteArrayLiteral("a"), QByteArrayLiteral("b")}));
}


void CDocumentIdSqliteTest::RestoreOfAQuotedIdTest()
{
	QVERIFY(InsertDocument(s_quotedId, QStringLiteral("Quoted"), QStringLiteral("Disabled")));
	QVERIFY(InsertDocument(QByteArrayLiteral("other"), QStringLiteral("Other"), QStringLiteral("Disabled")));

	QVERIFY(m_documentsPtr->RestoreObjects({s_quotedId}));
	QCOMPARE(GetActiveIds(), QSet<QByteArray>({s_quotedId}));
}


void CDocumentIdSqliteTest::RestoreByAnInjectedIdKeepsTheOtherDocumentsTest()
{
	QVERIFY(InsertDocument(QByteArrayLiteral("a"), QStringLiteral("Alpha"), QStringLiteral("Disabled")));
	QVERIFY(InsertDocument(QByteArrayLiteral("b"), QStringLiteral("Beta"), QStringLiteral("Disabled")));

	m_documentsPtr->RestoreObjects({s_injectedId});

	QVERIFY(GetActiveIds().isEmpty());
}


void CDocumentIdSqliteTest::RenameOfAQuotedIdTest()
{
	QVERIFY(InsertDocument(s_quotedId, QStringLiteral("Quoted"), QStringLiteral("Active")));

	QVERIFY(m_documentsPtr->SetElementName(s_quotedId, QStringLiteral("Renamed")));
	QCOMPARE(GetName(s_quotedId), QStringLiteral("Renamed"));
}


void CDocumentIdSqliteTest::RenameByAnInjectedIdKeepsTheOtherNamesTest()
{
	QVERIFY(InsertDocument(QByteArrayLiteral("a"), QStringLiteral("Alpha"), QStringLiteral("Active")));
	QVERIFY(InsertDocument(QByteArrayLiteral("b"), QStringLiteral("Beta"), QStringLiteral("Active")));

	m_documentsPtr->SetElementName(s_injectedConditionId, QStringLiteral("Renamed"));

	QCOMPARE(GetName(QByteArrayLiteral("a")), QStringLiteral("Alpha"));
	QCOMPARE(GetName(QByteArrayLiteral("b")), QStringLiteral("Beta"));
}


void CDocumentIdSqliteTest::NameWithAQuoteIsStoredAsItIsTest()
{
	QVERIFY(InsertDocument(QByteArrayLiteral("a"), QStringLiteral("Alpha"), QStringLiteral("Active")));

	// Escaped once, by the delegate
	QVERIFY(m_documentsPtr->SetElementName(QByteArrayLiteral("a"), QStringLiteral("O'Brien;s")));
	QCOMPARE(GetName(QByteArrayLiteral("a")), QStringLiteral("O'Brien;s"));
}


void CDocumentIdSqliteTest::DescriptionWithAQuoteIsStoredAsItIsTest()
{
	QVERIFY(InsertDocument(QByteArrayLiteral("a"), QStringLiteral("Alpha"), QStringLiteral("Active")));

	QVERIFY(m_documentsPtr->SetElementDescription(QByteArrayLiteral("a"), QStringLiteral("O'Brien;s")));
	QCOMPARE(GetDescription(QByteArrayLiteral("a")), QStringLiteral("O'Brien;s"));
}


// private methods

bool CDocumentIdSqliteTest::InsertDocument(const QByteArray& documentId, const QString& name, const QString& state) const
{
	QVariantMap values;
	values.insert(QStringLiteral(":DocumentId"), QString::fromUtf8(documentId));
	values.insert(QStringLiteral(":Name"), name);
	values.insert(QStringLiteral(":TimeStamp"), QDateTime::currentDateTimeUtc().toString(Qt::ISODate));
	values.insert(QStringLiteral(":State"), state);

	QSqlError sqlError;
	m_enginePtr->ExecSqlQuery(
				QByteArrayLiteral(
							R"(INSERT INTO "Documents" ("DocumentId", "TypeId", "Document", "Name", "TimeStamp", "State") )"
							R"(VALUES (:DocumentId, 'Document', '{}', :Name, :TimeStamp, :State))"),
				values,
				&sqlError);
	if (sqlError.type() != QSqlError::NoError){
		qWarning() << sqlError.text();

		return false;
	}

	return true;
}


QSet<QByteArray> CDocumentIdSqliteTest::GetActiveIds() const
{
	// Read from the table: the collection lists only UUID identifiers
	QSet<QByteArray> retVal;
	QSqlError sqlError;
	QSqlQuery query = m_enginePtr->ExecSqlQuery(
				QByteArrayLiteral(R"(SELECT "DocumentId" FROM "Documents" WHERE "State" = 'Active')"),
				QVariantMap(),
				&sqlError);
	while (sqlError.type() == QSqlError::NoError && query.next()){
		retVal.insert(query.value(0).toString().toUtf8());
	}

	return retVal;
}


QString CDocumentIdSqliteTest::GetName(const QByteArray& documentId) const
{
	return GetColumnValue(documentId, QByteArrayLiteral("Name"));
}


QString CDocumentIdSqliteTest::GetDescription(const QByteArray& documentId) const
{
	return GetColumnValue(documentId, QByteArrayLiteral("Description"));
}


QString CDocumentIdSqliteTest::GetColumnValue(const QByteArray& documentId, const QByteArray& column) const
{
	QSqlError sqlError;
	QSqlQuery query = m_enginePtr->ExecSqlQuery(
				QByteArrayLiteral(R"(SELECT ")") + column + QByteArrayLiteral(R"(" FROM "Documents" WHERE "DocumentId" = :DocumentId AND "State" = 'Active')"),
				QVariantMap({{QStringLiteral(":DocumentId"), QString::fromUtf8(documentId)}}),
				&sqlError);
	if (sqlError.type() != QSqlError::NoError || !query.next()){
		return QString();
	}

	return query.value(0).toString();
}


I_ADD_TEST(CDocumentIdSqliteTest);


