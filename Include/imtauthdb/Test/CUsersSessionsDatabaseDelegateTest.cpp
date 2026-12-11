// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "CUsersSessionsDatabaseDelegateTest.h"


// ACF includes
#include <iprm/CIdParam.h>
#include <iprm/CParamsSet.h>
#include <iprm/CTextParam.h>
#include <itest/CStandardTestExecutor.h>

// ImtCore includes
#include <imtbase/CComplexCollectionFilter.h>
#include <imtbase/CTimeFilterParam.h>
#include <imtcol/CDocumentCollectionFilter.h>
#include <imtcol/CObjectIdFilter.h>


// private slots

void CUsersSessionsDatabaseDelegateTest::init()
{
	m_delegatePtr = std::make_unique<DelegateComp>();
	m_delegatePtr->SetIdAttr(QByteArrayLiteral("TableName"), QByteArrayLiteral("UserSessions"));
	m_delegatePtr->SetIdAttr(QByteArrayLiteral("ObjectIdColumn"), QByteArrayLiteral("Id"));
	m_delegatePtr->InitComponent();
}


void CUsersSessionsDatabaseDelegateTest::cleanup()
{
	m_delegatePtr.reset();
}


void CUsersSessionsDatabaseDelegateTest::SelectionWithoutParametersReadsAllSessionsTest()
{
	QCOMPARE(SelectionQuery(nullptr), QStringLiteral(R"(SELECT * FROM "UserSessions"   )"));

	const iprm::CParamsSet emptyParams;
	QCOMPARE(SelectionQuery(&emptyParams), QStringLiteral(R"(SELECT * FROM "UserSessions"   )"));
}


void CUsersSessionsDatabaseDelegateTest::SelectionByIdEncodesTheIdTest()
{
	QCOMPARE(
				QString(m_delegatePtr->GetSelectionQuery(QByteArrayLiteral("Al'pha"))),
				QStringLiteral(R"(SELECT * FROM "UserSessions" WHERE "Id" = 'Al''pha')")
	);
}


void CUsersSessionsDatabaseDelegateTest::ObjectIdFilterSelectsTheListedSessionsTest()
{
	imtcol::CObjectIdFilter objectIdFilter;
	objectIdFilter.SetObjectIds({QByteArrayLiteral("Alpha"), QByteArrayLiteral("Beta")});
	objectIdFilter.SetConditionType(imtcol::IObjectIdFilter::CT_IN);

	iprm::CParamsSet params;
	params.SetEditableParameter(imtcol::IObjectIdFilter::PARAM_ID, &objectIdFilter);

	QCOMPARE(SelectionQuery(&params), QStringLiteral(R"(SELECT * FROM "UserSessions"  WHERE ("UserSessions"."Id" IN ('Alpha', 'Beta'))  )"));
}


/**
	An empty list with IN selects nothing, so no query is made: before, the selection read all sessions.
*/
void CUsersSessionsDatabaseDelegateTest::ObjectIdFilterWithoutIdsMakesNoSelectionTest()
{
	imtcol::CObjectIdFilter objectIdFilter;
	objectIdFilter.SetConditionType(imtcol::IObjectIdFilter::CT_IN);

	iprm::CParamsSet params;
	params.SetEditableParameter(imtcol::IObjectIdFilter::PARAM_ID, &objectIdFilter);

	QVERIFY(SelectionQuery(&params).isEmpty());
}


/**
	The sessions of a user are selected by the column "UserId", as the sessions are closed after a change of the
	password: before, the field filter was not applied and all sessions were read, or the selection failed.
*/
void CUsersSessionsDatabaseDelegateTest::FieldFilterSelectsByItsColumnTest()
{
	imtbase::CComplexCollectionFilter complexFilter;
	complexFilter.SetFilterExpression(imtbase::IComplexCollectionFilter::FilterExpression(
				{imtbase::IComplexCollectionFilter::FieldFilter(QByteArrayLiteral("UserId"), QStringLiteral("User"))}));

	iprm::CParamsSet params;
	params.SetEditableParameter(QByteArrayLiteral("ComplexFilter"), &complexFilter);

	QCOMPARE(SelectionQuery(&params), QStringLiteral(R"(SELECT * FROM "UserSessions"  WHERE (("UserId") = 'User')  )"));
}


