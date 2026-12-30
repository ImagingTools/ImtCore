# Рабочее пространство открытых документов: пользователь и организация

С ImtCore#1337 серверный document service хранит открытые документы не по пользователю, а по паре «пользователь в организации». Документ, открытый в одной организации, не виден, не читается и не меняется из другой организации того же пользователя.

Эта инструкция для продуктов, у которых есть свои серверные обработчики документов.

## Что изменилось

Ключ рабочего пространства, под которым `imtdoc::IDocumentService` хранит открытые документы, теперь даёт `imtservergql::GetDocumentWorkspaceId(gqlRequest)` (`imtservergql/imtservergql.h`):

| Сессия запроса | Ключ |
|---|---|
| выбрана организация | `<userId>/<tenantId>` |
| организация не выбрана (личное пространство) | `<userId>` |

В `<userId>` символы `%` и `/` экранируются как `%25` и `%2F`. Поэтому личное пространство пользователя с логином `alice/T` не совпадает с пространством `alice` в организации `T`. Не собирайте ключ сами: вызывайте функцию.

Ключ уже используют:
- `CCollectionDocumentServiceControllerComp`: OpenDocument, CreateNewDocument, SaveDocument, CloseDocument, Undo/Redo, имя документа, список открытых документов. Его защищённый `GetWorkspaceId(gqlRequest)` возвращает этот ключ.
- `CCollectionDocumentServicePublisherComp`: подписки OnDocumentChanged, OnDocumentManagerChanged и OnUndoRedoChanged.
- Обработчики представлений ImtCore: Tenant, User, Role, Group, ConnectedProduct, Product, Ticket и Conversation.

## Доступ к документам

`CCollectionDocumentServiceControllerComp` открывает и сохраняет документ, только если организация (или личное пространство) сессии имеет доступ к его элементу. Элемент ищется в коллекции `ObjectCollection`, поэтому ссылка обязательна: без неё открытие и сохранение существующих документов отклоняются, а в журнал пишется ошибка. В готовых композициях ImtCore ссылка выведена как `AccessCheckCollection`; `RoleCollectionDocumentService`, `UserGroupCollectionDocumentService`, `ConnectedProductCatalog` и `ConversationController` задают её сами. Тикеты принадлежат людям, а не организации: в `TicketController` проверка выключена атрибутом `IsOrganizationChecked`, а кто видит и меняет тикет, решает его обработчик (`TicketPermissions.h`). Выключайте её только при такой собственной проверке. Документ организации проверяется иначе: его открывает только сессия, которая в этой организации работает.

## Что сделать в продукте

Проверьте каждый серверный компонент продукта, который обращается к `imtdoc::IDocumentService` с ключом, взятым из GQL-запроса. Обычно это обработчики представлений, унаследованные от сгенерированных `C<Имя>CollectionDocumentServiceGqlHandlerCompBase`: `Get<Имя>Representation` и `Update<Имя>FromRepresentation`.

Ключ для `IDocumentService` берите только из `imtservergql::GetDocumentWorkspaceId(gqlRequest)`:

```cpp
#include <imtservergql/imtservergql.h>

const QByteArray workspaceId = imtservergql::GetDocumentWorkspaceId(gqlRequest);
m_documentServiceCompPtr->GetDocumentData(workspaceId, documentId, documentPtr);
```

Ключ нужен везде, где он передаётся в document service:
- `GetDocumentData` и `SetDocumentData`;
- `GetOpenedDocumentList` и `GetDocumentUndoManager`;
- `TaskParams::workspaceId` для `BeginDocumentTask`;
- `imtdoc::GetDocumentObjectId`.

Не используйте для этого `GetUserId(gqlRequest)` у `CPermissibleGqlRequestHandlerComp`, от которого наследуются сгенерированные обработчики. Он возвращает id пользователя без организации. Так и должно остаться: на нём держатся проверки прав и другие места, где нужен именно пользователь.

Обратное тоже верно. Где нужен сам пользователь (автор, проверка прав, журнал аудита), берите его из контекста (`gqlRequest.GetRequestContext()->GetUserInfo()`), а не из ключа пространства.

### События document service

`imtdoc::CEventBase::GetWorkspaceId()` у событий Created, Opened, Saved и Closed несёт ключ пространства, в котором произошло событие. Используйте его как ключ, например `GetDocumentData(eventPtr->GetWorkspaceId(), …)` в обработчике сохранения. Не принимайте его за id пользователя: внутри организации это `<userId>/<tenantId>`.

