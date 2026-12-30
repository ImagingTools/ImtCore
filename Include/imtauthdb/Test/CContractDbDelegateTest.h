// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// STL includes
#include <memory>

// Qt includes
#include <QtTest/QtTest>

// ACF includes
#include <icomp/TSimComponentWrap.h>
#include <iprm/IParamsSet.h>

// ImtCore includes
#include <imtauthdb/CContractDbDelegateComp.h>


/**
	The conditions that the contracts delegate adds for its parameters. The selection queries are checked as text, no
	database is needed.
*/
class CContractDbDelegateTest: public QObject
{
	Q_OBJECT

private slots:
	void init();
	void cleanup();

	void SelectionWithoutParametersHasNoConditionTest();
	void ProductAndStatesAreConditionsTest();
	void ProductOfAnotherTypeMakesNoSelectionTest();
	void PartyOfAnotherTypeMakesNoSelectionTest();
	void StatesOfAnotherTypeMakesNoSelectionTest();
	void ListAndGranteesOfAnotherTypeMakeNoSelectionTest_data();
	void ListAndGranteesOfAnotherTypeMakeNoSelectionTest();

private:
	QString SelectionQuery(const iprm::IParamsSet* paramsPtr) const;

private:
	using DelegateComp = icomp::TSimComponentWrap<imtauthdb::CContractDbDelegateComp>;

	std::unique_ptr<DelegateComp> m_delegatePtr;
};

