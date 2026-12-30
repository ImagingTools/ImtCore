// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "CDocumentCollectionFilterRepresentationTest.h"


// ACF includes
#include <itest/CStandardTestExecutor.h>

// ImtCore includes
#include <imtcol/CDocumentCollectionFilter.h>
#include <imtcol/CDocumentCollectionFilterRepresentationController.h>
#include <GeneratedFiles/imtbasesdl/SDL/1.0/CPP/DocumentCollectionFilter.h>


typedef sdl::V1_0::imtbase::DocumentState SdlState;
typedef imtcol::IDocumentCollectionFilter::DocumentStates DocumentStates;

Q_DECLARE_METATYPE(QList<SdlState>)
Q_DECLARE_METATYPE(DocumentStates)


// private slots

void CDocumentCollectionFilterRepresentationTest::StatesOfRequestAreTakenTest_data()
{
	QTest::addColumn<QList<SdlState>>("sdlStates");
	QTest::addColumn<DocumentStates>("expectedStates");

	const auto active = imtcol::IDocumentCollectionFilter::DS_ACTIVE;
	const auto inactive = imtcol::IDocumentCollectionFilter::DS_INACTIVE;
	const auto disabled = imtcol::IDocumentCollectionFilter::DS_DISABLED;

	QTest::newRow("none") << QList<SdlState>() << DocumentStates();
	QTest::newRow("active") << QList<SdlState>{SdlState::ACTIVE} << DocumentStates{active};
	QTest::newRow("inactive") << QList<SdlState>{SdlState::INACTIVE} << DocumentStates{inactive};
	QTest::newRow("disabled") << QList<SdlState>{SdlState::DISABLED} << DocumentStates{disabled};
	QTest::newRow("active and inactive") << QList<SdlState>{SdlState::ACTIVE, SdlState::INACTIVE} << DocumentStates{active, inactive};
	QTest::newRow("inactive and disabled") << QList<SdlState>{SdlState::INACTIVE, SdlState::DISABLED} << DocumentStates{inactive, disabled};
	QTest::newRow("all") << QList<SdlState>{SdlState::ACTIVE, SdlState::INACTIVE, SdlState::DISABLED} << DocumentStates{active, inactive, disabled};
}


void CDocumentCollectionFilterRepresentationTest::StatesOfRequestAreTakenTest()
{
	QFETCH(QList<SdlState>, sdlStates);
	QFETCH(DocumentStates, expectedStates);

	imtsdl::TElementList<SdlState> states;
	for (const SdlState state : std::as_const(sdlStates)){
		states << state;
	}

	sdl::V1_0::imtbase::CDocumentCollectionFilter representation;
	representation.documentStates = states;

	imtcol::CDocumentCollectionFilter filter;
	QVERIFY(imtcol::CDocumentCollectionFilterRepresentationController::DocumentCollectionFilterRepresentationToModel(representation, filter, nullptr));
	QCOMPARE(filter.GetDocumentStates(), expectedStates);
}


I_ADD_TEST(CDocumentCollectionFilterRepresentationTest);


