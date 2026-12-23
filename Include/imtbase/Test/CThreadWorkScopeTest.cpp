// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "CThreadWorkScopeTest.h"


// STL includes
#include <memory>
#include <stdexcept>

// Qt includes
#include <QtCore/QThread>

// ImtCore includes
#include <imtbase/CThreadWorkScope.h>


using imtbase::CThreadWorkScope;


void CThreadWorkScopeTest::FunctionsAreCalledInReverseOrderAtTheEnd()
{
	QStringList calls;
	{
		CThreadWorkScope scope;
		QVERIFY(CThreadWorkScope::IsActive());

		CThreadWorkScope::CallAtEnd([&calls](){ calls << "first"; });
		CThreadWorkScope::CallAtEnd([&calls](){ calls << "second"; });
		QVERIFY(calls.isEmpty());
	}

	QVERIFY(!CThreadWorkScope::IsActive());
	QCOMPARE(calls, QStringList({"second", "first"}));
}


void CThreadWorkScopeTest::NestedScopeIsAPartOfTheOuterOne()
{
	int callCount = 0;
	{
		CThreadWorkScope scope;
		{
			CThreadWorkScope nestedScope;
			CThreadWorkScope::CallAtEnd([&callCount](){ ++callCount; });
		}

		QVERIFY(CThreadWorkScope::IsActive());
		QCOMPARE(callCount, 0);
	}

	QCOMPARE(callCount, 1);
}


void CThreadWorkScopeTest::NextWorkStartsEmpty()
{
	int callCount = 0;
	{
		CThreadWorkScope scope;
		CThreadWorkScope::CallAtEnd([&callCount](){ ++callCount; });
	}
	{
		CThreadWorkScope scope;
	}

	QCOMPARE(callCount, 1);
}


void CThreadWorkScopeTest::ScopeOfAThreadIsItsOwn()
{
	CThreadWorkScope scope;

	bool isActive = true;
	std::unique_ptr<QThread> threadPtr(QThread::create([&isActive](){ isActive = CThreadWorkScope::IsActive(); }));
	threadPtr->start();
	QVERIFY(threadPtr->wait(10000));

	QVERIFY(!isActive);
	QVERIFY(CThreadWorkScope::IsActive());
}


void CThreadWorkScopeTest::ExceptionEndsTheWork()
{
	int callCount = 0;
	try{
		CThreadWorkScope scope;
		CThreadWorkScope::CallAtEnd([&callCount](){ ++callCount; });

		throw std::runtime_error("failure of the work");
	}
	catch (const std::runtime_error&){
	}

	QCOMPARE(callCount, 1);
	QVERIFY(!CThreadWorkScope::IsActive());
}


I_ADD_TEST(CThreadWorkScopeTest);


