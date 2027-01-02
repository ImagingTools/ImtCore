// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QObject>
#include <QtTest/QtTest>

// ACF includes
#include <itest/CStandardTestExecutor.h>


class CMqttWireToolsTest: public QObject
{
	Q_OBJECT
private slots:
	// Variable byte integer, the table of MQTT 3.1.1, section 2.2.3
	void EncodeRemainingLengthTest_data();
	void EncodeRemainingLengthTest();
	void EncodeRemainingLengthOutOfRangeTest();
	void DecodeRemainingLengthTest_data();
	void DecodeRemainingLengthTest();
	void DecodeRemainingLengthAtOffsetTest();
	void DecodeRemainingLengthNeedMoreTest();
	void DecodeRemainingLengthMalformedTest();

	// Two-byte integer
	void Uint16RoundTripTest();
	void ReadUint16ShortTest();

	// Length-prefixed data
	void LengthPrefixedRoundTripTest();
	void AppendTooLongTest();
	void ReadLengthPrefixedShortTest();

	// UTF-8 strings, MQTT 3.1.1, section 1.5.3
	void IsValidUtf8StringTest_data();
	void IsValidUtf8StringTest();
};

