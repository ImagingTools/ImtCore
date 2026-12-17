// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtmqtt/CMqttStreamFramer.h>
#include <imtmqtt/CMqttWireTools.h>

namespace imtmqtt
{

CMqttStreamFramer::CMqttStreamFramer(int maxPacketSize)
	: m_maxPacketSize(maxPacketSize)
{
}

void CMqttStreamFramer::AppendData(const QByteArray& data)
{
	m_buffer.append(data);
}

CMqttStreamFramer::FrameStatus CMqttStreamFramer::TakeFrame(QByteArray& frame)
{
	int length = 0;
	int lengthBytes = 0;
	const auto status = CMqttWireTools::DecodeRemainingLength(m_buffer, 1, length, lengthBytes);
	if(status == CMqttWireTools::DS_NEED_MORE){
		return FS_NEED_MORE;
	}
	if(status == CMqttWireTools::DS_MALFORMED){
		return FS_MALFORMED;
	}
	const int size = 1 + lengthBytes + length;
	if(size > m_maxPacketSize){
		return FS_TOO_LARGE;
	}
	if(m_buffer.size() < size){
		return FS_NEED_MORE;
	}
	frame = m_buffer.left(size);
	m_buffer.remove(0, size);
	return FS_FRAME;
}

int CMqttStreamFramer::GetBufferedSize() const
{
	return static_cast<int>(m_buffer.size());
}

void CMqttStreamFramer::Reset()
{
	m_buffer.clear();
}

int CMqttStreamFramer::GetConnectProtocolLevel(const QByteArray& frame)
{
	if(frame.isEmpty() || (static_cast<quint8>(frame.at(0)) >> 4) != 1){
		return -1;
	}
	int length = 0;
	int lengthBytes = 0;
	if(CMqttWireTools::DecodeRemainingLength(frame, 1, length, lengthBytes) != CMqttWireTools::DS_OK){
		return -1;
	}
	int offset = 1 + lengthBytes;
	if(frame.size() != offset + length){
		return -1;
	}
	QByteArray name;
	if(!CMqttWireTools::ReadLengthPrefixed(frame, offset, name) || offset >= frame.size()){
		return -1;
	}
	return static_cast<quint8>(frame.at(offset));
}

} // namespace imtmqtt
