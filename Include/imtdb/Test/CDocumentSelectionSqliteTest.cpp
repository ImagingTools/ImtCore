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
#include <iprm/CTextParam.h>

// ImtCore includes
#include <imtbase/CComplexCollectionFilter.h>
#include <imtcol/CDocumentCollectionFilter.h>
#include <imtcol/CDocumentIdFilter.h>
#include <imtcol/CObjectIdFilter.h>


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
	const QByteArray activeId = InsertDocument(QStringLiteral("Alpha"), QStringLiteral("Active"));
	QVERIFY(!activeId.isEmpty());
	QVERIFY(!InsertDocument(QStringLiteral("Alpha old"), QStringLiteral("Disabled")).isEmpty());
	QVERIFY(!InsertDocument(QStringLiteral("Alpha spare"), QStringLiteral("InActive")).isEmpty());

	const QSet<QByteArray> expectedIds({activeId});

	QCOMPARE(SelectIds(nullptr), expectedIds);
	QCOMPARE(m_documentsPtr->GetElementsCount(), 1);

	const iprm::CParamsSet emptyParams;
	QCOMPARE(SelectIds(&emptyParams), expectedIds);
	QCOMPARE(m_documentsPtr->GetElementsCount(&emptyParams), 1);
}


void CDocumentSelectionSqliteTest::DocumentFilterSelectsTheGivenStatesTest()
{
	const QByteArray activeId = InsertDocument(QStringLiteral("Alpha"), QStringLiteral("Active"));
	const QByteArray disabledId = InsertDocument(QStringLiteral("Alpha old"), QStringLiteral("Disabled"));
	QVERIFY(!activeId.isEmpty());
	QVERIFY(!disabledId.isEmpty());
	QVERIFY(!InsertDocument(QStringLiteral("Alpha spare"), QStringLiteral("InActive")).isEmpty());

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
	const QByteArray alphaId = InsertDocument(QStringLiteral("Alpha"), QStringLiteral("Active"));
	QVERIFY(!alphaId.isEmpty());
	QVERIFY(!InsertDocument(QStringLiteral("Beta"), QStringLiteral("Active")).isEmpty());
	QVERIFY(!InsertDocument(QStringLiteral("Alpha old"), QStringLiteral("Disabled")).isEmpty());

	imtbase::IComplexCollectionFilter::FieldInfo nameField(QByteArrayLiteral("Name"));
	nameField.metaInfo.flags = imtbase::IComplexCollectionFilter::SO_TEXT_FILTER;

	imtbase::CComplexCollectionFilter complexFilter;
	complexFilter.SetFields({nameField});
	complexFilter.SetTextFilter(QStringLiteral("ALPHA"));

	iprm::CParamsSet params;
	params.SetEditableParameter(QByteArrayLiteral("ComplexFilter"), &complexFilter);

	QCOMPARE(SelectIds(&params), QSet<QByteArray>({alphaId}));
	QCOMPARE(m_documentsPtr->GetElementsCount(&params), 1);
}


// A condition that cannot be made fails the whole selection: nothing is selected instead of all documents
void CDocumentSelectionSqliteTest::FailingConditionFailsTheSelectionTest()
{
	QVERIFY(!InsertDocument(QStringLiteral("Alpha"), QStringLiteral("Active")).isEmpty());
	QVERIFY(!InsertDocument(QStringLiteral("Beta"), QStringLiteral("Active")).isEmpty());

	// The text filter knows the scalar and the array fields only
	imtbase::IComplexCollectionFilter::FieldInfo nameField(QByteArrayLiteral("Name"));
	nameField.metaInfo.flags = imtbase::IComplexCollectionFilter::SO_TEXT_FILTER;
	nameField.metaInfo.type = static_cast<imtbase::IComplexCollectionFilter::FieldType>(imtbase::IComplexCollectionFilter::FT_ARRAY + 1);

	imtbase::CComplexCollectionFilter complexFilter;
	complexFilter.SetFields({nameField});
	complexFilter.SetTextFilter(QStringLiteral("alpha"));

	iprm::CParamsSet params;
	params.SetEditableParameter(QByteArrayLiteral("ComplexFilter"), &complexFilter);

	ilog::CMessageContainer log;
	QVERIFY(m_documentsPtr->GetElementIds(0, -1, &params, &log).isEmpty());
	QCOMPARE(log.GetWorstCategory(), istd::IInformationProvider::IC_ERROR);

	QCOMPARE(m_documentsPtr->GetElementsCount(&params), 0);
}


