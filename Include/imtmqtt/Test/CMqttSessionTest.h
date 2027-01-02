// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once
#include <QtCore/QObject>
#include <QtTest/QtTest>
#include <itest/CStandardTestExecutor.h>

class CMqttSessionTest: public QObject
{
	Q_OBJECT
private slots:
	void OfflineQueueTest();
	void QosFlowTest();
	void PacketIdentifierTest();
	void IncomingQos2Test();
	void ClearMessagesTest();
	void ConcurrentQueueTest();
};
