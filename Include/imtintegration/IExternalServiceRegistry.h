// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QDateTime>
#include <QtCore/QStringList>

// ImtCore includes
#include <imtassist/IHttpAssistantProvider.h>
#include <imtintegration/IExternalServiceCatalog.h>


namespace imtintegration
{


/**
	External services as the organizations use them: the catalog of the product together with the settings of a
	tenant and the services it added.

	The registry protects and unprotects the API keys. A key is only given out with GetConnection(), for a request
	of the server to the service.

	\ingroup imtintegration
*/
class IExternalServiceRegistry: virtual public istd::IPolymorphic
{
public:
	struct Service
	{
		/// From the catalog. For a service added by the tenant only ID, name and category count when it is saved.
		IExternalServiceDescription::Description description;
		bool isCustom = false;
		bool isEnabled = false;

		/// Proposed first among the services of its category. At most one of them.
		bool isDefault = false;
		QByteArray workMode;

		/// Address set by the tenant, \see IExternalServiceDescription::Description::isEndpointEditable.
		QString endpoint;
		QString model;
		bool hasApiKey = false;
		QDateTime updatedAt;
	};

	typedef QList<Service> Services;

	enum ApiKeyChange
	{
		/**
			Keep the stored API key. A changed address still drops it: a key is never sent to another address
			than the one it was entered for.
		*/
		AKC_KEEP,
		AKC_SET,
		AKC_CLEAR
	};

	enum SaveResult
	{
		SR_OK,
		SR_UNKNOWN_SERVICE,
		SR_UNKNOWN_CATEGORY,
		SR_INVALID_NAME,
		SR_NAME_EXISTS,
		SR_TOO_MANY_SERVICES,
		SR_INVALID_WORK_MODE,
		SR_INVALID_ENDPOINT,
		SR_INVALID_MODEL,
		SR_INVALID_API_KEY,

		/// The server calls the service directly, but the API key is missing.
		SR_API_KEY_NEEDED,

		/// The settings could not be read, protected or written.
		SR_STORAGE_ERROR
	};

	enum CheckResult
	{
		/// The service accepted the key.
		CR_CONNECTED,

		/// The service has no address for a check.
		CR_NOT_SUPPORTED,
		CR_INVALID_ENDPOINT,
		CR_API_KEY_NEEDED,

		/// The service refused the key.
		CR_API_KEY_REFUSED,
		CR_UNREACHABLE,

		/// Other checks are running.
		CR_BUSY
	};

	/**
		Everything needed for a request of the server to a service.
		With a preset, imtassist::CAssistantProviderPresets::CreateProvider() gives the matching client.
	*/
	struct Connection
	{
		QByteArray presetId;
		imtassist::IHttpAssistantProvider::Settings settings;
	};

	virtual IExternalServiceCatalog::Categories GetCategories() const = 0;

	/**
		Get the work modes of a service that a tenant adds to the category.
	*/
	virtual QByteArrayList GetCustomWorkModes(const QByteArray& categoryId) const = 0;

	/**
		Get all services of the tenant in the order of the categories.
		\return False if the settings could not be read. Nothing is known about the services then.
	*/
	virtual bool GetServices(const QByteArray& tenantId, Services& services) const = 0;

	/**
		Get one service.
		\return False if there is no such service or the settings could not be read.
	*/
	virtual bool GetService(const QByteArray& tenantId, const QByteArray& serviceId, Service& service) const = 0;

	/**
		Save the settings of a service. Without an ID a new one is added for the tenant.
		\param apiKey		Clear text of the new API key for AKC_SET; never logged or stored in clear text.
		\param serviceId	ID of the saved service.
	*/
	virtual SaveResult SaveService(
				const QByteArray& tenantId,
				const Service& service,
				ApiKeyChange apiKeyChange,
				const QByteArray& apiKey,
				QByteArray& serviceId) = 0;

	/**
		Remove a service added by the tenant. For a service of the catalog, its settings are reset.
	*/
	virtual SaveResult RemoveService(const QByteArray& tenantId, const QByteArray& serviceId) = 0;

	/**
		Get the connection of an enabled service with the work mode "direct".
		\return False if the server must not or cannot call the service.
	*/
	virtual bool GetConnection(const QByteArray& tenantId, const QByteArray& serviceId, Connection& connection) const = 0;

	/**
		Ask the service with settings that need not be saved yet. The request causes no costs.
		\param apiKey	API key as entered; empty for the stored one, which is only used for the stored address.
		\param models	Models of the service, if it names them.
	*/
	virtual CheckResult CheckConnection(
				const QByteArray& tenantId,
				const Service& service,
				const QByteArray& apiKey,
				QStringList& models) const = 0;
};


} // namespace imtintegration


