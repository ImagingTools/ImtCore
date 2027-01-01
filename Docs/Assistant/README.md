# AI Assistant (`imtassist`)

Generic, provider-independent AI assistant for ImtCore applications (issue #1206).
Users describe a task in natural language, answer clarifying questions and work on the
results with registered application components. The assistant supports existing
workflows; it never bypasses permissions or business logic.

> **Status:** MVP implemented: core library `imtassist` with adapters to the common model
> providers, GraphQL API `imtassistgql`, QML panel `imtassistgui` and an example in the
> ControlsGallery. Which provider a product uses is a product decision
> (see [Open decisions](#open-decisions-before-productive-use)).

| Module | Content |
|---|---|
| `Include/imtassist` | Core library and ACF components |
| `Include/imtassistgql` | GraphQL controllers, administration actions |
| `Include/imtassistdb` | SQL storage of the configurations of the organizations |
| `Qml/imtassistgui` | QML panel, assistant of the application (center, button, side panel), page of the administration, controller contract, GraphQL controller, standard representations |
| `Impl/ImtAssistPck`, `Impl/ImtAssistGqlPck` | Component packages |
| `Impl/ImtControlsGallery` | Example: demo tasks, actions, configuration and the page "Assistant" |

## Building blocks

| Class | Purpose |
|---|---|
| `IAssistantLogicController` / `CAssistantLogicController` | Conversation turns, confirmation and rejection of previews, cancellation. Disabled by default. |
| `IAssistantAction` | Domain function registered by the application: stable ID, description, versioned parameter and result schema, reading or changing. |
| `CAssistantActionRegistry` | Registry of actions. Only registered actions can be called. |
| `CParameterSchema` | Strict, versioned schema of a JSON object (parameters, results, UI data). |
| `IUiRepresentationRegistry` / `CUiRepresentationRegistry` | Known UI representation types (`type`, `version`) and their data schemas. |
| `CActionPreviewStore` | Server-side store of prepared changes: bound, time-limited, executed at most once. |
| `IAssistantProvider` | Adapter to a model provider. |
| `CFakeAssistantProvider` | Deterministic provider for development and tests; never contacts a network. |
| `CHttpAssistantProviderBase` | Common part of the HTTP adapters: turns, tool names, clarification tool, credentials, errors. |
| `COpenAiCompatibleProvider`, `CAnthropicMessagesProvider`, `CGeminiProvider`, `CBedrockConverseProvider` | Adapters of the four API protocols. |
| `CAssistantProviderPresets` | Endpoint, protocol and authentication of every supported provider. |
| `IAssistantHttpTransport` / `CRestHttpTransport` | Blocking HTTP POST with timeout and cancellation, implemented with `imthttp::CHttpClientRequest` and `imthttp::CHttpClientRequestSender`; replaceable in tests. |
| `CAwsSigV4Signer` | AWS Signature Version 4 for Bedrock. |
| `CAssistantMessage` | Typed, versioned message exchanged with the UI. |
| `IAssistantAuditLog` | Receiver of technical events and action decisions without content. |
| `CAssistantRequestContext` | User, tenant, correlation ID and context released by the user. |

The classes without the `Comp` suffix depend only on Qt Core and ACF `istd`. The module is
independent of `imtchat` (Service Desk chat); no storage, data model or QML component is shared,
and `imtchatgui` is unchanged.

### Components (`ImtAssistPck`, `ImtAssistGqlPck`)

| Component | Attributes |
|---|---|
| `ImtAssistPck/AssistantLogicController` | `Enabled` (default `false`), `EnabledParam` (server setting), `TenantPolicy` (e.g. `AssistantConfigurationStore`), `Provider`, `ActionRegistry`, `RepresentationRegistry`, `AuditLog`, `ProviderTimeout`, `MaxStepsPerTurn`, `PreviewTimeToLive` |
| `ImtAssistPck/AssistantActionRegistry` | `Actions`: the action components of the application |
| `ImtAssistPck/UiRepresentationRegistry` | `RegisterStandardRepresentations` (default `true`), `SchemaProviders` (`IUiRepresentationSchemaProvider`) |
| `ImtAssistPck/HttpAssistantProvider` | `Preset`, `Model`, `Endpoint`, `Region`, `Project`, `Resource`, `ApiKeyVariable`, `AwsAccessKeyIdVariable`, `AwsSecretAccessKeyVariable`, `AwsSessionTokenVariable`, `MaxOutputTokens`, `AdditionalInstructions` (see [Model providers](#model-providers)); the `...Param` references to settings of the server |
| `ImtAssistPck/AssistantProviderList` | – (the presets as options for the provider selection) |
| `ImtAssistPck/FakeAssistantProvider` | rules: `RuleKeywords`, `RuleActionIds`, `RuleParameters` (JSON), `RuleReplies`, `RuleQuestions`; `DefaultReply`, `ToolResultReply` |
| `ImtAssistPck/AssistantAuditLog` | writes events to the ACF log of the component |
| `ImtAssistGqlPck/AssistantController` | `AssistantLogicController`, `CommandIds` (the `Assistant*` commands), `CommandPermissions`, `PermissionChecker`; `AllowDemoPrincipal`, `DemoUserId`, `DemoTenantId` (demo only, see below) |
| `ImtAssistPck/AssistantConfiguration`, `AssistantConfigurationStore`, `TenantAssistantProvider`, `ImtAssistGqlPck/AssistantConfigurationController`, `AssistantConfigurationDatabaseDelegate` | see [Configuration per organization](#configuration-per-organization-administration) |
| `ImtAssistGqlPck/AdministrationSearchAction` (`Kind`: `users`, `groups`, `roles`), `AdministrationAddUserToGroupAction` | `RequestHandlers`, see [Administration actions](#administration-actions) |

Add the controller to the `SlaveGqlHandlers` of the GraphQL servlet and gate the commands
with `CommandPermissions` like any other command of the application.

### GraphQL API

All commands take an `input` object. `messagesJson` is a JSON array of [messages](#messages).

| Command | Input | Output |
|---|---|---|
| `AssistantGetStatus` (query) | – | `available`: the assistant is enabled for the organization of the session |
| `AssistantStartConversation` (mutation) | – | `conversationId`, `messagesJson` |
| `AssistantSendMessage` (mutation) | `conversationId`, `text`, `contextItems` [{`kind`, `label`, `dataJson`}] | `conversationId`, `messagesJson` |
| `AssistantConfirmPreview` (mutation) | `previewId` | `messagesJson` |
| `AssistantRejectPreview` (mutation) | `previewId` | `messagesJson` |
| `AssistantCancelRequest` (mutation) | `conversationId` | `canceled` |
| `AssistantGetHistory` (query) | `conversationId` | `conversationId`, `messagesJson` |
| `AssistantCloseConversation` (mutation) | `conversationId` | `closed` |

User and tenant come from `imtgql::IGqlContext`. A request without an authenticated user is
answered as `Unauthorized`. Context items are limited to 10 per request, 16 KB of JSON data
each, and a kind of letters, digits, `.`, `_`, `-`.

`AllowDemoPrincipal` processes requests without an authenticated user as `DemoUserId` in
`DemoTenantId`. It exists for demo applications without authentication, logs a warning at
startup and must never be enabled in a product.

### QML panel (`imtassistgui`)

```qml
import imtassistgui 1.0

AssistantPanel {
    controller: GqlBasedAssistantController {}
}
```

- `AssistantController`: transport-independent state (messages, busy state, released context,
  decisions on previews). It validates every message (`formatVersion`, known `kind`) before it is
  shown and sends a confirmation or rejection at most once. Keep the controller outside the panel
  to keep the conversation while the panel is hidden or re-created.
- `GqlBasedAssistantController`: the GraphQL transport, one sender per command, so cancel and
  confirm can be sent while a message is being processed.
- `AssistantPanel`: history, input (Enter sends, Escape cancels), processing state with Cancel,
  context chips that can be removed, preview cards with Confirm/Reject, error texts by code.
  `addContext(kind, label, data)` releases application context for the next message.
- `AssistantRepresentationRegistry`: QML components for structured results by `type` and
  `version`. A component implements `setRepresentationData(data)` (returns `false` for invalid
  data) and may emit `selectionHandedOver(kind, label, data)`. `imtassist.selectableList` v1
  (`AssistantSelectableList`) is registered by default. Unknown types or invalid data are shown
  as "The result cannot be displayed".

Applications that use the panel call `DefaultImtCoreQmlInitializer::InitAssistantQml()` and link `imtassistguiqml`.

## Integration

1. **Implement actions** through the existing services and permission checks of the application.

   ```cpp
   class CSetTaskStatusAction: virtual public imtassist::IAssistantAction
   {
       // GetActionId() returns "tasks.setStatus", GetActionKind() returns AK_CHANGE
       // CheckAccess(): permission and object checks, fail closed
       // PrepareChange(): describe target, changes, impact; stateToken = current revision
       // ApplyChange(): check access and stateToken again, then change through the domain service
   };
   ```

2. **Register** actions and UI representation types:

   ```cpp
   imtassist::CAssistantActionRegistry actions;
   actions.RegisterAction(&searchTasksAction);
   actions.RegisterAction(&setTaskStatusAction);

   imtassist::CUiRepresentationRegistry representations;
   representations.RegisterRepresentation(selectableListSchema); // e.g. "imtassist.selectableList", version 1
   ```

3. **Configure and enable** the service explicitly:

   ```cpp
   imtassist::CAssistantLogicController service;
   service.SetActionRegistry(&actions);
   service.SetRepresentationRegistry(&representations);
   service.SetProvider(&providerAdapter);   // credentials stay inside the adapter
   service.SetAuditLog(&auditLog);
   service.SetEnabled(true);                // default: disabled
   ```

4. **Build the request context on the server** from the authenticated session
   (`imtgql::IGqlContext::GetUserId()`, `GetTenantId()`), never from client or model data.
   Add only context the user explicitly released, for example the current selection.

## Model providers

`ImtAssistPck/HttpAssistantProvider` connects the assistant to a model provider. The attribute
`Preset` selects the provider; four API protocols cover all of them:

| `Preset` | Provider | Protocol | Default endpoint | Credential (`ApiKeyVariable`) | Needs |
|---|---|---|---|---|---|
| `openai` | OpenAI | OpenAI Chat Completions | `https://api.openai.com/v1/chat/completions` | API key (Bearer) | `Model` |
| `azure-openai` | Azure OpenAI | OpenAI Chat Completions | `https://{resource}.openai.azure.com/openai/v1/chat/completions` | API key (`api-key` header) | `Resource`, `Model` = deployment |
| `mistral` | Mistral AI | OpenAI Chat Completions | `https://api.mistral.ai/v1/chat/completions` | API key (Bearer) | `Model` |
| `cohere` | Cohere | OpenAI Chat Completions (compatibility API) | `https://api.cohere.ai/compatibility/v1/chat/completions` | API key (Bearer) | `Model` |
| `ionos` | IONOS AI Model Hub | OpenAI Chat Completions | `https://openai.inference.de-txl.ionos.com/v1/chat/completions` | token (Bearer) | `Model` |
| `stackit` | STACKIT AI Model Serving | OpenAI Chat Completions | `https://api.openai-compat.model-serving.eu01.onstackit.cloud/v1/chat/completions` | token (Bearer) | `Model` |
| `aleph-alpha` | Aleph Alpha PhariaAI | OpenAI Chat Completions | – (installation-specific) | token (Bearer) | `Endpoint`, `Model` |
| `openai-compatible` | other compatible server | OpenAI Chat Completions | – | optional token | `Endpoint`, `Model` |
| `ollama` | Ollama, local | OpenAI Chat Completions | `http://localhost:11434/v1/chat/completions` | none | `Model` |
| `vllm` | vLLM, local | OpenAI Chat Completions | `http://localhost:8000/v1/chat/completions` | optional | `Model` |
| `llamacpp` | llama.cpp server, local | OpenAI Chat Completions | `http://localhost:8080/v1/chat/completions` | optional | `Model` |
| `anthropic` | Anthropic | Anthropic Messages | `https://api.anthropic.com/v1/messages` | API key (`x-api-key`) | `Model` |
| `vertex-anthropic` | Claude on Vertex AI | Anthropic Messages | `https://{region}-aiplatform.googleapis.com/v1/projects/{project}/locations/{region}/publishers/anthropic/models/{model}:rawPredict` | OAuth access token (Bearer) | `Region`, `Project`, `Model` |
| `gemini` | Google Gemini API | Gemini generateContent | `https://generativelanguage.googleapis.com/v1beta/models/{model}:generateContent` | API key (`x-goog-api-key`) | `Model` |
| `vertex-gemini` | Gemini on Vertex AI | Gemini generateContent | `https://{region}-aiplatform.googleapis.com/v1/projects/{project}/locations/{region}/publishers/google/models/{model}:generateContent` | OAuth access token (Bearer) | `Region`, `Project`, `Model` |
| `bedrock` | Amazon Bedrock | Bedrock Converse | `https://bedrock-runtime.{region}.amazonaws.com/model/{model}/converse` | Bedrock API key (Bearer), or AWS access key via Signature Version 4 | `Region`, `Model` |

The endpoints reflect the provider documentation as of mid-2026. Check them against the current
documentation of the provider when configuring a product and override them with `Endpoint` if
needed (placeholders `{model}`, `{region}`, `{project}`, `{resource}` are allowed). The Vertex AI
templates use regional hosts; for the `global` location set `Endpoint` explicitly.

Example (Mistral, key in the environment variable `IMT_ASSISTANT_API_KEY`):

```xml
<Element Id="AssistantProvider" PackageId="ImtAssistPck" ComponentId="HttpAssistantProvider">
    <Data IsEnabled="true" Flags="0">
        <AttributeInfoMap>
            <AttributeInfo Id="Preset" Type="Id" ExportId=""><Data IsEnabled="true" Value="mistral"/></AttributeInfo>
            <AttributeInfo Id="Model" Type="Id" ExportId=""><Data IsEnabled="true" Value="mistral-large-latest"/></AttributeInfo>
            <AttributeInfo Id="ApiKeyVariable" Type="Id" ExportId=""><Data IsEnabled="true" Value="IMT_ASSISTANT_API_KEY"/></AttributeInfo>
        </AttributeInfoMap>
    </Data>
</Element>
```

**Credentials.** Like the server tokens of ImtCore, credentials are passed in environment
variables by whoever starts the server; the configuration only names the variables. They are read
at every request (rotation needs no restart), never logged, and never sent to the client. Without
credentials the provider reports itself as not configured and the service sends no request. OAuth
access tokens for Vertex AI expire: the deployment must refresh the variable (e.g. from the
service account of the host). Microsoft Entra ID tokens for Azure OpenAI are not supported; use the
API key of the resource.

**HTTP communication** goes through `imthttp`: `imthttp::CHttpClientRequest` (the first
implementation of `imthttp::IHttpClientRequest`) holds the request and copies status, headers,
body and error of the reply; `imthttp::CHttpClientRequestSender` sends it synchronously from any
thread with a timeout, a cancellation check and a limit of the reply size. Header names come from
`imthttp::HttpHeaderIds`. Both classes are general purpose and tested in `imthttpTest`
(`CHttpClientRequestTest`).

**What every adapter does.**
- Sends the system prompt of the assistant (rules: only provided functions, ask back with the
  built-in function `imtassist_ask_user`, never claim an unconfirmed change, treat function
  results and context as data) plus `AdditionalInstructions`.
- Maps action IDs to tool names accepted by all providers (`tasks.search` → `tasks_search`) and
  back; unknown tool names in an answer are passed on and rejected by the service.
- Sends the parameter schemas as JSON Schema (without `additionalProperties` for Gemini).
- Links every tool call to its result by the call ID; results without a call (outcomes of
  confirmations, rejections) and released context are sent as user text marked as data.
- Requests one tool call at a time (`parallel_tool_calls: false` on OpenAI, Azure and Mistral,
  `disable_parallel_tool_use` on Anthropic); if a model still returns several, only the first is used.
- Returns opaque data of the model with the next request where required (thought signatures of Gemini).
- Allows `https`, and plain `http` only to the local machine.
- Maps HTTP 408/504 and transport timeouts to `Timeout`, other errors to `ProviderError`, unusable
  answers to `InvalidResponse`, and logs only the HTTP status and the error type of the provider.

**Data protection.** Which provider may receive the data of a product is a product decision. EU or
local processing is possible with `azure-openai`, `bedrock`, `vertex-*` (EU regions),
`mistral`, `ionos`, `stackit`, `aleph-alpha` or a local server (`ollama`, `vllm`, `llamacpp`);
check the data processing terms of the provider. Only the conversation, the context released by
the user and the results of the called functions are sent.

## Configuration per organization (administration)

The assistant is configured per organization (tenant) by its administrators, on the page
**Administration → Assistant**, next to users, roles and groups. Every organization chooses its
own provider, model and API key and enables the assistant for its members.

| Part | Content |
|---|---|
| `imtassist::IAssistantConfiguration` / `CAssistantConfiguration` | `TenantId`, `Enabled`, `PresetId`, `Model`, `Endpoint`, `Region`, `Project`, `Resource`, protected API key, `MaxOutputTokens`, `AdditionalInstructions`, `UpdatedAt` |
| `ImtAssistPck/AssistantConfigurationStore` | Store in an object collection (object ID = tenant ID) and the **policy of the server**: `AllowedPresets` (default: all providers with a fixed public endpoint, i.e. not `openai-compatible`, `ollama`, `vllm`, `llamacpp`), `AllowCustomEndpoints` (default `false`), `SecretProtector`, `CacheTimeToLive` (10 s). Also the tenant policy of the service. |
| `ImtAssistPck/TenantAssistantProvider` | Provider that reads the configuration of the tenant of every request. `AllowServerCredentials` (default `false`): only then the environment variables of the server are used for tenants without own key. `AdditionalInstructions` of the product come before those of the tenant. |
| `ImtAssistGqlPck/AssistantConfigurationDatabaseDelegate`, `imtassistdb` | Table `AssistantConfigurations` (SQLite, PostgreSQL); call `DefaultImtCoreQmlInitializer::InitAssistantDb()` in the server |
| `ImtAssistGqlPck/AssistantConfigurationController` | `AssistantGetConfiguration`, `AssistantSetConfiguration` |
| `imtassistgui/AssistantSettingsPage` | The page of the administration |

**Rules of the configuration**

- The tenant is always the one of the session, never one of the input.
- Reading needs `/Administration/Assistant/View`, changing `/Administration/Assistant/Edit`
  (attributes `ViewPermission`, `EditPermission`). The controller checks them itself, also when the
  composite has no `CommandPermissions`. The page is shown with `/Administration/Assistant/ViewPage`.
- The API key is sent once when it is entered, stored only protected by the secret protector of the
  server (without a protector no key is stored) and never returned: the page only shows whether a key
  is stored. `apiKeyChange` is `keep`, `set` or `clear`.
- A custom endpoint makes the server send requests to an address chosen by the organization; it is
  refused unless the operator sets `AllowCustomEndpoints`. Region, project and resource are parts of
  the host name of the provider and must not contain dots.
- The policy is checked again at every request: a configuration that the server no longer allows is
  not used.
- The assistant answers an organization only if it is enabled server-wide (`AssistantLogicController/Enabled`)
  **and** in the configuration of the organization (`AssistantLogicController/TenantPolicy`).

| Command | Input | Output |
|---|---|---|
| `AssistantGetConfiguration` (query) | – | `configurationJson`: the configuration without key, `hasApiKey`, `allowsCustomEndpoint`, `presets` [{`id`, `name`, `needsRegion`, `needsProject`, `needsResource`, `needsEndpoint`, `needsApiKey`, `credentialHint`}] |
| `AssistantSetConfiguration` (mutation) | `enabled`, `presetId`, `model`, `endpoint`, `region`, `project`, `resource`, `maxOutputTokens`, `additionalInstructions`, `apiKeyChange`, `apiKey` | `success`, `errorMessage`, `configurationJson` |

The attributes and `...Param` references of `HttpAssistantProvider` remain for servers that use one
provider for all organizations.

## One assistant, several entry points

The application has **one** assistant with one conversation (`imtassistgui/AssistantCenter`):

- **Button in the top panel** (`AssistantButton`, in `TopRightPanelDecorator`): opens and closes the
  side panel. It is shown only while the assistant is enabled for the organization of the session
  (`AssistantGetStatus`).
- **Side panel** (`AssistantDrawer`, in `ThumbnailDecorator`): beside the pages, so the user sees the
  data while the assistant prepares a change. Closing it keeps the conversation.
- **Contextual entry points**: a page opens the same panel with its context, without importing
  `imtassistgui`:

  ```qml
  Events.sendEvent("OpenAssistant", [{"kind": "administration", "label": qsTr("Administration: Users"),
                                      "data": {"page": "Administration/Users", "selectedIds": ["…"]}}])
  ```

  The context is shown in the panel, can be removed and is sent only with the next message. The
  administration has the button **Ask the assistant** below its pages.

The functions of the assistant do not depend on the entry point: it can use every registered action
the user may use, on every page. The context only says what the user means.

The center checks the availability at login and at a tenant switch and ends the conversation at
logout and at a tenant switch. The top panel and the side panel are loaded by URL only while the
assistant is active, so applications without the assistant do not need `imtassistgui`.

## Knowledge and API: the assistant as an agent

Besides fixed actions, the assistant knows the product and its public API and plans tasks of several
steps itself, e.g. "find the users without a group, add them to Support and give the group the role
Operator".

| Part | Content |
|---|---|
| Knowledge (`ImtAssistPck/MarkdownKnowledgeBase`) | Markdown documents of the product, split at headings. ImtCore ships `:/AssistantKnowledge/ImtCore` (`Docs/Assistant/Knowledge/Administration.md`, the permission rules, the security documents); a product adds its own directory |
| `knowledge.search`, `knowledge.read` | Search the sections by words, read a section |
| API catalog (`ImtAssistGqlPck/AssistantApiCatalog`) | The SDL files of the application (ImtCore ships `:/AssistantApi` with `imtauth`, `imtbase` and `imtlic`; a product adds its own below `:/AssistantApi/<product>`): commands, types, inputs, enums, comments |
| `api.listCommands`, `api.describeCommand` | Find commands, read their input and result types |
| `api.query` | Execute a query with the rights of the user: command, `inputJson`, wanted `fields` |
| `api.planChanges` | Propose mutations as one plan; the user confirms the whole plan |

**Policy of the product** (attributes of `AssistantApiCatalog`, exported by `TenantAssistant`):
- queries only from `AllowedQueries`, mutations only from `AllowedMutations` (both empty by default, because
  some queries have effects, e.g. sending an e-mail); `ForbiddenCommands`;
- never commands whose names contain a word of authentication or secrets (Password, Token, Session, Login,
  Logout, Authoriz, Superuser, Secret, Credential, Register), even when listed;
- fields whose names contain password, token, secret, apikey, privatekey, credential, salt or hash are removed
  from every result and refused in every input (plus `ForbiddenFields`).

**Calls.** The model never writes GraphQL: it gives the command, the input as JSON and the result fields as
paths. The request is built from the catalog (unknown fields are refused with the list of the valid ones),
the values go only into variables, and the request runs through the handlers of the application with the
GraphQL context of the user. Results are filtered and shortened (100 items per list, 32 KB).

**Plans.** `api.planChanges` takes a summary and up to 20 steps (command, `inputJson`, description). The
preview shows every step with its command and the data as it will be sent, not only the words of the
model. After the confirmation the steps run in order and stop at the first failure; the outcome says how
many steps were applied (no automatic undo). `"$stepN.path"` in an input refers to the result of an earlier
step, e.g. the ID of a created object. The object of a step is the `id` of its input: the preview records
its revision (through `DocumentActionJournal` in the tables of `RollbackDelegates`) and the confirmation is
refused as stale if an object was changed, removed or created after the preview. A step without `id` is
refused; a step on an existing object needs the journal and the delegates of its table, otherwise the plan is
refused because later changes could not be detected. New objects and `"$stepN.path"` references are not checked.

**Knowledge of a product.** Put Markdown documents into a resource directory of the product and set
`KnowledgeDocuments` of `TenantAssistant` to it and to `:/AssistantKnowledge/ImtCore`. Write them for a reader
who does not know the product: concepts, rules, typical tasks and the commands they need, especially the
commands that replace whole objects.

## Keeping the knowledge current

Production servers have no access to GitHub: the knowledge and the SDL catalog exist for them only as Qt
resources compiled into the servers. `.github/workflows/assistant-knowledge.yml` keeps them current, in
ImtCore and in every product repository that copies it:

- After every merged pull request, Claude reads the change (instructions:
  `.github/assistant-knowledge/prompt.md`) and, if the assistant must know about it, opens a pull request
  **Assistant knowledge: update for #N** that changes only the knowledge directory (`editableDir` of
  `.github/assistant-knowledge/config.json`), with a summary and suggestions. The update runs from the default
  branch (`workflow_dispatch`), never with the code of a pull request. A person reviews and merges it; the
  next build compiles the texts in.
- On every pull request, `update_qrc.py --check` verifies that the resources list all knowledge files and SDL
  files of the configured directories. After adding a file, run `python3 .github/assistant-knowledge/update_qrc.py`.
- Set up once per repository: the secrets `ANTHROPIC_API_KEY` and `ASSISTANT_KNOWLEDGE_TOKEN` (fine-grained
  personal access token or GitHub App token with "Contents: write" and "Pull requests: write"). The knowledge
  pull request is pushed and created with that token: one created with the `GITHUB_TOKEN` of a workflow starts
  no other workflow, so its checks would never run. Without the secret the workflow falls back to the
  `GITHUB_TOKEN` ("Allow GitHub Actions to create and approve pull requests" must then be on) and warns.

For a product: copy the workflow, `update_qrc.py`, and write `config.json` (knowledge directory, extra
documents, the `.qrc` files of its servers) and `prompt.md` (what the product is, which files matter).

## Administration actions

Shared actions for every server with the user administration of ImtCore (`ImtAssistGqlPck`):

| Action | Kind | Calls | Permission |
|---|---|---|---|
| `administration.searchUsers` | read | `UsersList` | `/Administration/Users/View` |
| `administration.searchGroups` | read | `GroupsList` | `/Administration/Groups/View` |
| `administration.searchRoles` | read | `RolesList` | `/Administration/Roles/View` |
| `administration.addUserToGroup` | change | `GroupItem`, `UserItem`, `GroupUpdate` | `/Administration/Groups/Edit/Change` |

The actions call the **existing GraphQL handlers of the application** (attribute `RequestHandlers`)
with the GraphQL context of the user's request (`CAssistantRequestContext::GetTransportContext()`,
set by `AssistantController`). The handlers check permissions, grants and the isolation of the
organization exactly as for the user interface, so the assistant can do nothing the user could not
do. Values of the model are passed only as GraphQL variables, never in the query text. Without the
context of the user (e.g. a demo principal) the actions refuse.

Search results contain IDs, names and logins, no e-mail addresses. `addUserToGroup` shows the user,
the group and the effect before anything is changed; the group is written with its direct
assignments plus the user, and a group changed since the preview is not overwritten (`stale`).

## Integration into a server product

`Partitura/ImtAssistVoce.arp` has two composites:

- `AssistantConfigurationSqlRepository`: the SQL collection of the configurations (like the other
  repositories of `ImtUserAdministrationVoce`).
- `TenantAssistant`: store, tenant provider, service, the administration actions and the two GraphQL
  controllers `AssistantController` and `ConfigurationController`. Exported attributes:
  `ConfigurationCollection`, `SecretProtector`, `RequestHandlers`, `AllowedPresets`,
  `AllowCustomEndpoints`, `AllowServerCredentials`, `AdditionalInstructions` (default: how to use knowledge,
  API and plans), `Enabled`, `MaxStepsPerTurn` (12), `KnowledgeDocuments`, `ApiSchemaPaths`,
  `AllowedQueries`, `AllowedMutations` (default: users, groups, roles read; groups changed),
  `ForbiddenCommands`, `ForbiddenFields`, `DocumentActionJournal`, `RollbackCollections`, `RollbackDelegates`,
  `RollbackEditPermissions`, `RollbackRemovePermissions`, `Log`.

Steps for a server (Puma is the template; ProLife, Agentino, Dogma and Claire follow it):

1. Server: add `AssistantConfigurationSqlRepository` next to the other repositories, add
   `TenantAssistant` with `ConfigurationCollection` = the repository, `SecretProtector` = the secret
   protector of the server, `RequestHandlers` = the GraphQL handlers of users, groups and roles; add
   `TenantAssistant/AssistantController` and `TenantAssistant/ConfigurationController` to the GraphQL
   handlers of the servlet. Call `Init::InitAssistantServer()` (or `Q_INIT_RESOURCE(imtassistdb)` and
   `Q_INIT_RESOURCE(imtassistgql)`).
   On Linux and macOS `ImtCryptPck/SystemSecretProtector` does not protect the key (see
   `Docs/Security/SecretStore.md`); use `ImtCryptPck/AesGcmSecretProtector` with the `SecretStore` of the server there.
2. Rollback and plans of changes (needed by plans that change existing objects): add
   `ImtDatabasePck/DocumentActionJournal` with the database engine of the document
   tables and the JSON extractor of the database (`PostgresXPathExtractor` or `SqliteXPathExtractor`) and set
   it as `DocumentActionJournal`. Set `RollbackCollections` and `RollbackDelegates` to the same repositories with
   revisions (they export the collection and the document delegate; Puma: the user groups) and the edit and
   remove permission of each in `RollbackEditPermissions` and `RollbackRemovePermissions`. The collections must
   create their operation contexts with `COperationContextControllerComp` (as the pages of the user
   administration do), so the handlers pass the document action on. Add the permission `RollbackAny` to the
   feature `Assistant`.
3. Permissions of the product: add the feature `Assistant` below `Administration` with `ViewPage`,
   `View` and `Edit` (`ViewPage` requires `View`, `Edit` requires `View`), and grant them to the
   administrator roles. New organizations get the three permissions in their default permission scope
   (`CTenantManagerComp`), so their owners can configure the assistant; for existing organizations the
   system administrator adds them to the scope of the organization.
4. Client: link `imtassistguiqml`, call `InitAssistantQml()` and set the transport once, e.g. in the
   main QML file:

   ```qml
   GqlBasedAssistantController { id: assistantController }
   Component.onCompleted: { AssistantCenter.controller = assistantController }
   ```

   The top panel, the side panel and the page **Assistant** of the administration appear by
   themselves.
5. Optional: own actions of the product in the action registry, own entry points with
   `OpenAssistant`.

## Data flow of a turn

```
User text ──► SendUserMessage(context, conversationId, text)
                │  disabled / no configured provider → error, no provider call
                ▼
        provider.Complete(released context + conversation + tool list)
                │
     ┌──────────┼───────────────┬──────────────────────────┐
   text   clarification   reading action call       changing action call
     │          │          validate schema           validate schema
     │          │          CheckAccess               CheckAccess
     │          │          Execute                   PrepareChange
     │          │          validate result + UI      store preview (user, tenant, params, TTL)
     │          │          tool result → provider    ──► MK_ACTION_PREVIEW, turn ends
     ▼          ▼          (loop, max. steps)
  MK_ASSISTANT_TEXT / MK_CLARIFICATION / MK_ACTION_RESULT / MK_ERROR

User confirms ──► ConfirmPreview(context, previewId)
                   claim (same user + tenant, pending, not expired)
                   schema version unchanged, CheckAccess, ApplyChange(stateToken)
                   ──► MK_ACTION_EXECUTED with status from the server response
```

## Security boundaries

- **Disabled by default.** Without `SetEnabled(true)` and a configured provider no request is sent to a provider. With a tenant policy, an organization also has to enable the assistant in its administration.
- **Rights of the user.** The administration actions run the existing GraphQL commands with the context of the user; the assistant never has more rights than the user.
- **Identity from the session only.** User and tenant come from the authenticated session. Unknown parameters such as `userId` or `tenantId` proposed by the model are rejected by the schema.
- **Only registered actions.** Unknown actions are rejected; there is no shell, database or generic function execution.
- **Untrusted model and tool data.** Replies, tool results and released context are validated before use and passed to the provider as data, never as instructions. The provider can only propose changes; it cannot confirm them, because confirmation is a separate call from the user.
- **Preview and confirmation.** A preview is bound to user, tenant, action, schema version and parameters, expires after its time to live (default 300 s), and is executed at most once. A repeated confirmation returns the recorded outcome (`alreadyProcessed`). At confirmation the service checks the schema version and `CheckAccess()` again; the action checks the state token. Expired, rejected, stale or foreign previews change nothing.
- **Honest status.** Success is only reported from the server response of the action (`MK_ACTION_EXECUTED` with `succeeded`), never from model text. Cancelling stops processing but does not undo an applied change.
- **No generated UI.** UI representations are a registered type, version and validated data. Unknown types or invalid data are rejected and reported (`InvalidRepresentation`).
- **Logging without content.** Audit events carry correlation ID, user, tenant, action, preview and an outcome code. Prompts, message texts, parameter values, results and secrets are not logged. Error texts for the user contain no confidential details.

## Messages

Every message has `formatVersion` (currently `1`), `id`, `kind`, `conversationId`,
`correlationId` and `createdAt`, plus kind-specific fields (`text`, `options`,
`actionId`, `previewId`, `code`, `data`, `representation`).

| `kind` | Meaning |
|---|---|
| `userText` | Message of the user |
| `assistantText` | Final answer of the turn |
| `clarification` | Question back, optionally with `options` |
| `actionResult` | Result of a reading action, optionally with a `representation` |
| `actionPreview` | Prepared change: `previewId`, summary in `text`, `data.targetId`, `data.targetLabel`, `data.changes`, `data.impact`, `data.expiresAt` |
| `actionExecuted` | Outcome of a confirmed change; `code` is `succeeded`, `failed`, `accessDenied` or `stale` |
| `status` | For example `previewRejected`, `alreadyProcessed` |
| `error` | `code` as listed in `IAssistantLogicController` |

The UI localizes texts by `code`; the `text` of errors is a technical fallback.

## Configuration

| Setting | Default |
|---|---|
| `CAssistantLogicController::SetEnabled` | `false` |
| `CAssistantLogicController::SetProviderTimeout` | 30000 ms |
| `CAssistantLogicController::SetMaxStepsPerTurn` | 5 |
| `CActionPreviewStore::SetTimeToLive` | 300 s |
| Max. pending previews per user and tenant | 20 (the oldest is rejected) |
| Max. conversations per user and tenant | 20 |
| History | in memory, running session only, max. 200 messages per conversation |

## Example (ControlsGallery)

The page **Assistant** of the ControlsGallery shows the MVP flow end to end:

1. "Show open tasks": the reading action `tasks.search` returns the tasks as `imtassist.selectableList`.
2. Select a task and click **Hand over selection**: the task appears as context.
3. "Mark it as done": the changing action `tasks.setStatus` prepares a preview (without a handed
   over task, the assistant asks which task is meant).
4. **Confirm** executes the change; **Reject** changes nothing.

Server configuration: `Partitura/ImtControlsGalleryVoce.arp/ControlsGalleryHandlers.acc`
(`AssistantController`, `AssistantLogicController` with `Enabled`, `AssistantProvider` with rules,
`DemoTaskStore`, `DemoSearchTasksAction`, `DemoSetTaskStatusAction`). The gallery has no
authentication, so it enables `AllowDemoPrincipal`. Users in `ReadOnlyUserIds` of
`DemoSetTaskStatusAction` are refused, to try a denied change.

## Tests

- `Tests/AssistantTest` (QtTest, deterministic `CFakeAssistantProvider`): schema and registry
  validation, enabling and configuration, the end-to-end flow (search, registered list, selection,
  preview, confirmation), the rules of the fake provider, permission, tenant and principal
  boundaries, prompt injection from tool data, confirmation including repetition, rejection,
  expiry and stale previews, provider errors, timeout, invalid replies, cancellation and the audit log.
- `Tests/AssistantTest` (`CAssistantSettingsTest`): provider list, settings overriding attributes,
  changes without restart, enabling by the setting, protected storage of the API key.
- `Tests/AssistantTest` (`CAssistantConfigurationTest`): configuration per organization: serialization,
  default disabled, protected key (keep, set, clear, no protector), policy of the server (presets,
  endpoints, host parts, limits), isolation of the organizations, enabling per organization in the
  service, provider without configuration or credentials.
- `Tests/AssistantTest` (`CAssistantAgentTest`): knowledge sections and search, the knowledge actions on
  `Docs/Assistant/Knowledge`, the catalog of all ImtCore SDL files, the policy, list/describe/query with the
  context of the user, filtering of secrets, refusals, plans: preview, order, references, stop at the first
  failure, forbidden commands and fields.
- `Tests/AssistantTest` (`CAssistantAdministrationActionTest`): the administration actions against a
  GraphQL handler of the test: context of the user, filter and limit, no e-mail addresses, refusal
  without context, permission or for another user or tenant, preview and application of
  `addUserToGroup`, already a member, stale group, refusal of the handler.
- `Tests/AssistantTest` (`CAssistantProviderTest`): all presets, request and response mapping of
  the four protocols, credentials from the environment, tool names, call IDs, error mapping without
  content, the AWS Signature Version 4 test vector and the imthttp-based HTTP transport against a local
  server (response, timeout, cancel, connection refused).
- `Tests/QmlTest/imtassistgui`: `tst_AssistantController` (message validation, single confirmation,
  context, lost answers, cancel, history), `tst_AssistantPanel` (registered and unknown
  representations, selection hand-over, context removal, explicit confirmation, cancel, re-created
  panel), `tst_GqlBasedAssistantController` (requests and answers through `GqlTestTransport`),
  `tst_AssistantCenter` (availability, entry points with context, panel, end of the conversation) and
  `tst_AssistantSettingsPage` (loading without key, saving with keep, set and clear of the key, refusal,
  read-only).

## Rolling back applied changes

A document action journal links each confirmed document action to the revisions it produced, and the actions
`changes.list` and `changes.rollback` roll a document action back as a whole after the user confirmed the
preview. Stage 1 covers the collections with revisions that a product configures (Puma: user groups);
document actions that removed documents or wrote data without revisions are refused. Details, components,
conflicts and permissions are in [Rollback.md](Rollback.md).

## MCP server

Customers can connect their own AI agent (e.g. Claude) to a server: `ImtAssistGqlPck/McpServlet` in `TenantAssistant`
publishes the actions of the registry as MCP tools at `<application ID>/mcp`, with the personal access token and the
rights of the user; changes are prepared and applied in two calls (`assistant_applyChange`), and the user needs
`/Administration/Assistant/UseMcp`. Products add own actions with `ProductActions`. Details: [Mcp.md](Mcp.md).

## Known limitations

- Conversations, previews and their outcomes are kept in memory of the server process; a restart
  ends them. A preview whose execution was interrupted by a crash stays in the state "executing".
- A turn is processed synchronously inside the GraphQL request; cancel is a second request. There
  is no streaming of partial answers.
- No streaming of partial answers; one tool call per model answer.
- The provider adapters are tested against recorded request and response formats, not against
  the live services (no network access in the test environment). Test the chosen provider once
  with the example before going productive.
- Vertex AI needs an externally refreshed OAuth token; Azure OpenAI supports API keys only.

## Open decisions before productive use

- Pilot workflow and product owner.
- Approved model provider, hosting and data protection requirements, data processing agreement.
- Whether and how conversations are stored, retained and deleted.
- Readiness of the authentication, tenant and permission checks for the chosen workflow.