// A parameter of another type fails the selection: without its condition the selection would take more documents
void CDocumentSelectionSqliteTest::ParameterOfAnotherTypeFailsTheSelectionTest()
{
	QVERIFY(!InsertDocument(QStringLiteral("Alpha"), QStringLiteral("Active")).isEmpty());

	const QByteArrayList paramIds = {
				imtcol::IObjectIdFilter::PARAM_ID,
				QByteArrayLiteral("ComplexFilter"),
				QByteArrayLiteral("DocumentFilter"),
				QByteArrayLiteral("DocumentIdFilter"),
				QByteArrayLiteral("ObjectTypeIdFilter"),
				QByteArrayLiteral("TenantFilter"),
				QByteArrayLiteral("ContractFilter"),
				imtcol::IDocumentCollectionFilter::SET_OPERATION_PARAM_ID};
	for (const QByteArray& paramId : paramIds){
		iprm::CTextParam textParam;
		iprm::CParamsSet params;
		params.SetEditableParameter(paramId, &textParam);

		ilog::CMessageContainer log;
		QVERIFY2(m_documentsPtr->GetElementIds(0, -1, &params, &log).isEmpty(), paramId.constData());
		QVERIFY2(log.GetWorstCategory() == istd::IInformationProvider::IC_ERROR, paramId.constData());
	}
}


// The listed documents are selected, and the listed documents that are not active stay out like without the filter.
void CDocumentSelectionSqliteTest::ObjectIdFilterInSelectsTheListedDocumentsTest()
{
	const QByteArray alphaId = InsertDocument(QStringLiteral("Alpha"), QStringLiteral("Active"));
	const QByteArray betaId = InsertDocument(QStringLiteral("Beta"), QStringLiteral("Active"));
	const QByteArray disabledId = InsertDocument(QStringLiteral("Alpha old"), QStringLiteral("Disabled"));
	QVERIFY(!alphaId.isEmpty());
	QVERIFY(!betaId.isEmpty());
	QVERIFY(!disabledId.isEmpty());
	QVERIFY(!InsertDocument(QStringLiteral("Gamma"), QStringLiteral("Active")).isEmpty());

	imtcol::CObjectIdFilter objectIdFilter;
	objectIdFilter.SetObjectIds({alphaId, betaId, disabledId});
	objectIdFilter.SetConditionType(imtcol::IObjectIdFilter::CT_IN);

	iprm::CParamsSet params;
	params.SetEditableParameter(imtcol::IObjectIdFilter::PARAM_ID, &objectIdFilter);

	QCOMPARE(SelectIds(&params), QSet<QByteArray>({alphaId, betaId}));
	QCOMPARE(m_documentsPtr->GetElementsCount(&params), 2);
}


void CDocumentSelectionSqliteTest::ObjectIdFilterNotInExcludesTheListedDocumentsTest()
{
	const QByteArray alphaId = InsertDocument(QStringLiteral("Alpha"), QStringLiteral("Active"));
	const QByteArray betaId = InsertDocument(QStringLiteral("Beta"), QStringLiteral("Active"));
	const QByteArray gammaId = InsertDocument(QStringLiteral("Gamma"), QStringLiteral("Active"));
	QVERIFY(!alphaId.isEmpty());
	QVERIFY(!betaId.isEmpty());
	QVERIFY(!gammaId.isEmpty());

	imtcol::CObjectIdFilter objectIdFilter;
	objectIdFilter.SetObjectIds({alphaId});
	objectIdFilter.SetConditionType(imtcol::IObjectIdFilter::CT_NOT_IN);

	iprm::CParamsSet params;
	params.SetEditableParameter(imtcol::IObjectIdFilter::PARAM_ID, &objectIdFilter);

	QCOMPARE(SelectIds(&params), QSet<QByteArray>({betaId, gammaId}));
	QCOMPARE(m_documentsPtr->GetElementsCount(&params), 2);
}


