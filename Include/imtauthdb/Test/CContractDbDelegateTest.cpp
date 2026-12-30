// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "CContractDbDelegateTest.h"


// ACF includes
#include <iprm/CIdParam.h>
#include <iprm/CParamsSet.h>
#include <iprm/CTextParam.h>
#include <itest/CStandardTestExecutor.h>


// private slots

void CContractDbDelegateTest::init()
{
	m_delegatePtr = std::make_unique<DelegateComp>();
	m_delegatePtr->SetIdAttr(QByteArrayLiteral("TableName"), QByteArrayLiteral("Contracts"));
	m_delegatePtr->SetIdAttr(QByteArrayLiteral("ObjectIdColumn"), QByteArrayLiteral("Id"));
	m_delegatePtr->SetIdAttr(QByteArrayLiteral("PartiesTableName"), QByteArrayLiteral("TenantContractParties"));
	m_delegatePtr->InitComponent();
}


void CContractDbDelegateTest::cleanup()
{
	m_delegatePtr.reset();
}


void CContractDbDelegateTest::SelectionWithoutParametersHasNoConditionTest()
{
	const iprm::CParamsSet emptyParams;

	QVERIFY(!SelectionQuery(&emptyParams).isEmpty());
	QVERIFY(!SelectionQuery(&emptyParams).contains(QStringLiteral("WHERE")));
}


void CContractDbDelegateTest::ProductAndStatesAreConditionsTest()
{
	iprm::CTextParam product;
	product.SetText(QStringLiteral("Product"));

	iprm::CTextParam states;
	states.SetText(QStringLiteral("1,2"));

	iprm::CParamsSet params;
	params.SetEditableParameter(QByteArrayLiteral("ProductId"), &product);
	params.SetEditableParameter(QByteArrayLiteral("ContractStates"), &states);

	const QString query = SelectionQuery(&params);

	QVERIFY(query.contains(QStringLiteral(R"("ProductId" = )")));
	QVERIFY(query.contains(QStringLiteral(R"("State" IN (1,2))")));
}


/**
	A parameter of another type makes no selection: without its condition the selection would take the contracts of all
	products.
*/
void CContractDbDelegateTest::ProductOfAnotherTypeMakesNoSelectionTest()
{
	iprm::CIdParam product;
	product.SetId(QByteArrayLiteral("Product"));

	iprm::CParamsSet params;
	params.SetEditableParameter(QByteArrayLiteral("ProductId"), &product);

	QVERIFY(SelectionQuery(&params).isEmpty());
}


void CContractDbDelegateTest::PartyOfAnotherTypeMakesNoSelectionTest()
{
	iprm::CIdParam party;
	party.SetId(QByteArrayLiteral("Tenant"));

	iprm::CParamsSet params;
	params.SetEditableParameter(QByteArrayLiteral("PartyTenantId"), &party);

	QVERIFY(SelectionQuery(&params).isEmpty());
}


void CContractDbDelegateTest::StatesOfAnotherTypeMakesNoSelectionTest()
{
	iprm::CIdParam states;
	states.SetId(QByteArrayLiteral("1,2"));

	iprm::CParamsSet params;
	params.SetEditableParameter(QByteArrayLiteral("ContractStates"), &states);

	QVERIFY(SelectionQuery(&params).isEmpty());
}


void CContractDbDelegateTest::ListAndGranteesOfAnotherTypeMakeNoSelectionTest_data()
{
	QTest::addColumn<QByteArray>("paramId");

	for (const QByteArray& paramId : {"ListTenantId", "ListOrganization", "ListGroupIds", "ListText", "ListSentOnly", "ListExcludedId", "ListPartyId", "GranteeTenantIds", "GrantorTenantId"}){
		QTest::newRow(paramId.constData()) << paramId;
	}
}


/**
	Without its condition a list would show the contracts of all organizations, a grant would come from any contract.
*/
void CContractDbDelegateTest::ListAndGranteesOfAnotherTypeMakeNoSelectionTest()
{
	QFETCH(QByteArray, paramId);

	iprm::CIdParam param;
	param.SetId(QByteArrayLiteral("Tenant"));

	iprm::CParamsSet params;
	params.SetEditableParameter(paramId, &param);

	QVERIFY(SelectionQuery(&params).isEmpty());
}


// private methods

QString CContractDbDelegateTest::SelectionQuery(const iprm::IParamsSet* paramsPtr) const
{
	return m_delegatePtr->GetSelectionQuery(QByteArray(), 0, -1, paramsPtr);
}


I_ADD_TEST(CContractDbDelegateTest);

