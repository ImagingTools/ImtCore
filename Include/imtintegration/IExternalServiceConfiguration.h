// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QDateTime>
#include <QtCore/QList>
#include <QtCore/QString>

// ACF includes
#include <iser/IObject.h>
#include <istd/TSmartPtr.h>


namespace imtintegration
{


/**
	Settings of the external services of one tenant. Only services whose settings were changed have an entry.
	The API keys are kept only in protected form (\see imtcrypt::ISecretProtector).

	\ingroup imtintegration
*/
class IExternalServiceConfiguration: virtual public iser::IObject
{
public:
	struct Entry
	{
		QByteArray serviceId;

		/// Name and category of a service added by the tenant. Otherwise the catalog gives them.
		QString name;
		QByteArray categoryId;
		bool isCustom = false;

		bool isEnabled = false;
		bool isDefault = false;
		QByteArray workMode;
		QString endpoint;
		QString model;
		QByteArray protectedApiKey;
		QDateTime updatedAt;

		bool operator==(const Entry& other) const;
		bool operator!=(const Entry& other) const;
	};

	typedef QList<Entry> Entries;

	virtual QByteArray GetTenantId() const = 0;
	virtual void SetTenantId(const QByteArray& tenantId) = 0;
	virtual Entries GetEntries() const = 0;
	virtual void SetEntries(const Entries& entries) = 0;
};


typedef istd::TUniqueInterfacePtr<IExternalServiceConfiguration> IExternalServiceConfigurationUniquePtr;


} // namespace imtintegration