// With an empty list CT_IN makes no selection at all, and CT_NOT_IN does not restrict the selection.
void CDocumentSelectionSqliteTest::ObjectIdFilterWithoutIdsTest()
{
	const QByteArray alphaId = InsertDocument(QStringLiteral("Alpha"), QStringLiteral("Active"));
	const QByteArray betaId = InsertDocument(QStringLiteral("Beta"), QStringLiteral("Active"));
	QVERIFY(!alphaId.isEmpty());
	QVERIFY(!betaId.isEmpty());

	const QSet<QByteArray> allIds({alphaId, betaId});

	imtcol::CObjectIdFilter objectIdFilter;
	objectIdFilter.SetConditionType(imtcol::IObjectIdFilter::CT_IN);

	iprm::CParamsSet params;
	params.SetEditableParameter(imtcol::IObjectIdFilter::PARAM_ID, &objectIdFilter);

	ilog::CMessageContainer log;
	QVERIFY(m_documentsPtr->GetElementIds(0, -1, &params, &log).isEmpty());
	QCOMPARE(log.GetWorstCategory(), istd::IInformationProvider::IC_ERROR);

	QCOMPARE(m_documentsPtr->GetElementsCount(&params), 0);

	objectIdFilter.SetConditionType(imtcol::IObjectIdFilter::CT_NOT_IN);

	QCOMPARE(SelectIds(&params), allIds);
	QCOMPARE(m_documentsPtr->GetElementsCount(&params), 2);
}


// The old "DocumentIdFilter" and the "ObjectIdFilter" both apply: only the documents that both of them list are selected.
void CDocumentSelectionSqliteTest::ObjectIdAndDocumentIdFiltersApplyTogetherTest()
{
	const QByteArray alphaId = InsertDocument(QStringLiteral("Alpha"), QStringLiteral("Active"));
	const QByteArray betaId = InsertDocument(QStringLiteral("Beta"), QStringLiteral("Active"));
	const QByteArray gammaId = InsertDocument(QStringLiteral("Gamma"), QStringLiteral("Active"));
	QVERIFY(!alphaId.isEmpty());
	QVERIFY(!betaId.isEmpty());
	QVERIFY(!gammaId.isEmpty());

	imtcol::CObjectIdFilter objectIdFilter;
	objectIdFilter.SetObjectIds({alphaId, betaId});
	objectIdFilter.SetConditionType(imtcol::IObjectIdFilter::CT_IN);

	imtcol::CDocumentIdFilter documentIdFilter;
	documentIdFilter.SetDocumentIds({betaId, gammaId});
	documentIdFilter.SetConditionType(imtcol::IDocumentIdFilter::CT_IN);

	iprm::CParamsSet params;
	params.SetEditableParameter(imtcol::IObjectIdFilter::PARAM_ID, &objectIdFilter);
	params.SetEditableParameter(QByteArrayLiteral("DocumentIdFilter"), &documentIdFilter);

	QCOMPARE(SelectIds(&params), QSet<QByteArray>({betaId}));
	QCOMPARE(m_documentsPtr->GetElementsCount(&params), 1);
}


void CDocumentSelectionSqliteTest::RemovalOfASetTakesTheListedDocumentsOnlyTest()
{
	const QByteArray alphaId = InsertDocument(QStringLiteral("Alpha"), QStringLiteral("Active"));
	const QByteArray betaId = InsertDocument(QStringLiteral("Beta"), QStringLiteral("Active"));
	QVERIFY(!alphaId.isEmpty());
	QVERIFY(!betaId.isEmpty());

	imtcol::CObjectIdFilter objectIdFilter;
	objectIdFilter.SetObjectIds({alphaId});
	objectIdFilter.SetConditionType(imtcol::IObjectIdFilter::CT_IN);

	iprm::CParamsSet params;
	params.SetEditableParameter(imtcol::IObjectIdFilter::PARAM_ID, &objectIdFilter);

	QVERIFY(m_documentsPtr->RemoveElementSet(&params));
	QCOMPARE(SelectIds(nullptr), QSet<QByteArray>({betaId}));
}


