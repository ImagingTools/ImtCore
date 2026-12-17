// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QByteArray>


namespace imtmqtt
{


/**
	Cutting of the byte stream of a connection into whole packets.
	The framer reads only the fixed header (the type byte and the remaining length) and does not decode the packets.
	It is used by one connection in one thread and is not thread-safe.
*/
class CMqttStreamFramer
{
public:
	enum FrameStatus
	{
		/**
			A whole packet is taken from the buffer.
		*/
		FS_FRAME,

		/**
			The buffer has no whole packet yet.
		*/
		FS_NEED_MORE,

		/**
			The packet is larger than the limit. The connection must be closed; the buffer is not changed.
		*/
		FS_TOO_LARGE,

		/**
			The remaining length is not a valid variable byte integer. The connection must be closed; the buffer is not changed.
		*/
		FS_MALFORMED
	};

	/**
		\param maxPacketSize	Largest size of a whole packet in bytes, the fixed header included.
	*/
	explicit CMqttStreamFramer(int maxPacketSize);

	/**
		Add the bytes received from the socket.
	*/
	void AppendData(const QByteArray& data);

	/**
		Take the next whole packet from the buffer.
		A packet that is known to be too large is reported as soon as its remaining length is read, before its bytes come.
		\param frame	Bytes of the packet with its fixed header, set only for FS_FRAME.
	*/
	FrameStatus TakeFrame(QByteArray& frame);

	/**
		Get the number of the buffered bytes that are not taken yet.
	*/
	int GetBufferedSize() const;

	/**
		Drop the buffered bytes.
	*/
	void Reset();

	/**
		Read the protocol level of a whole CONNECT packet without decoding it, so that the connection can pick the codec.
		\return Protocol level, or -1 if the frame is not a CONNECT packet or is too short to have the protocol level.
	*/
	static int GetConnectProtocolLevel(const QByteArray& frame);

private:
	int m_maxPacketSize;
	QByteArray m_buffer;
};


} // namespace imtmqtt

