// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once
#include <QtCore/QObject>
#include <QtTest/QtTest>
#include <itest/CStandardTestExecutor.h>

class CMqttPacketCodec311Test: public QObject
{
	Q_OBJECT
private slots:
	void KnownPacketsTest();
	void ConnectTest();
	void PublishTest();
	void SubscriptionPacketsTest();
	void MalformedTest_data();
	void MalformedTest();
	void UnsupportedLevelTest();
	void EncodeInvalidTest();
};
