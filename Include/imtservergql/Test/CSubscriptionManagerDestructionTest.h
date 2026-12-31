// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QObject>
#include <QtTest/QtTest>

// ACF includes
#include <itest/CStandardTestExecutor.h>


/**
	The end of the subscription managers while their connection still changes: a server tells about its clients in a thread of its own.
*/
class CSubscriptionManagerDestructionTest: public QObject
{
	Q_OBJECT
private slots:
	void testDetachedWithComponent();
	void testDetachedWithComponent_WebSocket();
	void testDestroyedDuringNotifications();
	void testDestroyedDuringNotifications_WebSocket();
};


