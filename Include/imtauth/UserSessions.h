// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ImtCore includes
#include <imtbase/IObjectCollection.h>


namespace imtauth
{


/**
	Sessions of a user in the session collection of the authorization server.
	A new password closes the sessions opened with the old one: a stolen session must not outlive the change.
*/
namespace UserSessions
{


/**
	Remove the sessions of a user.
	\param keptSessionId	[optional] Session that stays open, e.g. the one the user changed the password in.
	\return false if the sessions could not be read or removed.
*/
bool RemoveUserSessions(imtbase::IObjectCollection& sessionCollection, const QByteArray& userId, const QByteArray& keptSessionId = QByteArray());


} // namespace UserSessions


} // namespace imtauth


