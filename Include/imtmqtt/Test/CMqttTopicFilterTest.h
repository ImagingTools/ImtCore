// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QObject>
#include <QtTest/QtTest>

// ACF includes
#include <itest/CStandardTestExecutor.h>


/**
	Rules of the topic names and filters, MQTT 3.1.1, section 4.7.
	The table of IsMatchTest is the reference for CMqttSubscriptionTree and CMqttMemoryRetainedStoreComp: their tests
	use the same cases.
*/
class CMqttTopicFilterTest: public QObject
{
	Q_OBJECT
private slots:
	void IsValidTopicNameTest_data();
	void IsValidTopicNameTest();
	void IsValidTopicFilterTest_data();
	void IsValidTopicFilterTest();
	void IsMatchTest_data();
	void IsMatchTest();
};