/**
	Parameters that select nothing beyond the active documents, an empty set or a complex filter without conditions
	beside a document filter of the active state, do not stand for all documents: only no parameters do.
*/
void CDocumentSelectionSqliteTest::RemovalOfASetWithoutConditionsIsRefusedTest()
{
	QVERIFY(!InsertDocument(QStringLiteral("Alpha"), QStringLiteral("Active")).isEmpty());
	QVERIFY(!InsertDocument(QStringLiteral("Beta"), QStringLiteral("Active")).isEmpty());

	const iprm::CParamsSet emptyParams;
	QVERIFY(!m_documentsPtr->RemoveElementSet(&emptyParams));
	QCOMPARE(m_documentsPtr->GetElementsCount(), 2);

	imtbase::CComplexCollectionFilter complexFilter;
	imtcol::CDocumentCollectionFilter documentFilter;
	documentFilter.AddDocumentState(imtcol::IDocumentCollectionFilter::DS_ACTIVE);

	iprm::CParamsSet params;
	params.SetEditableParameter(QByteArrayLiteral("ComplexFilter"), &complexFilter);
	params.SetEditableParameter(QByteArrayLiteral("DocumentFilter"), &documentFilter);

	QVERIFY(!m_documentsPtr->RemoveElementSet(&params));
	QCOMPARE(m_documentsPtr->GetElementsCount(), 2);
}


// The restore takes the removed documents that the filter of the list selects, without a document filter of the client
void CDocumentSelectionSqliteTest::RestoreOfASetTakesTheSelectedDocumentsOnlyTest()
{
	const QByteArray alphaId = InsertDocument(QStringLiteral("Alpha"), QStringLiteral("Disabled"));
	const QByteArray betaId = InsertDocument(QStringLiteral("Beta"), QStringLiteral("Disabled"));
	QVERIFY(!alphaId.isEmpty());
	QVERIFY(!betaId.isEmpty());

	imtbase::IComplexCollectionFilter::FieldInfo nameField(QByteArrayLiteral("Name"));
	nameField.metaInfo.flags = imtbase::IComplexCollectionFilter::SO_TEXT_FILTER;

	imtbase::CComplexCollectionFilter complexFilter;
	complexFilter.SetFields({nameField});
	complexFilter.SetTextFilter(QStringLiteral("alpha"));

	iprm::CParamsSet params;
	params.SetEditableParameter(QByteArrayLiteral("ComplexFilter"), &complexFilter);

	QVERIFY(m_documentsPtr->RestoreObjectSet(&params));
	QCOMPARE(SelectIds(nullptr), QSet<QByteArray>({alphaId}));
}


// A filter without conditions does not stand for all removed documents, also not with a document filter of the client
void CDocumentSelectionSqliteTest::RestoreOfASetWithoutConditionsIsRefusedTest()
{
	QVERIFY(!InsertDocument(QStringLiteral("Alpha"), QStringLiteral("Disabled")).isEmpty());

	imtbase::CComplexCollectionFilter complexFilter;
	imtcol::CDocumentCollectionFilter documentFilter;
	documentFilter.AddDocumentState(imtcol::IDocumentCollectionFilter::DS_DISABLED);

	iprm::CParamsSet params;
	params.SetEditableParameter(QByteArrayLiteral("ComplexFilter"), &complexFilter);
	params.SetEditableParameter(QByteArrayLiteral("DocumentFilter"), &documentFilter);

	QVERIFY(!m_documentsPtr->RestoreObjectSet(&params));
	QCOMPARE(m_documentsPtr->GetElementsCount(), 0);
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