### Переименования в API imtdoc

Вместе с этим изменением API document service называет ключ так, как он есть, — пространством, а не пользователем:

| Было | Стало |
|---|---|
| `imtdoc::CEventBase::GetUserId()` | `GetWorkspaceId()` |
| `IDocumentService::TaskParams::userId` | `workspaceId` |
| `IDocumentService::DocumentNotification::userId` | `workspaceId` |
| `IDocumentService::OS_INVALID_USER_ID` | `OS_INVALID_WORKSPACE_ID` |
| `CCollectionDocumentServiceControllerComp::GetUserId(gqlRequest)` | `GetWorkspaceId(gqlRequest)` |
| `CCollectionDocumentServicePublisherComp::GetSubscriberUserId(gqlRequest)` | `GetSubscriberWorkspaceId(gqlRequest)` |

Параметры методов `IDocumentService` (`GetDocumentData`, `SetDocumentData`, `GetOpenedDocumentList` и т.д.) тоже называются `workspaceId`. Сигнатуры не изменились, вызовы с позиционными аргументами переписывать не нужно.

Не переименованы статус `InvalidUserId` в SDL `CollectionDocumentService` и сообщение «Invalid user-ID» в ответе: это контракт с клиентами.

Файл состояния document service получил версию формата 2 с ключами `Workspaces` и `WorkspaceId`. Файл старого формата не восстанавливается: в нём лежат логины, а не ключи пространств. После обновления открытые документы закрываются один раз, см. [DocumentServiceStatePersistence.md](DocumentServiceStatePersistence.md).

В подклассе `CCollectionDocumentServiceControllerComp` вызывайте `GetWorkspaceId(gqlRequest)`. Оставшийся вызов `GetUserId(gqlRequest)` соберётся без ошибки, но уйдёт в `CPermissibleGqlRequestHandlerComp` и вернёт id пользователя без организации.

### Как найти места для правки

```
grep -rn "GetUserId(gqlRequest)" --include=*.cpp Include
grep -rln "IDocumentService" --include=*.cpp Include
```

Каждый найденный вызов, значение которого попадает в document service, замените на `imtservergql::GetDocumentWorkspaceId(gqlRequest)`.

## Что будет, если не исправить

Утечки между организациями не будет, но редакторы коллекции перестанут работать внутри организации. Документ открывается под ключом `<userId>/<tenantId>`, а обработчик продукта ищет его под `<userId>`:
- `Get<Имя>Representation` отвечает «Document not found», редактор не открывается;
- `Update<Имя>FromRepresentation` отвечает `InvalidDocumentId`, изменения не применяются.

В личном пространстве (без организации) ключи совпадают, и ошибка не видна. Проверяйте с выбранной организацией.

## Клиенты и тесты

- GUI ImtCore при смене организации закрывает открытые редакторы и открывает документы заново уже в новой организации. Свой клиент, если держит открытые документы, должен делать так же.
- API- и WS-тесты не могут продолжать работать с `documentId`, полученным до `SelectTenant`. Откройте документ заново после переключения. Документ, открытый в другой организации, отвечает «Document not found» на чтение, `InvalidDocumentId` на изменение и «Invalid document ID» на сохранение.
- Файл состояния document service (`StateFilePath`), сохранённый до этой версии, однократно отклоняется: открытые документы не восстанавливаются, а их сохранённые данные, включая несохранённые изменения, удаляются. **Перед обновлением сохраните все изменения.** После обновления откройте документы заново в нужном пространстве.

## Проверка

1. Войдите пользователем, состоящим в организации, и выполните `SelectTenant`.
2. Выполните `OpenDocument` для элемента коллекции продукта.
3. `Get<Имя>Representation` с полученным `documentId` должен вернуть данные.
4. После `SelectTenant` в другую организацию тот же `documentId` должен отвечать «Document not found».

## Состояние продуктов

| Продукт | Свои обработчики документов | Изменение |
|---|---|---|
| ProLife | Device, HardwareComponent, HardwareConfiguration | ProLife#193 |
| Claire | InstalledProduct | Claire#2 |
| Puma | нет, используются компоненты ImtCore | тесты: Puma#149 |
| Agentino, Lisa | нет | не нужно |
