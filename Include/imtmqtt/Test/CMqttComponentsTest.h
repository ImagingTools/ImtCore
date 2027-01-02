// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once
#include <QtCore/QObject>
#include <QtTest/QtTest>
#include <itest/CStandardTestExecutor.h>
class CMqttComponentsTest: public QObject
{
	Q_OBJECT
private slots:
	void RetainedStore();
	void RetainedConcurrent();
	void Authenticator();
	void Authorizer();
	void Router();
	void RouterDurabilityCapability();
	void BrokerComposition();
};
