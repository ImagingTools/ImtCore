// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauth/UserSessions.h>


// ImtCore includes
#include <imtauth/CollectionSelection.h>
#include <imtauth/ISession.h>


namespace imtauth
{


namespace UserSessions
{


bool RemoveUserSessions(imtbase::IObjectCollection& sessionCollection, const QByteArray& userId, const QByteArray& keptSessionId)
{
	if (userId.isEmpty()){
		return false;
	}

	bool isRead = false;
	const QByteArrayList candidateIds = CollectionSelection::SelectIds(
				sessionCollection, CollectionSelection::ColumnEquals("UserId", userId), {"UserId"}, &isRead);
	if (!isRead){
		return false;
	}

	// The collection may ignore the filter: only the loaded sessions of the user are removed
	QByteArrayList sessionIds;
	for (const QByteArray& sessionId : candidateIds){
		if (sessionId == keptSessionId){
			continue;
		}

		imtbase::IObjectCollection::DataPtr dataPtr;
		if (sessionCollection.GetObjectData(sessionId, dataPtr)){
			const ISession* sessionPtr = dynamic_cast<const ISession*>(dataPtr.GetPtr());
			if (sessionPtr != nullptr && sessionPtr->GetUserId() == userId){
				sessionIds << sessionId;
			}
		}
	}

	return sessionIds.isEmpty() || sessionCollection.RemoveElements(sessionIds);
}


} // namespace UserSessions


} // namespace imtauth