void CUsersSessionsDatabaseDelegateTest::TimeFilterSelectsByCreationDateTest()
{
	imtbase::CTimeFilterParam timeFilterParam;
	timeFilterParam.SetTimeRange(imtbase::CTimeRange(
				QDateTime(QDate(2026, 1, 1), QTime(0, 0), QTimeZone::UTC),
				QDateTime(QDate(2026, 1, 2), QTime(0, 0), QTimeZone::UTC)));

	imtbase::CComplexCollectionFilter complexFilter;
	complexFilter.SetTimeFilter(timeFilterParam);

	iprm::CParamsSet params;
	params.SetEditableParameter(QByteArrayLiteral("ComplexFilter"), &complexFilter);

	QCOMPARE(
				SelectionQuery(&params),
				QStringLiteral(R"(SELECT * FROM "UserSessions"  WHERE (CAST("CreationDate" AS TIMESTAMP) >= TIMESTAMP '2026-01-01 00:00:00' AND CAST("CreationDate" AS TIMESTAMP) < TIMESTAMP '2026-01-03 00:00:00')  )")
	);
}


/**
	The IDs, the complex filter and the refresh token restrict the selection together: before, the first of them that
	was given was the only one applied.
*/
void CUsersSessionsDatabaseDelegateTest::ConditionsApplyTogetherTest()
{
	iprm::CTextParam refreshToken;
	refreshToken.SetText(QStringLiteral("Token"));

	imtcol::CObjectIdFilter objectIdFilter;
	objectIdFilter.SetObjectIds({QByteArrayLiteral("Alpha"), QByteArrayLiteral("Beta")});
	objectIdFilter.SetConditionType(imtcol::IObjectIdFilter::CT_IN);

	imtbase::CComplexCollectionFilter complexFilter;
	complexFilter.SetFilterExpression(imtbase::IComplexCollectionFilter::FilterExpression(
				{imtbase::IComplexCollectionFilter::FieldFilter(QByteArrayLiteral("UserId"), QStringLiteral("User"))}));

	iprm::CParamsSet params;
	params.SetEditableParameter(QByteArrayLiteral("RefreshToken"), &refreshToken);
	params.SetEditableParameter(imtcol::IObjectIdFilter::PARAM_ID, &objectIdFilter);
	params.SetEditableParameter(QByteArrayLiteral("ComplexFilter"), &complexFilter);

	QCOMPARE(
				SelectionQuery(&params),
				QStringLiteral(R"(SELECT * FROM "UserSessions"  WHERE ("UserSessions"."Id" IN ('Alpha', 'Beta')) AND (("UserId") = 'User') AND ("RefreshToken" = 'Token')  )")
	);
}


void CUsersSessionsDatabaseDelegateTest::RefreshTokenOfAnotherTypeMakesNoSelectionTest()
{
	iprm::CIdParam refreshToken;
	refreshToken.SetId(QByteArrayLiteral("Token"));

	iprm::CParamsSet params;
	params.SetEditableParameter(QByteArrayLiteral("RefreshToken"), &refreshToken);

	QVERIFY(SelectionQuery(&params).isEmpty());
}


// A complex filter that only carries the paging or the sorting restricts nothing.
void CUsersSessionsDatabaseDelegateTest::ComplexFilterWithoutConditionsSelectsAllTest()
{
	imtbase::CComplexCollectionFilter complexFilter;

	iprm::CParamsSet params;
	params.SetEditableParameter(QByteArrayLiteral("ComplexFilter"), &complexFilter);

	QCOMPARE(SelectionQuery(&params), QStringLiteral(R"(SELECT * FROM "UserSessions"   )"));
}


/**
	The sessions are no documents and are not removed as a set: the objects of a set operation are not selected, so the
	collection controller refuses the removal before its checks.
*/
void CUsersSessionsDatabaseDelegateTest::SetOperationMakesNoSelectionTest()
{
	imtcol::CDocumentCollectionFilter setOperationFilter;
	setOperationFilter.AddDocumentState(imtcol::IDocumentCollectionFilter::DS_ACTIVE);

	iprm::CParamsSet params;
	params.SetEditableParameter(imtcol::IDocumentCollectionFilter::SET_OPERATION_PARAM_ID, &setOperationFilter);

	QVERIFY(SelectionQuery(&params).isEmpty());
}


// private methods

QString CUsersSessionsDatabaseDelegateTest::SelectionQuery(const iprm::IParamsSet* paramsPtr) const
{
	return m_delegatePtr->GetSelectionQuery(QByteArray(), 0, -1, paramsPtr);
}


I_ADD_TEST(CUsersSessionsDatabaseDelegateTest);

