# External services

Many products work with services of other companies: language models, generators, converters. This module gives every
product the same settings for them. The product only describes its services; storage, protection of the API keys,
permissions, connection check and the page are ready.

## Parts

| Part | Content |
| --- | --- |
| `imtintegration` | Catalog of the product (`IExternalServiceCatalog`, `IExternalServiceDescription`), settings of a tenant (`IExternalServiceConfiguration`) and the registry that puts them together (`IExternalServiceRegistry`) |
| `imtintegrationdb` | SQL table `ExternalServiceConfigurations`, one row for each tenant |
| `imtintegrationgql` | GraphQL API (`Sdl/imtintegration/1.0/ExternalServices.sdl`) |
| `imtintegrationgui` | `ExternalServicesPage` for the settings, `ExternalServicesProvider` for pages that offer the services |
| `ImtIntegrationPck`, `ImtIntegrationVoce` | Components and the ready composition `TenantExternalServices` |

## Work modes

| Mode | Who works with the service |
| --- | --- |
| `manual` | The user, on the page of the service. The files are transferred by hand |
| `local` | A program on the computer of the user, with the account of the user |
| `direct` | The server, with the API key of the organization |

A service names the modes it supports; the first one is the default. The organization switches a service on, chooses one
of its modes and can mark one service of each category as the first choice.

## Use in a product

1. Describe the services with `ImtIntegrationPck/ExternalService`, e.g.

	| Attribute | Language model | Converter |
	| --- | --- | --- |
	| `ServiceId` | `claude` | `converter` |
	| `Name` | Claude | Converter |
	| `CategoryId` | `assistant` | `conversion` |
	| `WorkModes` | `manual`, `direct` | `manual`, `direct` |
	| `Preset` | `anthropic` | |
	| `Endpoint` | | `https://api.example.com/v1/jobs` |
	| `CheckEndpoint` | | `https://api.example.com/v1/account` |
	| `AuthHeaderName`, `AuthValuePrefix` | | `x-api-key`, empty |

	A `Preset` is one of `imtassist::CAssistantProviderPresets`. It brings the address and the headers, and the service gets
	a model. Without a preset the address and the header of the key come from the description.

2. Put them into an `ImtIntegrationPck/ExternalServiceCatalog`. `CategoryIds` and `CategoryNames` set the groups and their
   order. In the categories of `ModelCategoryIds` an organization can add its own server with an OpenAI compatible API.

3. Add `ImtIntegrationVoce/TenantExternalServices` to the server: `Catalog`, `DatabaseEngine`, `SecretProtector`, `Log`, and the
   permissions of the product as `ViewPermission` and `EditPermission`. Register its `ExternalServiceController` with the other
   GraphQL handlers and call `ImtCoreInitIntegrationSqlResources()`.

4. Add the page to the client and call `ImtCoreInitIntegrationQmlResources()`:

	```qml
	ExternalServicesPage {
		canEdit: PermissionsController.checkPermission("/Services/Configure")
	}
	```

The names and descriptions of the catalog are written in English. With a `TranslationManager` the server translates them
(context `Attribute`).

### Call a service from the server

```cpp
imtintegration::IExternalServiceRegistry::Connection connection;
if (m_registryCompPtr->GetConnection(tenantId, "claude", connection)){
	imtassist::CAssistantProviderPresets::Preset preset;
	if (imtassist::CAssistantProviderPresets::FindPreset(connection.presetId, preset)){
		std::shared_ptr<imtassist::IHttpAssistantProvider> providerPtr = imtassist::CAssistantProviderPresets::CreateProvider(preset.protocol);
		providerPtr->SetSettings(connection.settings);
	}
}
```

`GetConnection()` only succeeds for a service that is switched on and has the mode `direct`. Call it for every request and do
not keep the result: the organization can change the key at any time.

### Offer the services on a page

```qml
ExternalServicesProvider {
	id: services
	onlyEnabled: true
}
```

`services.servicesOf("assistant")` are the services to choose from and `services.defaultServiceOf("assistant")` is the one to propose.

## Security

- The tenant is always the one of the authenticated request. It is no field of the API.
- Reading needs `ViewPermission`. Saving, removing and checking need `EditPermission`.
- An API key is stored in protected form (`imtcrypt::ISecretProtector`) and never returned or logged; clients only see whether
  there is one. Without a `SecretProtector` no key can be stored.
  Use `ImtCryptPck/AesGcmSecretProtector` with the `SecretStore` of the server.
- A key belongs to the address it was entered for. Another address drops it, and a check never sends it there.
- An address given by an organization makes the server send requests to it. This is off (`AllowCustomEndpoints`); with it the
  address must be `https`, without credentials and query, and neither the address nor the addresses its name leads to may be
  in a private network. The name is resolved before the request and once more by the request itself, so a server that
  reaches sensitive machines also needs a firewall for its outgoing connections.
- The connection check is a `GET` request without costs, follows no redirection and runs at most twice at the same time.
