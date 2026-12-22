// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "CFilterableCollectionWrapTest.h"


// ACF includes
#include <istd/TSingleFactory.h>
#include <ilog/CMessageContainer.h>
#include <iprm/CParamsSet.h>
#include <iprm/CTextParam.h>
#include <itest/CStandardTestExecutor.h>

// ImtCore includes
#include <imtcol/CDocumentCollectionFilter.h>
#include <imtcol/CObjectIdFilter.h>

// Test includes
#include "CTestData.h"


// private slots

void CFilterableCollectionWrapTest::init()
{
	m_collectionPtr = std::make_unique<FilterableCollection>();
	m_collectionPtr->SetOperationFlags(imtbase::IObjectCollection::OF_ALL);
	m_collectionPtr->RegisterFactory<istd::TSingleFactory<istd::IChangeable, CTestData>>(QByteArrayLiteral("TestType"));

	m_alphaId = m_collectionPtr->InsertNewObject(
				QByteArrayLiteral("TestType"),
				QStringLiteral("Alpha"),
				QString()
	);

	m_betaId = m_collectionPtr->InsertNewObject(
				QByteArrayLiteral("TestType"),
				QStringLiteral("Beta"),
				QString()
	);

	m_gammaId = m_collectionPtr->InsertNewObject(
				QByteArrayLiteral("TestType"),
				QStringLiteral("Gamma"),
				QString()
	);

	QVERIFY(!m_alphaId.isEmpty());
	QVERIFY(!m_betaId.isEmpty());
	QVERIFY(!m_gammaId.isEmpty());
}


void CFilterableCollectionWrapTest::cleanup()
{
	m_collectionPtr.reset();
}


void CFilterableCollectionWrapTest::ObjectIdFilterInSelectsTheListedObjectsTest()
{
	imtcol::CObjectIdFilter objectIdFilter;
	objectIdFilter.SetObjectIds({m_alphaId, m_gammaId});
	objectIdFilter.SetConditionType(imtcol::IObjectIdFilter::CT_IN);

	iprm::CParamsSet params;
	params.SetEditableParameter(imtcol::IObjectIdFilter::PARAM_ID, &objectIdFilter);

	QCOMPARE(SelectIds(params), QSet<QByteArray>({m_alphaId, m_gammaId}));
	QCOMPARE(m_collectionPtr->GetElementsCount(&params), 2);

	// The check of an ID before an insert counts the objects with this ID only.
	objectIdFilter.SetObjectIds({QByteArrayLiteral("unknown")});

	QCOMPARE(m_collectionPtr->GetElementsCount(&params), 0);
}


void CFilterableCollectionWrapTest::ObjectIdFilterNotInExcludesTheListedObjectsTest()
{
	imtcol::CObjectIdFilter objectIdFilter;
	objectIdFilter.SetObjectIds({m_alphaId});
	objectIdFilter.SetConditionType(imtcol::IObjectIdFilter::CT_NOT_IN);

	iprm::CParamsSet params;
	params.SetEditableParameter(imtcol::IObjectIdFilter::PARAM_ID, &objectIdFilter);

	QCOMPARE(SelectIds(params), QSet<QByteArray>({m_betaId, m_gammaId}));
	QCOMPARE(m_collectionPtr->GetElementsCount(&params), 2);
}


// An empty list selects nothing with CT_IN and does not restrict the selection with CT_NOT_IN.
void CFilterableCollectionWrapTest::ObjectIdFilterWithoutIdsTest()
{
	const QSet<QByteArray> allIds({m_alphaId, m_betaId, m_gammaId});

	imtcol::CObjectIdFilter objectIdFilter;
	objectIdFilter.SetConditionType(imtcol::IObjectIdFilter::CT_IN);

	iprm::CParamsSet params;
	params.SetEditableParameter(imtcol::IObjectIdFilter::PARAM_ID, &objectIdFilter);

	QVERIFY(SelectIds(params).isEmpty());
	QCOMPARE(m_collectionPtr->GetElementsCount(&params), 0);

	objectIdFilter.SetConditionType(imtcol::IObjectIdFilter::CT_NOT_IN);

	QCOMPARE(SelectIds(params), allIds);
	QCOMPARE(m_collectionPtr->GetElementsCount(&params), 3);
}


// A collection in memory takes no set operations, so it makes no selection for one instead of selecting all objects
void CFilterableCollectionWrapTest::SetOperationMakesNoSelectionTest()
{
	imtcol::CDocumentCollectionFilter setOperationFilter;
	setOperationFilter.AddDocumentState(imtcol::IDocumentCollectionFilter::DS_ACTIVE);

	iprm::CParamsSet params;
	params.SetEditableParameter(imtcol::IDocumentCollectionFilter::SET_OPERATION_PARAM_ID, &setOperationFilter);

	ilog::CMessageContainer selectionLog;
	QVERIFY(m_collectionPtr->GetElementIds(0, -1, &params, &selectionLog).isEmpty());
	QCOMPARE(selectionLog.GetWorstCategory(), istd::IInformationProvider::IC_ERROR);

	ilog::CMessageContainer countLog;
	QCOMPARE(m_collectionPtr->GetElementsCount(&params, &countLog), 0);
	QCOMPARE(countLog.GetWorstCategory(), istd::IInformationProvider::IC_ERROR);
}


// A parameter of another type makes no selection: without its condition the selection would take all objects
void CFilterableCollectionWrapTest::ParameterOfAnotherTypeMakesNoSelectionTest()
{
	const QByteArrayList paramIds = {
				imtcol::IObjectIdFilter::PARAM_ID,
				QByteArrayLiteral("ObjectTypeIdFilter"),
				QByteArrayLiteral("ComplexFilter")};
	for (const QByteArray& paramId : paramIds){
		iprm::CTextParam textParam;
		iprm::CParamsSet params;
		params.SetEditableParameter(paramId, &textParam);

		ilog::CMessageContainer log;
		QVERIFY2(m_collectionPtr->GetElementIds(0, -1, &params, &log).isEmpty(), paramId.constData());
		QVERIFY2(log.GetWorstCategory() == istd::IInformationProvider::IC_ERROR, paramId.constData());
		QVERIFY2(m_collectionPtr->GetElementsCount(&params) == 0, paramId.constData());
	}
}


// private methods

QSet<QByteArray> CFilterableCollectionWrapTest::SelectIds(const iprm::IParamsSet& selectionParams) const
{
	const imtbase::ICollectionInfo::Ids ids = m_collectionPtr->GetElementIds(0, -1, &selectionParams);

	return QSet<QByteArray>(ids.cbegin(), ids.cend());
}


I_ADD_TEST(CFilterableCollectionWrapTest);

