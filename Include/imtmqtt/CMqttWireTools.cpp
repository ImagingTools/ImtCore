// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtmqtt/CMqttWireTools.h>


// Qt includes
#include <QtCore/QUtf8StringView>


namespace imtmqtt
{


// public static methods

QByteArray CMqttWireTools::EncodeRemainingLength(int length)
{
	if((length < 0) || (length > s_maxRemainingLength)){
		return QByteArray();
	}

	QByteArray retVal;

	do{
		char encodedByte = static_cast<char>(length % 128);
		length /= 128;
		if(length > 0){
			encodedByte = static_cast<char>(encodedByte | 0x80);
		}

		retVal.append(encodedByte);
	} while(length > 0);

	return retVal;
}


CMqttWireTools::DecodeStatus CMqttWireTools::DecodeRemainingLength(
			const QByteArray& data,
			int offset,
			int& length,
			int& byteCount)
{
	int value = 0;
	int multiplier = 1;

	for(int index = 0; index < 4; ++index){
		const int position = offset + index;
		if(position >= data.size()){
			return DS_NEED_MORE;
		}

		const quint8 encodedByte = static_cast<quint8>(data.at(position));
		value += (encodedByte & 0x7F) * multiplier;
		if((encodedByte & 0x80) == 0){
			length = value;
			byteCount = index + 1;

			return DS_OK;
		}

		multiplier *= 128;
	}

	return DS_MALFORMED;
}


void CMqttWireTools::AppendUint16(QByteArray& data, quint16 value)
{
	data.append(static_cast<char>((value >> 8) & 0xFF));
	data.append(static_cast<char>(value & 0xFF));
}


bool CMqttWireTools::ReadUint16(
			const QByteArray& data,
			int& offset,
			quint16& value)
{
	if((offset < 0) || (offset + 2 > data.size())){
		return false;
	}

	value = static_cast<quint16>((static_cast<quint8>(data.at(offset)) << 8) | static_cast<quint8>(data.at(offset + 1)));
	offset += 2;

	return true;
}


bool CMqttWireTools::AppendLengthPrefixed(QByteArray& data, const QByteArray& value)
{
	if(value.size() > s_maxStringLength){
		return false;
	}

	AppendUint16(data, static_cast<quint16>(value.size()));
	data.append(value);

	return true;
}


bool CMqttWireTools::ReadLengthPrefixed(
			const QByteArray& data,
			int& offset,
			QByteArray& value)
{
	int position = offset;
	quint16 length = 0;
	if(!ReadUint16(data, position, length)){
		return false;
	}

	if(position + length > data.size()){
		return false;
	}

	value = data.mid(position, length);
	offset = position + length;

	return true;
}


bool CMqttWireTools::IsValidUtf8String(const QByteArray& value)
{
	if(value.contains('\0')){
		return false;
	}

	// QUtf8StringView::isValidUtf8() rejects overlong forms and the encoded surrogates U+D800..U+DFFF.
	return QUtf8StringView(value).isValidUtf8();
}


} // namespace imtmqtt

