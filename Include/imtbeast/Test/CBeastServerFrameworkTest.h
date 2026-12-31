// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtTest/QtTest>

// ACF includes
#include <itest/CStandardTestExecutor.h>


/**
	Tests of the compositions BeastServerFramework and AuthorizableBeastServerFramework of ImtHttpServerVoce.
*/
class CBeastServerFrameworkTest: public QObject
{
	Q_OBJECT
private slots:
	/** The real composition answers over HTTP and WebSocket. */
	void CompositionTest();

	/** The parts that are the same as in the compositions of the old servers are changed in both. */
	void SameServerPartsTest();
	void SameAuthorizablePartsTest();
};


