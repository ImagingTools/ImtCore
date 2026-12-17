// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ImtCore includes
#include <imtmqtt/CMqttPacket.h>


namespace imtmqtt
{


/**
	CONNACK packet (MQTT 3.1.1, section 3.2).
*/
class CMqttConnackPacket: public CMqttPacket
{
public:
	/**
		Connect return code (MQTT 3.1.1, section 3.2.2.3).
	*/
	enum ReturnCode
	{
		RC_ACCEPTED = 0,
		RC_UNACCEPTABLE_PROTOCOL_VERSION = 1,
		RC_IDENTIFIER_REJECTED = 2,
		RC_SERVER_UNAVAILABLE = 3,
		RC_BAD_USER_NAME_OR_PASSWORD = 4,
		RC_NOT_AUTHORIZED = 5
	};

	CMqttConnackPacket();
	CMqttConnackPacket(ReturnCode returnCode, bool isSessionPresent);

	ReturnCode GetReturnCode() const;
	void SetReturnCode(ReturnCode returnCode);

	/**
		Tells the client that the broker resumes its stored session. It is always false when the return code is not RC_ACCEPTED.
	*/
	bool IsSessionPresent() const;
	void SetSessionPresent(bool isSessionPresent);

private:
	ReturnCode m_returnCode;
	bool m_isSessionPresent;
};


} // namespace imtmqtt

