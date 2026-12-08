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
#include <imtauthdb/CUsersSessionsDatabaseDelegateComp.h>


/**
	The selection queries of the sessions delegate. They are checked as text, no database is needed.
*/
class CUsersSessionsDatabaseDelegateTest: public QObject
{
	Q_OBJECT

private slots:
	void init();
	void cleanup();

	void SelectionWithoutParametersReadsAllSessionsTest();
	void SelectionByIdEncodesTheIdTest();
	void ObjectIdFilterSelectsTheListedSessionsTest();
	void ObjectIdFilterWithoutIdsMakesNoSelectionTest();
	void FieldFilterSelectsByItsColumnTest();
	void TimeFilterSelectsByCreationDateTest();
	void ConditionsApplyTogetherTest();
	void RefreshTokenOfAnotherTypeMakesNoSelectionTest();
	void ComplexFilterWithoutConditionsSelectsAllTest();
	void SetOperationMakesNoSelectionTest();

private:
	QString SelectionQuery(const iprm::IParamsSet* paramsPtr) const;

private:
	using DelegateComp = icomp::TSimComponentWrap<imtauthdb::CUsersSessionsDatabaseDelegateComp>;

	std::unique_ptr<DelegateComp> m_delegatePtr;
};

