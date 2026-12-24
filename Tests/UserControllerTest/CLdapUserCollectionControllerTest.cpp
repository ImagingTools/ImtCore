// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "CLdapUserCollectionControllerTest.h"


// STL includes
#include <atomic>

// ACF includes
#include <icomp/TSimComponentWrap.h>
#include <itest/CStandardTestExecutor.h>

// ImtCore includes
#include <imtauth/CLdapUserCollectionControllerComp.h>
#include <imtauth/CUserInfo.h>


namespace
{


/**
	The directory is a list of the test; it cannot be read until the test makes it readable, so the thread of the component changes nothing.
*/
class CTestLdapUserCollectionControllerComp: public imtauth::CLdapUserCollectionControllerComp
{
public:
	typedef imtauth::CLdapUserCollectionControllerComp BaseClass;

	I_BEGIN_COMPONENT(CTestLdapUserCollectionControllerComp);
	I_END_COMPONENT;

	using BaseClass::RemoveMissingLdapUsers;

	std::atomic<bool> m_isDirectoryReadable{false};
	mutable std::atomic<int> m_readCount{0};
	QSet<QByteArray> m_directoryUserIds;
	int m_removalCount = 0;

	// reimplemented (imtbase::IObjectCollection)
	virtual bool RemoveElements(const Ids& elementIds, const imtbase::IOperationContext* operationContextPtr = nullptr) override
	{
		++m_removalCount;

		return BaseClass::RemoveElements(elementIds, operationContextPtr);
	}

protected:
	// reimplemented (imtauth::CLdapUserCollectionControllerComp)
	virtual bool ReadLdapUserIds(QSet<QByteArray>& userIds) const override
	{
		const bool isReadable = m_isDirectoryReadable;
		if (isReadable){
			userIds = m_directoryUserIds;
		}
		++m_readCount;

		return isReadable;
	}
};


class CFixture
{
public:
	CFixture()
	{
		// The first check of the thread is the only one during a test
		controller->SetIntAttr("CheckInterval", 3600);
		controller->InitComponent();
		isThreadIdle = QTest::qWaitFor([this](){ return controller->m_readCount > 0; }, 5000);

		for (const QByteArray& userId : {QByteArrayLiteral("anna"), QByteArrayLiteral("boris"), QByteArrayLiteral("clara")}){
			imtauth::CIdentifiableUserInfo user;
			user.SetObjectUuid(userId);
			user.SetId(userId);
			controller->InsertNewObject("User", QString::fromUtf8(userId), QString(), &user, userId);
		}
	}

	bool isThreadIdle = false;
	icomp::TSimSharedComponentPtr<CTestLdapUserCollectionControllerComp> controller;
};


} // namespace


void CLdapUserCollectionControllerTest::testMissingUsers_AreRemovedTogether()
{
	CFixture fixture;
	QVERIFY(fixture.isThreadIdle);
	QCOMPARE(fixture.controller->GetElementIds().size(), 3);

	fixture.controller->m_directoryUserIds = {"boris", "dora"};
	fixture.controller->m_isDirectoryReadable = true;
	fixture.controller->RemoveMissingLdapUsers();

	QCOMPARE(fixture.controller->GetElementIds(), imtbase::ICollectionInfo::Ids({"boris"}));
	QCOMPARE(fixture.controller->m_removalCount, 1);
}


void CLdapUserCollectionControllerTest::testMissingUsers_FailedReadRemovesNothing()
{
	CFixture fixture;
	QVERIFY(fixture.isThreadIdle);

	fixture.controller->RemoveMissingLdapUsers();

	QCOMPARE(fixture.controller->GetElementIds().size(), 3);
	QCOMPARE(fixture.controller->m_removalCount, 0);
}


void CLdapUserCollectionControllerTest::testMissingUsers_NothingMissingRemovesNothing()
{
	CFixture fixture;
	QVERIFY(fixture.isThreadIdle);

	fixture.controller->m_directoryUserIds = {"anna", "boris", "clara"};
	fixture.controller->m_isDirectoryReadable = true;
	fixture.controller->RemoveMissingLdapUsers();

	QCOMPARE(fixture.controller->GetElementIds().size(), 3);
	QCOMPARE(fixture.controller->m_removalCount, 0);
}


I_ADD_TEST(CLdapUserCollectionControllerTest);


