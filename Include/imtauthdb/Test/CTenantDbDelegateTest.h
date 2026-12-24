// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// STL includes
#include <memory>

// Qt includes
#include <QtTest/QtTest>

// ACF includes
#include <icomp/TSimComponentWrap.h>

// ImtCore includes
#include <imtauthdb/CTenantDbDelegateComp.h>


/**
	The organization that set another one up for its partner is written once, with the new organization. The queries are
	checked as text, no database is needed.
*/
class CTenantDbDelegateTest: public QObject
{
	Q_OBJECT

private slots:
	void init();
	void cleanup();

	void NewOrganizationStoresCreatorOrganizationTest();
	void ChangeOfOrganizationLeavesCreatorOrganizationTest();
	void DeletionReservesPreviousIdsTest();

private:
	using DelegateComp = icomp::TSimComponentWrap<imtauthdb::CTenantDbDelegateComp>;

	std::unique_ptr<DelegateComp> m_delegatePtr;
};

