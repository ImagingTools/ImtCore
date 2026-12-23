// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QObject>
#include <QtTest/QtTest>

// ACF includes
#include <itest/CStandardTestExecutor.h>


/**
	Tests of the work of a thread: what a work has taken is given back when its outermost scope ends.
*/
class CThreadWorkScopeTest: public QObject
{
	Q_OBJECT
private slots:
	void FunctionsAreCalledInReverseOrderAtTheEnd();
	void NestedScopeIsAPartOfTheOuterOne();
	void NextWorkStartsEmpty();
	void ScopeOfAThreadIsItsOwn();
	void ExceptionEndsTheWork();
};


