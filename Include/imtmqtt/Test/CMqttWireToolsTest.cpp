// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "CMqttWireToolsTest.h"


// ImtCore includes
#include <imtmqtt/CMqttWireTools.h>


using imtmqtt::CMqttWireTools;


// private slots

void CMqttWireToolsTest::EncodeRemainingLengthTest_data()
{
	QTest::addColumn<int>("length");
	QTest::addColumn<QByteArray>("encoded");

	QTest::newRow("0") << 0 << QByteArray::fromHex("00");
	QTest::newRow("127") << 127 << QByteArray::fromHex("7f");
	QTest::newRow("128") << 128 << QByteArray::fromHex("8001");
	QTest::newRow("16383") << 16383 << QByteArray::fromHex("ff7f");
	QTest::newRow("16384") << 16384 << QByteArray::fromHex("808001");
	QTest::newRow("2097151") << 2097151 << QByteArray::fromHex("ffff7f");
	QTest::newRow("2097152") << 2097152 << QByteArray::fromHex("80808001");
	QTest::newRow("268435455") << 268435455 << QByteArray::fromHex("ffffff7f");
}


void CMqttWireToolsTest::EncodeRemainingLengthTest()
{
	QFETCH(int, length);
	QFETCH(QByteArray, encoded);

	QCOMPARE(CMqttWireTools::EncodeRemainingLength(length), encoded);
}


void CMqttWireToolsTest::EncodeRemainingLengthOutOfRangeTest()
{
	QVERIFY(CMqttWireTools::EncodeRemainingLength(-1).isEmpty());
	QVERIFY(CMqttWireTools::EncodeRemainingLength(CMqttWireTools::s_maxRemainingLength + 1).isEmpty());
}


void CMqttWireToolsTest::DecodeRemainingLengthTest_data()
{
	EncodeRemainingLengthTest_data();
}


void CMqttWireToolsTest::DecodeRemainingLengthTest()
{
	QFETCH(int, length);
	QFETCH(QByteArray, encoded);

	int decodedLength = -1;
	int byteCount = -1;
	QCOMPARE(CMqttWireTools::DecodeRemainingLength(encoded, 0, decodedLength, byteCount), CMqttWireTools::DS_OK);
	QCOMPARE(decodedLength, length);
	QCOMPARE(byteCount, encoded.size());
}


void CMqttWireToolsTest::DecodeRemainingLengthAtOffsetTest()
{
	// The type byte of a PUBLISH packet, then the length 321 and one byte of the next value.
	const QByteArray data = QByteArray::fromHex("30c10255");

	int length = -1;
	int byteCount = -1;
	QCOMPARE(CMqttWireTools::DecodeRemainingLength(data, 1, length, byteCount), CMqttWireTools::DS_OK);
	QCOMPARE(length, 321);
	QCOMPARE(byteCount, 2);
}


void CMqttWireToolsTest::DecodeRemainingLengthNeedMoreTest()
{
	int length = -1;
	int byteCount = -1;
	QCOMPARE(CMqttWireTools::DecodeRemainingLength(QByteArray(), 0, length, byteCount), CMqttWireTools::DS_NEED_MORE);
	QCOMPARE(CMqttWireTools::DecodeRemainingLength(QByteArray::fromHex("80"), 0, length, byteCount), CMqttWireTools::DS_NEED_MORE);
	QCOMPARE(CMqttWireTools::DecodeRemainingLength(QByteArray::fromHex("ffffff"), 0, length, byteCount), CMqttWireTools::DS_NEED_MORE);
	QCOMPARE(length, -1);
	QCOMPARE(byteCount, -1);
}


void CMqttWireToolsTest::DecodeRemainingLengthMalformedTest()
{
	int length = -1;
	int byteCount = -1;
	QCOMPARE(CMqttWireTools::DecodeRemainingLength(QByteArray::fromHex("ffffffff01"), 0, length, byteCount), CMqttWireTools::DS_MALFORMED);
	QCOMPARE(CMqttWireTools::DecodeRemainingLength(QByteArray::fromHex("80808080"), 0, length, byteCount), CMqttWireTools::DS_MALFORMED);
}


void CMqttWireToolsTest::Uint16RoundTripTest()
{
	QByteArray data;
	CMqttWireTools::AppendUint16(data, 0);
	CMqttWireTools::AppendUint16(data, 0x1234);
	CMqttWireTools::AppendUint16(data, 0xFFFF);
	QCOMPARE(data, QByteArray::fromHex("00001234ffff"));

	int offset = 0;
	quint16 value = 1;
	QVERIFY(CMqttWireTools::ReadUint16(data, offset, value));
	QCOMPARE(value, quint16(0));
	QVERIFY(CMqttWireTools::ReadUint16(data, offset, value));
	QCOMPARE(value, quint16(0x1234));
	QVERIFY(CMqttWireTools::ReadUint16(data, offset, value));
	QCOMPARE(value, quint16(0xFFFF));
	QCOMPARE(offset, 6);
}


