// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once

#include <QtCore/QSet>
#include <QtCore/QStringList>


namespace imtauthgql
{


// Only a complete roster can retire recipients. A retry never repeats deliveries known to have succeeded.
template<class ReadAudience, class Deliver>
bool RetryGroupContractOfferRecipients(QStringList& pending, ReadAudience readAudience, Deliver deliver)
{
	QSet<QByteArray> currentMembers;
	if (!readAudience(currentMembers)){
		return false;
	}

	QStringList failed;
	QSet<QByteArray> attempted;
	for (const QString& id : pending){
		const QByteArray userId = id.toUtf8();
		if (userId.isEmpty() || !currentMembers.contains(userId) || attempted.contains(userId)){
			continue;
		}

		attempted.insert(userId);
		if (!deliver(userId)){
			failed.append(id);
		}
	}
	pending.swap(failed);

	return pending.isEmpty();
}


} // namespace imtauthgql
