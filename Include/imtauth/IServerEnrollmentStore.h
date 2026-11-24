// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QByteArray>
#include <QtCore/QDateTime>
#include <QtCore/QString>

// ACF includes
#include <istd/IPolymorphic.h>


namespace imtauth
{


/**
	Servers of products that asked to be connected to this server, each known as <ProductId>-<ClientId>.
	A server is given a token only after it is approved; until then it is pending.
*/
class IServerEnrollmentStore: virtual public istd::IPolymorphic
{
public:
	enum EnrollmentStatus
	{
		ES_PENDING,
		ES_APPROVED,
		ES_REJECTED
	};

	struct Enrollment
	{
		// <ProductId>-<ClientId>: the product ID the server is known by here
		QByteArray clientProductId;
		QByteArray productId;
		QByteArray clientId;
		QString productName;
		QString productVersion;
		// Hash of the secret of the server that asked first
		QByteArray secretHash;
		EnrollmentStatus status = ES_PENDING;
		QDateTime firstSeenAt;
		QDateTime lastSeenAt;
	};

	/**
		\return false when the server has never asked.
	*/
	virtual bool GetEnrollment(const QByteArray& clientProductId, Enrollment& enrollment) const = 0;

	/**
		Store the enrollment, replacing the one of the same client product ID.
	*/
	virtual bool SetEnrollment(const Enrollment& enrollment) = 0;

	virtual bool SetEnrollmentStatus(const QByteArray& clientProductId, EnrollmentStatus status) = 0;
};


inline QString ToString(IServerEnrollmentStore::EnrollmentStatus status)
{
	switch (status){
	case IServerEnrollmentStore::ES_APPROVED:
		return QStringLiteral("Approved");
	case IServerEnrollmentStore::ES_REJECTED:
		return QStringLiteral("Rejected");
	default:
		return QStringLiteral("Pending");
	}
}


} // namespace imtauth


