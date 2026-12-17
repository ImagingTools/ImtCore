// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once
#include <QtCore/QObject>
#include <QtTest/QtTest>
#include <itest/CStandardTestExecutor.h>

class CMqttSubscriptionTreeTest: public QObject
{
	Q_OBJECT
private slots:
	void MatchTest();
	void MutationTest();
	void ConcurrentTest();
	void ScaleTest();
};
