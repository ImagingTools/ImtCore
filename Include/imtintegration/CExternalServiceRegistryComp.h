// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QJsonObject>
#include <QtCore/QMutex>
#include <QtCore/QSemaphore>
#include <QtNetwork/QHostAddress>

// ACF includes
#include <ilog/TLoggerCompWrap.h>

// ImtCore includes
#include <imtbase/IObjectCollection.h>
#include <imtcrypt/ISecretProtector.h>
#include <imtintegration/IExternalServiceConfiguration.h>
#include <imtintegration/IExternalServiceRegistry.h>


namespace imtintegration
{


/**
	Registry of the external services with the settings of the tenants in an object collection
	(one object per tenant, the object ID is the tenant ID).

	An address given by a tenant is a request of the server to that address, so the work mode "direct" of such a
	service is not available unless the operator allows it (\c AllowCustomEndpoints). Even then the address must be
	https and must not lead into a private network.

	\ingroup imtintegration
*/
class CExternalServiceRegistryComp: public ilog::CLoggerComponentBase, virtual public IExternalServiceRegistry
{
public:
	typedef ilog::CLoggerComponentBase BaseClass;

	enum
	{
		MAX_NAME_LENGTH = 60,
		MAX_TEXT_LENGTH = 500,
		MAX_API_KEY_LENGTH = 8192,
		MAX_CUSTOM_SERVICES = 50,
		MAX_MODELS = 500,
		MAX_CHECKS = 2,
		MAX_CHECK_REPLY_SIZE = 4 * 1024 * 1024
	};

	I_BEGIN_COMPONENT(CExternalServiceRegistryComp);
		I_REGISTER_INTERFACE(IExternalServiceRegistry);
		I_ASSIGN(m_catalogCompPtr, "Catalog", "External services of the product", true, "Catalog");
		I_ASSIGN(m_collectionCompPtr, "ConfigurationCollection", "Stored settings, the object ID is the tenant ID", true, "ConfigurationCollection");
		I_ASSIGN(m_configurationFactoryCompPtr, "ConfigurationFactory", "Factory of the settings of a tenant", true, "ExternalServiceConfiguration");
		I_ASSIGN(m_secretProtectorCompPtr, "SecretProtector", "Protection of the API keys at rest; without it no API key can be stored", false, "SecretProtector");
		I_ASSIGN(m_allowCustomEndpointsAttrPtr, "AllowCustomEndpoints", "Call services at an address given by the tenant. The server sends requests to that address", true, false);
		I_ASSIGN(m_checkTimeoutAttrPtr, "CheckTimeout", "Time limit of a connection check in milliseconds", true, 10000);
	I_END_COMPONENT;

	CExternalServiceRegistryComp();

	// reimplemented (imtintegration::IExternalServiceRegistry)
	virtual IExternalServiceCatalog::Categories GetCategories() const override;
	virtual QByteArrayList GetCustomWorkModes(const QByteArray& categoryId) const override;
	virtual bool GetServices(const QByteArray& tenantId, Services& services) const override;
	virtual bool GetService(const QByteArray& tenantId, const QByteArray& serviceId, Service& service) const override;
	virtual SaveResult SaveService(
				const QByteArray& tenantId,
				const Service& service,
				ApiKeyChange apiKeyChange,
				const QByteArray& apiKey,
				QByteArray& serviceId) override;
	virtual SaveResult RemoveService(const QByteArray& tenantId, const QByteArray& serviceId) override;
	virtual bool GetConnection(const QByteArray& tenantId, const QByteArray& serviceId, Connection& connection) const override;
	virtual CheckResult CheckConnection(
				const QByteArray& tenantId,
				const Service& service,
				const QByteArray& apiKey,
				QStringList& models) const override;

	/**
		Whether an address given by a tenant may be used: https, without credentials, query and placeholders and
		not inside of a private network.
	*/
	static bool IsPublicEndpoint(const QString& endpoint);
	static bool IsPublicAddress(const QHostAddress& address);

protected:
	struct CheckReply
	{
		/// HTTP status, 0 if the service was not reached.
		int httpStatus = 0;
		QByteArray body;
	};

	/**
		Read an address with GET without following redirections. Replaceable in tests.
	*/
	virtual CheckReply ReadAddress(const QUrl& url, const imtassist::IHttpAssistantProvider::Settings& settings) const;
	virtual QList<QHostAddress> ResolveHost(const QString& hostName) const;

private:
	typedef IExternalServiceConfiguration::Entry Entry;
	typedef IExternalServiceConfiguration::Entries Entries;

	bool ReadEntries(const QByteArray& tenantId, Entries& entries, bool& isStored) const;
	bool WriteEntries(const QByteArray& tenantId, const Entries& entries, bool isStored) const;
	Services MergeServices(const Entries& entries) const;
	IExternalServiceDescription::Description CompleteDescription(const IExternalServiceDescription::Description& description) const;
	IExternalServiceDescription::Description CreateCustomDescription(const Entry& entry) const;
	SaveResult ValidateService(const Service& service, const Services& services) const;
	bool CreateConnection(const Service& service, const QByteArray& apiKey, Connection& connection) const;
	bool IsHostAllowed(const Service& service, const QUrl& url) const;
	bool ReadApiKey(const Entries& entries, const QByteArray& serviceId, QByteArray& apiKey) const;

private:
	I_REF(IExternalServiceCatalog, m_catalogCompPtr);
	I_REF(imtbase::IObjectCollection, m_collectionCompPtr);
	I_FACT(IExternalServiceConfiguration, m_configurationFactoryCompPtr);
	I_REF(imtcrypt::ISecretProtector, m_secretProtectorCompPtr);
	I_ATTR(bool, m_allowCustomEndpointsAttrPtr);
	I_ATTR(int, m_checkTimeoutAttrPtr);

	// A change reads and writes the settings of all services of the tenant.
	QMutex m_changeMutex;

	// A check holds a worker of the server until the service answers.
	mutable QSemaphore m_checks;
};


} // namespace imtintegration


