// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QByteArray>


namespace imtmqtt
{


/**
	Encoding of the data types of the MQTT packets (MQTT 3.1.1, sections 1.5 and 2.2.3).
	The methods read from a buffer at an offset and move the offset past the read value; on failure the offset is not changed.
*/
class CMqttWireTools
{
public:
	/**
		Largest remaining length of a packet: 4 bytes of the variable byte integer (MQTT 3.1.1, section 2.2.3).
	*/
	static const int s_maxRemainingLength = 268435455;

	/**
		Largest length of a string or of binary data with a 2-byte length prefix.
	*/
	static const int s_maxStringLength = 65535;

	enum DecodeStatus
	{
		/**
			The value is read.
		*/
		DS_OK,

		/**
			The buffer ends before the value. The same call succeeds when more bytes come.
		*/
		DS_NEED_MORE,

		/**
			The bytes cannot be a value of the type, for example a variable byte integer longer than 4 bytes.
		*/
		DS_MALFORMED
	};

	/**
		Encode the remaining length of a packet as a variable byte integer of 1 to 4 bytes.
		\return Empty array if the length is negative or larger than s_maxRemainingLength.
	*/
	static QByteArray EncodeRemainingLength(int length);

	/**
		Decode the variable byte integer at the offset.
		\param length		Decoded value.
		\param byteCount	Number of bytes of the encoded value, 1 to 4.
		\note A value encoded with more bytes than needed (for example 0x80 0x00 for 0) is accepted, as the standard does not forbid it.
	*/
	static DecodeStatus DecodeRemainingLength(
				const QByteArray& data,
				int offset,
				int& length,
				int& byteCount);

	/**
		Append a 2-byte integer, most significant byte first.
	*/
	static void AppendUint16(QByteArray& data, quint16 value);

	/**
		Read a 2-byte integer, most significant byte first.
		\return False if fewer than 2 bytes are left.
	*/
	static bool ReadUint16(
				const QByteArray& data,
				int& offset,
				quint16& value);

	/**
		Append a string or binary data with a 2-byte length prefix. The value is not checked for UTF-8.
		\return False if the value is longer than s_maxStringLength; nothing is appended then.
	*/
	static bool AppendLengthPrefixed(QByteArray& data, const QByteArray& value);

	/**
		Read a string or binary data with a 2-byte length prefix. The value is not checked for UTF-8.
		\return False if the buffer ends before the value.
	*/
	static bool ReadLengthPrefixed(
				const QByteArray& data,
				int& offset,
				QByteArray& value);

	/**
		Check a UTF-8 encoded string of MQTT (MQTT 3.1.1, section 1.5.3): well-formed UTF-8 without the code points
		U+D800..U+DFFF and without U+0000.
	*/
	static bool IsValidUtf8String(const QByteArray& value);
};


} // namespace imtmqtt

