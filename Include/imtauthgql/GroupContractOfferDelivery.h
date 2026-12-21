// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once

#include <QtCore/QSet>
#include <QtCore/QStringList>


namespace imtauthgql
{


// Only a complete roster can retire recipients. A retry never repeats deliveries known to have succeeded.
// The recipients are delivered in portions of at most portionSize; a failed portion is kept whole.
template<class ReadAudience, class DeliverPortion>
bool RetryGroupContractOfferRecipientPortions(QStringList& pending, int portionSize, ReadAudience readAudience, DeliverPortion deliverPortion)
{
	QSet<QByteArray> currentMembers;
	if (!readAudience(currentMembers)){
		return false;
	}

	QStringList failed;
	QSet<QByteArray> attempted;
	QByteArrayList portion;
	QStringList portionIds;
	auto deliver = [&](){
		if (!portion.isEmpty() && !deliverPortion(portion)){
			failed.append(portionIds);
		}

		portion.clear();
		portionIds.clear();
	};

	for (const QString& id : pending){
		const QByteArray userId = id.toUtf8();
		if (userId.isEmpty() || !currentMembers.contains(userId) || attempted.contains(userId)){
			continue;
		}

		attempted.insert(userId);
		portion.append(userId);
		portionIds.append(id);
		if (portion.size() >= portionSize){
			deliver();
		}
	}

	deliver();
	pending.swap(failed);

	return pending.isEmpty();
}


template<class ReadAudience, class Deliver>
bool RetryGroupContractOfferRecipients(QStringList& pending, ReadAudience readAudience, Deliver deliver)
{
	return RetryGroupContractOfferRecipientPortions(pending, 1, readAudience, [&deliver](const QByteArrayList& portion){
		return deliver(portion.first());
	});
}


} // namespace imtauthgql
