// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtintegration/CExternalServiceRegistryComp.h>


// Qt includes
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QMutexLocker>
#include <QtCore/QUuid>
#include <QtNetwork/QHostInfo>

// ImtCore includes
#include <imtassist/CAssistantProviderPresets.h>
#include <imtauth/CollectionSelection.h>
#include <imthttp/CHttpClientRequest.h>
#include <imthttp/CHttpClientRequestSender.h>


namespace imtintegration
{


namespace
{


const QByteArray s_customModelPresetId = QByteArrayLiteral("openai-compatible");


bool IsSingleLine(const QString& text, int maxLength)
{
	if ((text.size() > maxLength) || (text != text.trimmed())){
		return false;
	}

	for (const QChar& character: text){
		if (!character.isPrint()){
			return false;
		}
	}

	return true;
}


bool IsValidApiKey(const QByteArray& apiKey)
{
	if (apiKey.isEmpty() || (apiKey.size() > CExternalServiceRegistryComp::MAX_API_KEY_LENGTH)){
		return false;
	}

	// The key becomes the value of an HTTP header.
	for (char character: apiKey){
		if ((character <= ' ') || (character > '~')){
			return false;
		}
	}

	return true;
}


bool FindPreset(const QByteArray& presetId, imtassist::CAssistantProviderPresets::Preset& preset)
{
	return !presetId.isEmpty() && imtassist::CAssistantProviderPresets::FindPreset(presetId, preset);
}


/**
	The list of models is next to the address of the requests.
*/
QUrl GetModelsAddress(imtassist::CAssistantProviderPresets::Protocol protocol, const QUrl& endpoint)
{
	QString requestPath;
	switch (protocol){
	case imtassist::CAssistantProviderPresets::P_OPENAI_COMPATIBLE:
		requestPath = QStringLiteral("/chat/completions");
		break;
	case imtassist::CAssistantProviderPresets::P_ANTHROPIC:
		requestPath = QStringLiteral("/messages");
		break;
	default:
		return QUrl();
	}

	QUrl retVal = endpoint;
	const QString path = endpoint.path();
	if (!path.endsWith(requestPath)){
		return QUrl();
	}

	retVal.setPath(path.left(path.size() - requestPath.size()) + QStringLiteral("/models"));

	return retVal;
}


QStringList ReadModels(const QByteArray& body, const QUrl& url)
{
	// OpenAI also names its models for pictures, speech and search, which answer no question.
	static const QStringList s_otherModels = {
		QStringLiteral("audio"),
		QStringLiteral("babbage"),
		QStringLiteral("dall-e"),
		QStringLiteral("davinci"),
		QStringLiteral("embedding"),
		QStringLiteral("image"),
		QStringLiteral("moderation"),
		QStringLiteral("realtime"),
		QStringLiteral("search"),
		QStringLiteral("sora"),
		QStringLiteral("transcribe"),
		QStringLiteral("tts"),
		QStringLiteral("whisper")
	};

	const bool isOpenAi = (url.host() == QStringLiteral("api.openai.com"));

	QStringList retVal;
	const QJsonArray models = QJsonDocument::fromJson(body).object().value(QStringLiteral("data")).toArray();
	for (const QJsonValue& modelValue: models){
		const QString model = modelValue.toObject().value(QStringLiteral("id")).toString();
		bool isUsable = !model.isEmpty() && IsSingleLine(model, CExternalServiceRegistryComp::MAX_TEXT_LENGTH) && !retVal.contains(model);
		for (const QString& otherModel: s_otherModels){
			isUsable = isUsable && !(isOpenAi && model.contains(otherModel));
		}

		if (isUsable){
			retVal.append(model);
		}

		if (retVal.size() >= CExternalServiceRegistryComp::MAX_MODELS){
			break;
		}
	}

	return retVal;
}


int FindEntry(const IExternalServiceConfiguration::Entries& entries, const QByteArray& serviceId)
{
	for (int i = 0; i < entries.size(); ++i){
		if (entries.at(i).serviceId == serviceId){
			return i;
		}
	}

	return -1;
}


} // anonymous namespace


// public methods

CExternalServiceRegistryComp::CExternalServiceRegistryComp():
	m_checks(MAX_CHECKS)
{
}


// reimplemented (imtintegration::IExternalServiceRegistry)

IExternalServiceCatalog::Categories CExternalServiceRegistryComp::GetCategories() const
{
	return m_catalogCompPtr->GetCategories();
}


QByteArrayList CExternalServiceRegistryComp::GetCustomWorkModes(const QByteArray& categoryId) const
{
	Entry entry;
	entry.categoryId = categoryId;
	entry.isCustom = true;

	return CreateCustomDescription(entry).workModes;
}


bool CExternalServiceRegistryComp::GetServices(const QByteArray& tenantId, Services& services) const
{
	services.clear();

	Entries entries;
	bool isStored = false;
	if (!ReadEntries(tenantId, entries, isStored)){
		return false;
	}

	services = MergeServices(entries);

	return true;
}


bool CExternalServiceRegistryComp::GetService(const QByteArray& tenantId, const QByteArray& serviceId, Service& service) const
{
	Services services;
	if (!GetServices(tenantId, services)){
		return false;
	}

	for (const Service& candidate: services){
		if (candidate.description.id == serviceId){
			service = candidate;

			return true;
		}
	}

	return false;
}


IExternalServiceRegistry::SaveResult CExternalServiceRegistryComp::SaveService(
			const QByteArray& tenantId,
			const Service& service,
			ApiKeyChange apiKeyChange,
			const QByteArray& apiKey,
			QByteArray& serviceId)
{
	QMutexLocker lock(&m_changeMutex);

	Entries entries;
	bool isStored = false;
	if (!ReadEntries(tenantId, entries, isStored)){
		return SR_STORAGE_ERROR;
	}

	const Services services = MergeServices(entries);
	const QByteArray requestedId = service.description.id;

	// The description comes from the catalog or from the stored entry, never from the caller.
	Service changedService;
	if (requestedId.isEmpty()){
		Entry newEntry;
		newEntry.serviceId = QUuid::createUuid().toByteArray(QUuid::WithoutBraces);
		newEntry.name = service.description.name;
		newEntry.categoryId = service.description.categoryId;
		newEntry.isCustom = true;
		changedService.description = CreateCustomDescription(newEntry);
		changedService.isCustom = true;
	}
	else{
		bool isKnown = false;
		for (const Service& candidate: services){
			if (candidate.description.id == requestedId){
				changedService = candidate;
				isKnown = true;
			}
		}

		if (!isKnown){
			return SR_UNKNOWN_SERVICE;
		}

		if (changedService.isCustom){
			changedService.description.name = service.description.name;
		}
	}

	const QString previousEndpoint = changedService.endpoint;
	const bool hadApiKey = changedService.hasApiKey;

	changedService.isEnabled = service.isEnabled;
	changedService.isDefault = service.isDefault && service.isEnabled;
	changedService.workMode = service.workMode;
	changedService.endpoint = changedService.description.isEndpointEditable ? service.endpoint : QString();
	changedService.model = changedService.description.presetId.isEmpty() ? QString() : service.model;
	changedService.hasApiKey =
				(apiKeyChange == AKC_SET) ||
				((apiKeyChange == AKC_KEEP) && hadApiKey && (changedService.endpoint == previousEndpoint));

	if ((apiKeyChange == AKC_SET) && (!IsValidApiKey(apiKey) || !changedService.description.workModes.contains(WorkMode::s_direct))){
		return SR_INVALID_API_KEY;
	}

	const SaveResult result = ValidateService(changedService, services);
	if (result != SR_OK){
		return result;
	}

	const int index = FindEntry(entries, changedService.description.id);
	Entry entry = (index >= 0) ? entries.at(index) : Entry();
	entry.serviceId = changedService.description.id;
	entry.isCustom = changedService.isCustom;
	entry.name = changedService.isCustom ? changedService.description.name : QString();
	entry.categoryId = changedService.isCustom ? changedService.description.categoryId : QByteArray();
	entry.isEnabled = changedService.isEnabled;
	entry.isDefault = changedService.isDefault;
	entry.workMode = changedService.workMode;
	entry.endpoint = changedService.endpoint;
	entry.model = changedService.model;
	entry.updatedAt = QDateTime::currentDateTimeUtc();

	if (!changedService.hasApiKey){
		entry.protectedApiKey.clear();
	}
	else if (apiKeyChange == AKC_SET){
		QByteArray protectedApiKey;
		if (!m_secretProtectorCompPtr.IsValid() || !m_secretProtectorCompPtr->Protect(apiKey, protectedApiKey) || protectedApiKey.isEmpty()){
			SendErrorMessage(0, QStringLiteral("The API key of an external service could not be protected"), "ExternalServiceRegistry");

			return SR_STORAGE_ERROR;
		}

		entry.protectedApiKey = protectedApiKey;
	}

	if (entry.isDefault){
		for (const Service& otherService: services){
			const int otherIndex = FindEntry(entries, otherService.description.id);
			if ((otherIndex >= 0) && (otherService.description.categoryId == changedService.description.categoryId)){
				entries[otherIndex].isDefault = false;
			}
		}
	}

	if (index >= 0){
		entries[index] = entry;
	}
	else{
		entries.append(entry);
	}

	if (!WriteEntries(tenantId, entries, isStored)){
		return SR_STORAGE_ERROR;
	}

	serviceId = entry.serviceId;
	SendInfoMessage(0, QStringLiteral("External service '%1' of the organization '%2' changed").arg(QString::fromUtf8(serviceId), QString::fromUtf8(tenantId)), "ExternalServiceRegistry");

	return SR_OK;
}


IExternalServiceRegistry::SaveResult CExternalServiceRegistryComp::RemoveService(const QByteArray& tenantId, const QByteArray& serviceId)
{
	QMutexLocker lock(&m_changeMutex);

	Entries entries;
	bool isStored = false;
	if (!ReadEntries(tenantId, entries, isStored)){
		return SR_STORAGE_ERROR;
	}

	const int index = FindEntry(entries, serviceId);
	if (index < 0){
		return SR_UNKNOWN_SERVICE;
	}

	entries.removeAt(index);
	if (!WriteEntries(tenantId, entries, isStored)){
		return SR_STORAGE_ERROR;
	}

	SendInfoMessage(0, QStringLiteral("Settings of the external service '%1' of the organization '%2' removed").arg(QString::fromUtf8(serviceId), QString::fromUtf8(tenantId)), "ExternalServiceRegistry");

	return SR_OK;
}


bool CExternalServiceRegistryComp::GetConnection(const QByteArray& tenantId, const QByteArray& serviceId, Connection& connection) const
{
	Entries entries;
	bool isStored = false;
	if (!ReadEntries(tenantId, entries, isStored)){
		return false;
	}

	const Services services = MergeServices(entries);
	for (const Service& service: services){
		if (service.description.id != serviceId){
			continue;
		}

		QByteArray apiKey;

		return
					service.isEnabled &&
					(service.workMode == WorkMode::s_direct) &&
					ReadApiKey(entries, serviceId, apiKey) &&
					CreateConnection(service, apiKey, connection) &&
					IsHostAllowed(service, connection.settings.endpoint);
	}

	return false;
}


IExternalServiceRegistry::CheckResult CExternalServiceRegistryComp::CheckConnection(
			const QByteArray& tenantId,
			const Service& service,
			const QByteArray& apiKey,
			QStringList& models) const
{
	models.clear();

	Entries entries;
	bool isStored = false;
	if (!ReadEntries(tenantId, entries, isStored)){
		return CR_NOT_SUPPORTED;
	}

	Service checkedService;
	if (service.description.id.isEmpty()){
		Entry newEntry;
		newEntry.categoryId = service.description.categoryId;
		newEntry.isCustom = true;
		checkedService.description = CreateCustomDescription(newEntry);
	}
	else{
		const Services services = MergeServices(entries);
		for (const Service& candidate: services){
			if (candidate.description.id == service.description.id){
				checkedService = candidate;
			}
		}
	}

	if (!checkedService.description.workModes.contains(WorkMode::s_direct)){
		return CR_NOT_SUPPORTED;
	}

	const QString storedEndpoint = checkedService.endpoint;
	if (checkedService.description.isEndpointEditable){
		if (!IsPublicEndpoint(service.endpoint)){
			return CR_INVALID_ENDPOINT;
		}

		checkedService.endpoint = service.endpoint;
	}

	QByteArray usedApiKey = apiKey;
	if (usedApiKey.isEmpty() && checkedService.hasApiKey && (checkedService.endpoint == storedEndpoint)){
		if (!ReadApiKey(entries, checkedService.description.id, usedApiKey)){
			return CR_API_KEY_NEEDED;
		}
	}

	if (!IsValidApiKey(usedApiKey)){
		return usedApiKey.isEmpty() ? CR_API_KEY_NEEDED : CR_API_KEY_REFUSED;
	}

	Connection connection;
	if (!CreateConnection(checkedService, usedApiKey, connection)){
		return CR_INVALID_ENDPOINT;
	}

	QUrl url(checkedService.description.checkEndpoint, QUrl::StrictMode);
	if (url.isEmpty()){
		imtassist::CAssistantProviderPresets::Preset preset;
		url = FindPreset(connection.presetId, preset) ? GetModelsAddress(preset.protocol, connection.settings.endpoint) : QUrl();
	}

	if (url.isEmpty() || !url.isValid()){
		return CR_NOT_SUPPORTED;
	}

	if (!m_checks.tryAcquire()){
		return CR_BUSY;
	}

	const QSemaphoreReleaser releaser(m_checks);
	if (!IsHostAllowed(checkedService, url)){
		return CR_INVALID_ENDPOINT;
	}

	const CheckReply reply = ReadAddress(url, connection.settings);
	if ((reply.httpStatus == 401) || (reply.httpStatus == 403)){
		return CR_API_KEY_REFUSED;
	}

	if ((reply.httpStatus < 200) || (reply.httpStatus >= 300)){
		return CR_UNREACHABLE;
	}

	if (!connection.presetId.isEmpty()){
		models = ReadModels(reply.body, url);
	}

	return CR_CONNECTED;
}


// public static methods

bool CExternalServiceRegistryComp::IsPublicEndpoint(const QString& endpoint)
{
	const QUrl url(endpoint, QUrl::StrictMode);
	if (
				endpoint.isEmpty() ||
				!IsSingleLine(endpoint, MAX_TEXT_LENGTH) ||
				!url.isValid() ||
				(url.scheme() != QStringLiteral("https")) ||
				!url.userInfo().isEmpty() ||
				url.hasQuery() ||
				url.hasFragment() ||
				endpoint.contains('{') ||
				endpoint.contains('}')){
		return false;
	}

	const QString host = url.host();
	const QHostAddress address(host);
	if (!address.isNull()){
		return IsPublicAddress(address);
	}

	return host.contains('.') && !host.endsWith('.') && !host.endsWith(QStringLiteral(".localhost"));
}


bool CExternalServiceRegistryComp::IsPublicAddress(const QHostAddress& address)
{
	// An IPv4 address can also be written as an IPv6 address.
	bool isIpV4 = false;
	const quint32 ipV4Address = address.toIPv4Address(&isIpV4);
	const QHostAddress checkedAddress = isIpV4 ? QHostAddress(ipV4Address) : address;

	static const char* const s_privateNetworks[] = {
		"0.0.0.0/8",
		"10.0.0.0/8",
		"100.64.0.0/10",
		"127.0.0.0/8",
		"169.254.0.0/16",
		"172.16.0.0/12",
		"192.0.0.0/24",
		"192.168.0.0/16",
		"198.18.0.0/15",
		"224.0.0.0/3",
		"::/128",
		"::1/128",
		"64:ff9b::/96",
		"fc00::/7",
		"fe80::/10",
		"ff00::/8"
	};
	for (const char* networkText: s_privateNetworks){
		const QPair<QHostAddress, int> network = QHostAddress::parseSubnet(QString::fromLatin1(networkText));
		if ((network.first.protocol() == checkedAddress.protocol()) && checkedAddress.isInSubnet(network)){
			return false;
		}
	}

	return !checkedAddress.isNull();
}


// protected methods

CExternalServiceRegistryComp::CheckReply CExternalServiceRegistryComp::ReadAddress(
			const QUrl& url,
			const imtassist::IHttpAssistantProvider::Settings& settings) const
{
	QNetworkRequest networkRequest(url);

	// A redirection could carry the key to another server.
	networkRequest.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
	networkRequest.setRawHeader(settings.authHeaderName, settings.authValuePrefix + settings.apiKey);
	for (const QPair<QByteArray, QByteArray>& header: settings.extraHeaders){
		networkRequest.setRawHeader(header.first, header.second);
	}

	imthttp::CHttpClientRequest clientRequest;
	clientRequest.SetRequest(networkRequest);
	clientRequest.SetRequestType(QNetworkAccessManager::GetOperation);

	CheckReply retVal;
	if (imthttp::CHttpClientRequestSender::Send(clientRequest, *m_checkTimeoutAttrPtr, {}, MAX_CHECK_REPLY_SIZE) == imthttp::CHttpClientRequestSender::SR_FINISHED){
		retVal.httpStatus = clientRequest.GetAttribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
		retVal.body = clientRequest.GetReplyBody();
	}

	return retVal;
}


QList<QHostAddress> CExternalServiceRegistryComp::ResolveHost(const QString& hostName) const
{
	return QHostInfo::fromName(hostName).addresses();
}


// private methods

bool CExternalServiceRegistryComp::ReadEntries(const QByteArray& tenantId, Entries& entries, bool& isStored) const
{
	entries.clear();
	isStored = false;
	if (tenantId.isEmpty()){
		return false;
	}

	imtbase::IObjectCollection::DataPtr dataPtr;
	if (m_collectionCompPtr->GetObjectData(tenantId, dataPtr)){
		const IExternalServiceConfiguration* configurationPtr = dynamic_cast<const IExternalServiceConfiguration*>(dataPtr.GetPtr());
		if ((configurationPtr != nullptr) && (configurationPtr->GetTenantId() == tenantId)){
			entries = configurationPtr->GetEntries();
			isStored = true;

			return true;
		}
	}
	else{
		// Nothing stored yet. Settings that exist but cannot be read must not be replaced by new ones.
		bool isRead = true;
		const QByteArrayList ids = imtauth::CollectionSelection::SelectIds(
					*m_collectionCompPtr,
					imtauth::CollectionSelection::ColumnEquals("TenantId", tenantId),
					{QByteArrayLiteral("TenantId")},
					&isRead);
		if (isRead && !ids.contains(tenantId)){
			return true;
		}
	}

	SendErrorMessage(0, QStringLiteral("The external services of the organization '%1' could not be read").arg(QString::fromUtf8(tenantId)), "ExternalServiceRegistry");

	return false;
}


bool CExternalServiceRegistryComp::WriteEntries(const QByteArray& tenantId, const Entries& entries, bool isStored) const
{
	IExternalServiceConfigurationUniquePtr configurationPtr = m_configurationFactoryCompPtr.CreateInstance();
	if (!configurationPtr.IsValid()){
		return false;
	}

	configurationPtr->SetTenantId(tenantId);
	configurationPtr->SetEntries(entries);

	const bool retVal = isStored
				? m_collectionCompPtr->SetObjectData(tenantId, *configurationPtr)
				: !m_collectionCompPtr->InsertNewObject("ExternalServiceConfiguration", QString::fromUtf8(tenantId), QString(), configurationPtr.GetPtr(), tenantId).isEmpty();
	if (!retVal){
		SendErrorMessage(0, QStringLiteral("The external services of the organization '%1' could not be stored").arg(QString::fromUtf8(tenantId)), "ExternalServiceRegistry");
	}

	return retVal;
}


IExternalServiceRegistry::Services CExternalServiceRegistryComp::MergeServices(const Entries& entries) const
{
	Services services;
	const IExternalServiceDescription::Descriptions descriptions = m_catalogCompPtr->GetDescriptions();
	for (const IExternalServiceDescription::Description& description: descriptions){
		Service service;
		service.description = CompleteDescription(description);
		service.isEnabled = description.isEnabledByDefault;
		services.append(service);
	}

	for (const Entry& entry: entries){
		if (entry.isCustom){
			Service service;
			service.description = CreateCustomDescription(entry);
			service.isCustom = true;
			services.append(service);
		}
	}

	Services retVal;
	const IExternalServiceCatalog::Categories categories = m_catalogCompPtr->GetCategories();
	for (const IExternalServiceCatalog::Category& category: categories){
		for (Service service: services){
			if (service.description.categoryId != category.id){
				continue;
			}

			const int index = FindEntry(entries, service.description.id);
			if ((index >= 0) && (entries.at(index).isCustom == service.isCustom)){
				const Entry& entry = entries.at(index);
				service.isEnabled = entry.isEnabled;
				service.isDefault = entry.isDefault;
				service.workMode = entry.workMode;
				service.endpoint = service.description.isEndpointEditable ? entry.endpoint : QString();
				service.model = entry.model;
				service.hasApiKey = !entry.protectedApiKey.isEmpty();
				service.updatedAt = entry.updatedAt;
			}

			// The product or the operator may have withdrawn the stored mode.
			if (!service.description.workModes.contains(service.workMode)){
				service.isEnabled = service.isEnabled && service.workMode.isEmpty();
				service.workMode = service.description.workModes.value(0);
			}

			retVal.append(service);
		}
	}

	return retVal;
}


IExternalServiceDescription::Description CExternalServiceRegistryComp::CompleteDescription(const IExternalServiceDescription::Description& description) const
{
	IExternalServiceDescription::Description retVal = description;

	imtassist::CAssistantProviderPresets::Preset preset;
	const bool isCallable = description.presetId.isEmpty() || FindPreset(description.presetId, preset);
	if (!isCallable || (description.isEndpointEditable && !*m_allowCustomEndpointsAttrPtr)){
		retVal.workModes.removeAll(WorkMode::s_direct);
	}

	if (retVal.credentialHint.isEmpty()){
		retVal.credentialHint = preset.credentialHint;
	}

	return retVal;
}


IExternalServiceDescription::Description CExternalServiceRegistryComp::CreateCustomDescription(const Entry& entry) const
{
	IExternalServiceDescription::Description description;
	description.id = entry.serviceId;
	description.name = entry.name;
	description.categoryId = entry.categoryId;
	description.isEndpointEditable = true;
	description.workModes = QByteArrayList({WorkMode::s_manual});

	const IExternalServiceCatalog::Categories categories = m_catalogCompPtr->GetCategories();
	for (const IExternalServiceCatalog::Category& category: categories){
		if ((category.id == entry.categoryId) && category.isModelCategory){
			description.presetId = s_customModelPresetId;
			description.workModes.append(WorkMode::s_direct);
		}
	}

	// The server does not call the other services, their address is the page for the user.
	if (description.presetId.isEmpty()){
		description.website = entry.endpoint;
	}

	return CompleteDescription(description);
}


IExternalServiceRegistry::SaveResult CExternalServiceRegistryComp::ValidateService(const Service& service, const Services& services) const
{
	if (service.isCustom){
		bool isCategoryKnown = false;
		const IExternalServiceCatalog::Categories categories = m_catalogCompPtr->GetCategories();
		for (const IExternalServiceCatalog::Category& category: categories){
			isCategoryKnown = isCategoryKnown || (category.id == service.description.categoryId);
		}

		if (!isCategoryKnown){
			return SR_UNKNOWN_CATEGORY;
		}

		if (service.description.name.isEmpty() || !IsSingleLine(service.description.name, MAX_NAME_LENGTH)){
			return SR_INVALID_NAME;
		}

		int customCount = 1;
		for (const Service& otherService: services){
			if (otherService.description.id == service.description.id){
				continue;
			}

			if (otherService.description.name.compare(service.description.name, Qt::CaseInsensitive) == 0){
				return SR_NAME_EXISTS;
			}

			customCount += otherService.isCustom ? 1 : 0;
		}

		if (customCount > MAX_CUSTOM_SERVICES){
			return SR_TOO_MANY_SERVICES;
		}
	}

	if (!service.description.workModes.contains(service.workMode)){
		return SR_INVALID_WORK_MODE;
	}

	if (!service.endpoint.isEmpty() && !IsPublicEndpoint(service.endpoint)){
		return SR_INVALID_ENDPOINT;
	}

	if (!IsSingleLine(service.model, MAX_TEXT_LENGTH)){
		return SR_INVALID_MODEL;
	}

	// Incomplete settings can be saved as long as nobody uses them.
	if (!service.isEnabled || (service.workMode != WorkMode::s_direct)){
		return SR_OK;
	}

	if (!service.description.presetId.isEmpty() && service.model.isEmpty()){
		return SR_INVALID_MODEL;
	}

	Connection connection;
	if (!CreateConnection(service, QByteArray(), connection)){
		return SR_INVALID_ENDPOINT;
	}

	return service.hasApiKey ? SR_OK : SR_API_KEY_NEEDED;
}


bool CExternalServiceRegistryComp::CreateConnection(const Service& service, const QByteArray& apiKey, Connection& connection) const
{
	connection = Connection();

	const IExternalServiceDescription::Description& description = service.description;
	const QString endpoint = description.isEndpointEditable ? service.endpoint : description.endpoint;
	imtassist::CAssistantProviderPresets::Preset preset;
	if (FindPreset(description.presetId, preset)){
		imtassist::CAssistantProviderPresets::Parameters parameters;
		parameters.endpoint = endpoint;
		parameters.model = service.model.toUtf8();
		if (!imtassist::CAssistantProviderPresets::ApplyPreset(preset, parameters, connection.settings)){
			return false;
		}

		connection.presetId = description.presetId;
	}
	else{
		connection.settings.endpoint = QUrl(endpoint, QUrl::StrictMode);
		connection.settings.authHeaderName = description.authHeaderName;
		connection.settings.authValuePrefix = description.authValuePrefix;
	}

	connection.settings.apiKey = apiKey;

	return
				connection.settings.endpoint.isValid() &&
				!connection.settings.endpoint.host().isEmpty() &&
				(!description.isEndpointEditable || IsPublicEndpoint(endpoint));
}


bool CExternalServiceRegistryComp::IsHostAllowed(const Service& service, const QUrl& url) const
{
	if (!service.description.isEndpointEditable){
		return true;
	}

	// The name of the tenant must not lead into the network of the server.
	const QList<QHostAddress> addresses = ResolveHost(url.host());
	for (const QHostAddress& address: addresses){
		if (!IsPublicAddress(address)){
			return false;
		}
	}

	return !addresses.isEmpty();
}


bool CExternalServiceRegistryComp::ReadApiKey(const Entries& entries, const QByteArray& serviceId, QByteArray& apiKey) const
{
	apiKey.clear();

	const int index = FindEntry(entries, serviceId);

	return
				(index >= 0) &&
				m_secretProtectorCompPtr.IsValid() &&
				m_secretProtectorCompPtr->Unprotect(entries.at(index).protectedApiKey, apiKey) &&
				!apiKey.isEmpty();
}


} // namespace imtintegration