void CMqttWireToolsTest::ReadUint16ShortTest()
{
	const QByteArray data = QByteArray::fromHex("12");

	int offset = 0;
	quint16 value = 7;
	QVERIFY(!CMqttWireTools::ReadUint16(data, offset, value));
	QCOMPARE(offset, 0);
	QCOMPARE(value, quint16(7));
}


void CMqttWireToolsTest::LengthPrefixedRoundTripTest()
{
	QByteArray data;
	QVERIFY(CMqttWireTools::AppendLengthPrefixed(data, QByteArrayLiteral("MQTT")));
	QVERIFY(CMqttWireTools::AppendLengthPrefixed(data, QByteArray()));
	QVERIFY(CMqttWireTools::AppendLengthPrefixed(data, QByteArray::fromHex("00ff")));
	QCOMPARE(data, QByteArray::fromHex("00044d5154540000000200ff"));

	int offset = 0;
	QByteArray value;
	QVERIFY(CMqttWireTools::ReadLengthPrefixed(data, offset, value));
	QCOMPARE(value, QByteArrayLiteral("MQTT"));
	QVERIFY(CMqttWireTools::ReadLengthPrefixed(data, offset, value));
	QVERIFY(value.isEmpty());
	QVERIFY(CMqttWireTools::ReadLengthPrefixed(data, offset, value));
	QCOMPARE(value, QByteArray::fromHex("00ff"));
	QCOMPARE(offset, data.size());

	QByteArray longValue(CMqttWireTools::s_maxStringLength, 'a');
	QByteArray longData;
	QVERIFY(CMqttWireTools::AppendLengthPrefixed(longData, longValue));
	offset = 0;
	QVERIFY(CMqttWireTools::ReadLengthPrefixed(longData, offset, value));
	QCOMPARE(value, longValue);
}


void CMqttWireToolsTest::AppendTooLongTest()
{
	QByteArray data = QByteArrayLiteral("x");
	QVERIFY(!CMqttWireTools::AppendLengthPrefixed(data, QByteArray(CMqttWireTools::s_maxStringLength + 1, 'a')));
	QCOMPARE(data, QByteArrayLiteral("x"));
}


void CMqttWireToolsTest::ReadLengthPrefixedShortTest()
{
	// The prefix says 5 bytes, only 3 follow.
	const QByteArray data = QByteArray::fromHex("0005616263");

	int offset = 0;
	QByteArray value = QByteArrayLiteral("old");
	QVERIFY(!CMqttWireTools::ReadLengthPrefixed(data, offset, value));
	QCOMPARE(offset, 0);
	QCOMPARE(value, QByteArrayLiteral("old"));

	QVERIFY(!CMqttWireTools::ReadLengthPrefixed(QByteArray::fromHex("00"), offset, value));
}


void CMqttWireToolsTest::IsValidUtf8StringTest_data()
{
	QTest::addColumn<QByteArray>("value");
	QTest::addColumn<bool>("isValid");

	QTest::newRow("empty") << QByteArray() << true;
	QTest::newRow("ascii") << QByteArrayLiteral("devices/808260117739/up") << true;
	QTest::newRow("cyrillic") << QByteArray::fromHex("d181d187d191d182d187d0b8d0ba") << true;
	QTest::newRow("four bytes") << QByteArray::fromHex("f0aaab8b") << true;
	QTest::newRow("bom") << QByteArray::fromHex("efbbbf61") << true;
	QTest::newRow("null character") << QByteArray::fromHex("610062") << false;
	QTest::newRow("surrogate") << QByteArray::fromHex("eda080") << false;
	QTest::newRow("overlong") << QByteArray::fromHex("c0af") << false;
	QTest::newRow("truncated") << QByteArray::fromHex("d1") << false;
	QTest::newRow("stray continuation") << QByteArray::fromHex("80") << false;
	QTest::newRow("above U+10FFFF") << QByteArray::fromHex("f4908080") << false;
}


void CMqttWireToolsTest::IsValidUtf8StringTest()
{
	QFETCH(QByteArray, value);
	QFETCH(bool, isValid);

	QCOMPARE(CMqttWireTools::IsValidUtf8String(value), isValid);
}


I_ADD_TEST(CMqttWireToolsTest);

