// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "CDocumentSelectionSqliteTest.h"


// Qt includes
#include <QtCore/QDateTime>
#include <QtCore/QUuid>
#include <QtCore/QVariantMap>
#include <QtSql/QSqlError>

// ACF includes
#include <ilog/CMessageContainer.h>
#include <iprm/CParamsSet.h>

// ImtCore includes
#include <imtbase/CComplexCollectionFilter.h>
#include <imtcol/CDocumentCollectionFilter.h>


// private slots

void CDocumentSelectionSqliteTest::init()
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


void CDocumentSelectionSqliteTest::cleanup()
{
	m_documentsPtr = nullptr;
	m_enginePtr = nullptr;
	m_enginesPtr.reset();
}


// Without parameters, and with parameters that have no document filter, only the active documents are selected
void CDocumentSelectionSqliteTest::ActiveDocumentsAreSelectedByDefaultTest()
{
	const QByteArray activeId = InsertDocument(QStringLiteral("Water pump"), QStringLiteral("Active"));
	QVERIFY(!activeId.isEmpty());
	QVERIFY(!InsertDocument(QStringLiteral("Old pump"), QStringLiteral("Disabled")).isEmpty());
	QVERIFY(!InsertDocument(QStringLiteral("Spare pump"), QStringLiteral("InActive")).isEmpty());

	const QSet<QByteArray> expectedIds({activeId});

	QCOMPARE(SelectIds(nullptr), expectedIds);
	QCOMPARE(m_documentsPtr->GetElementsCount(), 1);

	const iprm::CParamsSet emptyParams;
	QCOMPARE(SelectIds(&emptyParams), expectedIds);
	QCOMPARE(m_documentsPtr->GetElementsCount(&emptyParams), 1);
}


void CDocumentSelectionSqliteTest::DocumentFilterSelectsTheGivenStatesTest()
{
	const QByteArray activeId = InsertDocument(QStringLiteral("Water pump"), QStringLiteral("Active"));
	const QByteArray disabledId = InsertDocument(QStringLiteral("Old pump"), QStringLiteral("Disabled"));
	QVERIFY(!activeId.isEmpty());
	QVERIFY(!disabledId.isEmpty());
	QVERIFY(!InsertDocument(QStringLiteral("Spare pump"), QStringLiteral("InActive")).isEmpty());

	imtcol::CDocumentCollectionFilter documentFilter;
	documentFilter.AddDocumentState(imtcol::IDocumentCollectionFilter::DS_DISABLED);

	iprm::CParamsSet params;
	params.SetEditableParameter(QByteArrayLiteral("DocumentFilter"), &documentFilter);

	QCOMPARE(SelectIds(&params), QSet<QByteArray>({disabledId}));
	QCOMPARE(m_documentsPtr->GetElementsCount(&params), 1);

	documentFilter.AddDocumentState(imtcol::IDocumentCollectionFilter::DS_ACTIVE);

	QCOMPARE(SelectIds(&params), QSet<QByteArray>({activeId, disabledId}));
	QCOMPARE(m_documentsPtr->GetElementsCount(&params), 2);
}


// The text of the complex filter is searched in the fields marked for it, in any case, and among the active documents only
void CDocumentSelectionSqliteTest::TextFilterSelectsMatchingActiveDocumentsTest()
{
	const QByteArray pumpId = InsertDocument(QStringLiteral("Water pump"), QStringLiteral("Active"));
	QVERIFY(!pumpId.isEmpty());
	QVERIFY(!InsertDocument(QStringLiteral("Gas meter"), QStringLiteral("Active")).isEmpty());
	QVERIFY(!InsertDocument(QStringLiteral("Old pump"), QStringLiteral("Disabled")).isEmpty());

	imtbase::IComplexCollectionFilter::FieldInfo nameField(QByteArrayLiteral("Name"));
	nameField.metaInfo.flags = imtbase::IComplexCollectionFilter::SO_TEXT_FILTER;

	imtbase::CComplexCollectionFilter complexFilter;
	complexFilter.SetFields({nameField});
	complexFilter.SetTextFilter(QStringLiteral("PUMP"));

	iprm::CParamsSet params;
	params.SetEditableParameter(QByteArrayLiteral("ComplexFilter"), &complexFilter);

	QCOMPARE(SelectIds(&params), QSet<QByteArray>({pumpId}));
	QCOMPARE(m_documentsPtr->GetElementsCount(&params), 1);
}


// A condition that cannot be made fails the whole selection: nothing is selected instead of all documents
void CDocumentSelectionSqliteTest::FailingConditionFailsTheSelectionTest()
{
	QVERIFY(!InsertDocument(QStringLiteral("Water pump"), QStringLiteral("Active")).isEmpty());
	QVERIFY(!InsertDocument(QStringLiteral("Gas meter"), QStringLiteral("Active")).isEmpty());

	// The text filter knows the scalar and the array fields only
	imtbase::IComplexCollectionFilter::FieldInfo nameField(QByteArrayLiteral("Name"));
	nameField.metaInfo.flags = imtbase::IComplexCollectionFilter::SO_TEXT_FILTER;
	nameField.metaInfo.type = static_cast<imtbase::IComplexCollectionFilter::FieldType>(imtbase::IComplexCollectionFilter::FT_ARRAY + 1);

	imtbase::CComplexCollectionFilter complexFilter;
	complexFilter.SetFields({nameField});
	complexFilter.SetTextFilter(QStringLiteral("pump"));

	iprm::CParamsSet params;
	params.SetEditableParameter(QByteArrayLiteral("ComplexFilter"), &complexFilter);

	ilog::CMessageContainer log;
	QVERIFY(m_documentsPtr->GetElementIds(0, -1, &params, &log).isEmpty());
	QCOMPARE(log.GetWorstCategory(), istd::IInformationProvider::IC_ERROR);

	QCOMPARE(m_documentsPtr->GetElementsCount(&params), 0);
}


// private methods

QByteArray CDocumentSelectionSqliteTest::InsertDocument(const QString& name, const QString& state) const
{
	const QString documentId = QUuid::createUuid().toString(QUuid::WithoutBraces);

	QVariantMap values;
	values.insert(QStringLiteral(":DocumentId"), documentId);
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

		return QByteArray();
	}

	return documentId.toUtf8();
}


QSet<QByteArray> CDocumentSelectionSqliteTest::SelectIds(const iprm::IParamsSet* selectionParamsPtr) const
{
	const imtbase::ICollectionInfo::Ids ids = m_documentsPtr->GetElementIds(0, -1, selectionParamsPtr);

	return QSet<QByteArray>(ids.cbegin(), ids.cend());
}


I_ADD_TEST(CDocumentSelectionSqliteTest);

