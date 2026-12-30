# Системные документы — модель и план

Статус: реализовано, 2026-12-21. Ветка `feature/system-documents` (от `main`). Отличия реализации от плана и известные ограничения — в разделе 13.

## 1. Задача

Системный документ создаёт, редактирует и удаляет только суперпользователь (su). Все остальные — пользователи любых организаций и личных пространств — видят его в списках коллекции и читают, но не меняют, не удаляют, не расшаривают и не переносят.

Ограничение: **без новых таблиц и без изменения схемы БД**.

Решения:

1. Удалённые системные документы не-su не видят, в том числе в режиме «Удалённые».
2. Создание одним запросом не нужно: su создаёт обычный документ и переносит его в «Систему».
3. Историю ревизий системного документа не-su просматривает (`DAL_VIEW`), восстановить ревизию не может.
4. Ссылки на системный документ из документов организаций разрешаются у всех.

## 2. Опорные факты

| Что | Где | Значение для плана |
|---|---|---|
| Владение документом — одна строка привязки `TenantEntityBindings(TenantId, TenantType, EntityType, EntityId, CreatedAt, CreatedByUserId)`, `TenantType INTEGER` | `imtauthdb/Resources/SQL/*/CreateTenantEntityBindingsTable.sql` | системный документ — привязка к особому пространству, схема не меняется |
| Виды пространств `TT_ORGANIZATION = 0`, `TT_USER = 1` | `Include/imtbase/TenantType.h` | + `TT_SYSTEM = 2` |
| Фильтр списка и проверок, состояние документа (`State`) в том же `WHERE` | `CSqlDatabaseDocumentDelegateCompBase::CreateTenantFilterQuery`, `CreateFilterConditions` | + условие «системный» с уровнем доступа и состоянием |
| Фильтр пространства строит сервер из запроса | `imtauthgql::CreateTenantFilterParam(gqlRequest)` | там же задаётся уровень доступа к системным документам (su / не-su) |
| Все проверки чтения/записи/удаления коллекции идут через `CheckObjectAccess` → `AreObjectsInSharingScope(SS_ACCESSIBLE, level)` | `CObjectCollectionControllerCompBase.cpp`, `CCollectionDocumentServiceControllerComp.cpp` | запрет изменений даёт сам фильтр, новых проверок в обработчиках нет |
| su вне организации обходит проверки | `IsAccessCheckBypassed`, `DocumentSharing.cpp:192` | без изменений |
| **Ревизии не проверяют пространство документа**: список, экспорт и восстановление ревизии — только права команды и `CheckObjectChange` | `CDocumentRevisionControllerComp` | нужна проверка доступа (этап 4); сейчас это дыра и для обычных документов чужих организаций |
| Перенос документов между пространствами, su — без ограничений, расшарки снимаются | `OnTransferDocuments`, `CDocumentTenantTransferComp` | «Сделать системным» и «Снять отметку» — это перенос |
| Владельцы документов читаются одним запросом на набор id | `CDocumentTenantTransferComp::GetDocumentOwners` | признак `isSystem` для страницы списка без нового интерфейса |
| Поле `sharingAccess` элемента списка, редактор открывает `View` только для чтения | `SetupSharingInfo`, `DocumentCollectionViewDelegate.qml:146` | системный документ для не-su — `View` |
| Команды коллекции по `sharingAccess` | `CollectionViewCommandsDelegateBase.qml::updateStateBaseCommands` | `View` уже выключает «Удалить», «Поделиться», «Перенести» |
| Клиент знает, что пользователь — su | `AuthorizationController.userTokenProvider.isSuperuser` | цель «Системные документы» в диалоге переноса |

## 3. Модель

- Новое значение `imtbase::TT_SYSTEM = 2` — системное пространство. Одно на сервер.
- Зарезервированный id пространства — константа не в формате UUID в `TenantType.h`:
  `inline constexpr QLatin1StringView s_systemTenantId("#System");`
  Пустой id не годится: пустая привязка уже значит «без пространства».
- Системный документ = одна строка `TenantEntityBindings(TenantId = '#System', TenantType = 2, ...)`. Уникальный ключ `(TenantId, EntityType, EntityId)` подходит без изменений.
- Ни одна сессия не работает в системном пространстве (`GetDataTenantId` его не возвращает), поэтому у системного документа нет владельца среди пользователей: `GetOwnObjectIds` его не возвращает, расшаривание и перенос не-su недоступны без новых проверок.
- `TenantTypeToString` / `TenantTypeFromString` знают имя `"System"`.

## 4. Фильтр

### 4.1 Уровень доступа к системным документам

`ITenantFilterParam` / `CTenantFilterParam` получают свойство `SystemDocumentsAccessLevel` (`GetSystemDocumentsAccessLevel` / `SetSystemDocumentsAccessLevel`, сериализуется):

| Кто | Значение |
|---|---|
| по умолчанию, все не-su | `DAL_VIEW` |
| su без границы прав (`!HasPermissionBoundary`), в организации и вне её | `DAL_OWNER` |

Ставит его только сервер — `imtauthgql::CreateTenantFilterParam(gqlRequest)`. Проверить, что фильтр пространства из параметров выборки клиента (`selectionParams`) не принимается как есть, а всегда заменяется серверным: иначе клиент сам выставит себе `DAL_OWNER`.

Так su внутри организации получает права на системные документы через тот же фильтр — без отдельной ветки в `CheckObjectAccess` и без чтения владельцев на каждую проверку.

### 4.2 Условие (`CreateTenantFilterQuery`)

```sql
EXISTS (SELECT 1 FROM "TenantEntityBindings" tenantBindings
        WHERE tenantBindings."EntityType" = '<table>' AND tenantBindings."EntityId" = <id>
          AND tenantBindings."TenantType" = 2)
-- для не-su (SystemDocumentsAccessLevel < DAL_EDIT) ещё:
  AND root."State" = 'Active'
```

Использует существующий индекс `(EntityType, EntityId)`. Условие `State` прячет удалённые системные документы от не-su во всех режимах, включая «Удалённые» (решение 1).

| Область / режим | Системные документы |
|---|---|
| `SS_ALL`, `SS_ACCESSIBLE` при `MinimumAccessLevel` ≤ `SystemDocumentsAccessLevel` | добавляются через `OR` |
| `SS_ALL`, `SS_ACCESSIBLE` при большем уровне (не-su: `DAL_EDIT`, `DAL_OWNER`) | не добавляются |
| `SS_OWN`, `SS_INCOMING`, `SS_OUTGOING`, `TFM_EXCLUDE` | не добавляются |
| Организация и личное пространство пользователя (`TT_USER` с id) | одинаково, по строкам выше |
| su вне организации (все личные пространства, `CreatePersonalSpacesFilterQuery`) | уже попадают во всех состояниях: условие «нет привязки к организации» |
| Пустой тенант не `TT_USER` (ранний возврат `ownFilterQuery`) | добавить `OR` при `useTenantBindings` |
| Коллекции с `UseTenantEntityBindings = false` | системных документов нет (см. 10) |

Старое правило `SS_ACCESSIBLE` «нет чужой привязки» системные документы не захватывает: у них есть непустая чужая привязка. Поэтому изменения для не-su закрыты одним фильтром.

Условие добавляется всегда, без флага делегата: пока системных привязок нет, результат не меняется.

## 5. Проверки доступа коллекции

- Не-su: `CheckObjectAccess` с `DAL_EDIT` / `DAL_OWNER` отклоняет системный документ, потому что фильтр его не выбирает. Это покрывает сохранение, удаление (`RemoveElements`, `RemoveElementSet` — фильтр с `DAL_OWNER`), восстановление удалённых, переименование, описание, импорт поверх и все пути `CCollectionDocumentServiceControllerComp`. Перед реализацией пройти все вызовы `CheckObjectAccess` с `DAL_EDIT`/`DAL_OWNER` и убедиться, что пути записи без него нет (`UpdateCollection`, `Duplicate`, `SetObjectData…`).
- Удалённый системный документ не-su не выбирается даже на `DAL_VIEW` — для него он «не существует».
- su вне организации: обход проверок как сейчас.
- su внутри организации или личного пространства без границы прав: `DAL_OWNER` к системным документам через фильтр (4.1).
- Personal access token и запросы с границей прав — как не-su.
- `Duplicate` системного документа любым пользователем создаёт обычную копию в его пространстве — разрешено (копия не системная).

## 6. Ревизии (решение 3)

`CDocumentRevisionControllerComp` сейчас не проверяет пространство документа. Добавить проверку через `AreObjectsInSharingScope` с серверным фильтром пространства (как `CheckObjectAccessInScope`, функции в `DocumentSharing.h`), обход — `IsAccessCheckBypassed`:

| Запрос | Уровень |
|---|---|
| `GetRevisionInfoList`, `ExportRevision` | `DAL_VIEW` |
| `RestoreRevision`, `BackupRevision` | `DAL_EDIT` |
| `DeleteRevision` | `DAL_OWNER` (плюс существующая проверка `IsAdmin`) |

Для документа, которого нет в фильтре, ответ — «документ не существует», как в коллекции. Это закрывает и дыру для обычных документов чужих организаций — отдельный коммит до системных документов.

## 7. Как документ становится системным и перестаёт им быть

Через существующий `TransferDocuments`, без новой мутации (решение 2: «создать → перенести»).

- **Сделать системным**: `targetTenantType = "System"`. Разрешено только su без границы прав. Для этой цели обработчик не спрашивает `ISpaceAccessProvider` и права `InsertNewObject`, а `targetTenantId` заменяет на `s_systemTenantId` (клиент присылает любой непустой id).
- **Снять отметку**: su переносит системный документ в организацию или личное пространство. Уже работает через `mayBypassPermissions` (документы любого пространства).
- Расшарки документа снимаются существующим кодом переноса (`SelectSharesByOwner` + `RemoveShares`) — у системного документа их не остаётся.
- Документ без привязки su тоже может сделать системным: ветка `GetUnboundDocuments` → `BindDocuments` уже есть, передаётся `TT_SYSTEM`.
- `CAuthorizationControllerComp::OnGetSpaceAccess` отвечает отказом для `TT_SYSTEM`: в системное пространство нельзя войти и нельзя спросить доступ к нему удалённо.
- `GetDocumentOwners` сейчас превращает любое значение, кроме `TT_USER`, в `TT_ORGANIZATION` (`CDocumentTenantTransferComp.cpp:71`) — читать `TT_SYSTEM` явно.

## 8. Список и `DocumentAccess`

- Элементы списка получают поле `isSystem`.
- `sharingAccess` системного документа: `Owner` для su без границы прав (вне и внутри организации), `View` для остальных; `sharingOwner` — «Система» (переводимая строка).
- Системность читается **одним** запросом на страницу: `GetDocumentOwners(ids страницы)`, а не по документу. Элементы страницы собираются, затем дополняются полями.
- Поле выставляется, только если у контроллера есть `DocumentTenantTransfer` (`m_documentTenantTransferCompPtr`) — тот же компонент, что читает владельцев для переноса. Без менеджера расшарок `sharingAccess` для системного документа всё равно выставляется.
- `GetDocumentAccess` (`DocumentAccess`): `accessLevel` — `View` / `Owner` по тому же правилу, `ownerTenantName` — «Система», новое поле `isSystem: Boolean`.
- SDL (`Sdl/imtbase/1.0/ImtCollection.sdl`): `DocumentAccess.isSystem`, комментарий `TransferDocumentsInput.targetTenantType` — `Organization, User or System`.
- Ссылки (решение 4): документ по ссылке читается через фильтр пространства, а системный документ в нём есть у всех — разрешается без изменений. Удалённый системный документ по ссылке не-su показывается как «Недоступен», как и любой удалённый.

## 9. Клиент

- `CollectionViewCommandsDelegateBase.qml`: «Удалить», «Поделиться», «Перенести» уже выключены для `View` (`receivedSelectionCount`). Комментарий функции обновить: считает и системные документы.
- Редактор открывает `View` только для чтения — уже работает. Диалог ревизий для `View` — кнопка «Восстановить» выключена (проверить, где она включается; сервер отклонит в любом случае).
- `TransferDocumentsDialog.qml::readTargets`: для su (`userTokenProvider.isSuperuser`) в начало списка цель `{"id": "System", "name": qsTr("System documents"), "tenantType": "System"}`, иконка — отдельная.
- `RemoteCollectionView.qml`: запрашивать `isSystem`, если коллекция даёт команду `Transfer`; признак в таблице — иконка или текст «Система» в колонке владельца (по образцу полученных документов).
- Переводы: `System documents`, `System` — в `.ts` модулей `imtguigql` и `imtservergql`.

## 10. Подключение

- Сервер: ничего нового в композиции не нужно, если у коллекции уже есть `DocumentTenantTransfer` и включены привязки (`UseTenantEntityBindings = true`). Системные документы доступны там, где доступен перенос.
- Коллекции без привязок (Users, роли, группы и т.д.) системных документов не имеют: перенос там не подключён.
- `.acc` / `.accl` не меняются. Если в ControlsGallery понадобится демонстрация — отдельным шагом с проверкой раскладки по правилам `AGENTS.md`.

## 11. Аудит `TenantType`

Все места, которые читают `TenantType` из привязок или сравнивают его, проверить на `TT_SYSTEM`, чтобы системное пространство нигде не стало «организацией с id `#System`»:

| Файл | Что проверить |
|---|---|
| `imtauthdb/CDocumentTenantTransferComp.cpp` | `GetDocumentOwners` (строка 71), `TransferDocuments`, `BindDocuments` |
| `imtauth/CTenantEntityBindingManagerComp.cpp` | фильтр `TT_ORGANIZATION` (строка 210) — системные не должны попадать в выборки организаций |
| `imtauthdb/CTenantEntityBindingDbDelegateComp.cpp` | чтение типа |
| `imtauth/CTenantFilterParam.cpp` | сериализация типа и нового `SystemDocumentsAccessLevel` |
| `imtcol/CCollectionImportParam.cpp` | импорт в системное пространство — запретить (`TT_SYSTEM` при чтении → ошибка) |
| `imtdb/CSqlDatabaseDocumentDelegateCompBase.cpp` | `CreatePersonalSpacesFilterQuery`, `CreateTenantBindingInsertQueryOfType` |
| `imtservergql/CObjectCollectionChangeNotifierComp.cpp` | `dataSpace` с типом `System`: изменение системного документа должно доходить до подписчиков всех пространств |
| `imtauthgql/CAuthorizationControllerComp.cpp`, `CRemoteAuthorizationControllerComp.cpp` | `GetSpaceAccess` для `System` — отказ |
| удаление организации / пользователя | чистка привязок по `TenantId` не трогает `#System` |
| продукты (ProLife, Puma и др.) | `grep TT_ORGANIZATION\|TT_USER\|TenantType` — тот же аудит, отдельной задачей в каждом репозитории |

## 12. Этапы (коммиты)

1. **Модель.** `TT_SYSTEM`, `s_systemTenantId`, `TenantTypeToString` / `TenantTypeFromString`; `GetDocumentOwners` читает `TT_SYSTEM`; отказ `GetSpaceAccess` для `System`; аудит из раздела 11 в ImtCore. Тесты: `TenantType` туда-обратно, `GetDocumentOwners` с системной привязкой.
2. **Фильтр.** `SystemDocumentsAccessLevel` в `ITenantFilterParam` / `CTenantFilterParam` и в `CreateTenantFilterQuery` по разделу 4; значение для su в `CreateTenantFilterParam`. Тесты в `Tests/DocumentShareSqlTest` (или `TenantIsolationTest`):
   - системный документ выбирается в `All`/`Accessible` на `DAL_VIEW` организацией и личным пространством;
   - не выбирается на `DAL_EDIT`/`DAL_OWNER`, в `Own`/`Incoming`/`Outgoing`/`TFM_EXCLUDE`;
   - удалённый системный документ не выбирается для не-su ни в каком режиме;
   - с `SystemDocumentsAccessLevel = DAL_OWNER` выбирается на всех уровнях и во всех состояниях;
   - su вне организации видит его.
3. **Проверки и список.** `isSystem` и `sharingAccess` в списке одним запросом на страницу; `DocumentAccess.isSystem`; SDL. Тесты в `Include/imtservergql/Test` (по образцу `CCollectionListAccessFilterTest`):
   - не-su: сохранение, удаление, `RemoveElementSet`, восстановление удалённого, расшаривание, перенос отклонены; чтение и список — да;
   - su в организации и вне её — всё разрешено;
   - su с personal access token — как не-su.
4. **Ревизии.** Проверка пространства в `CDocumentRevisionControllerComp` по разделу 6 — отдельным коммитом, до системных документов (закрывает и дыру для обычных документов). Тесты: чужая организация не читает и не восстанавливает ревизии; не-su читает историю системного документа и не восстанавливает ревизию; su — всё.
5. **Перенос.** `targetTenantType = "System"` только для su; снятие отметки; расшарки снимаются. Тесты: не-su не может перенести в «Систему» и из неё; su — может, включая документ без привязки.
6. **Клиент.** Цель «Системные документы» в `TransferDocumentsDialog`, признак в таблице, кнопка восстановления ревизии для `View`, переводы.
7. **Документация.** Этот файл → статус «реализовано», ссылка из `DocumentTransfer.ru.md`. Проход по `Docs/Development/ServerChangeChecklist.md` до кода и перед ревью.

Сборка и тесты — после каждого этапа: сначала тесты затронутого модуля, полный набор — в конце.


## 13. Реализация

Коммиты этапов 1–6 в ветке `feature/system-documents`; этот раздел — этап 7.

Отличия от плана:

- **Ревизии** (этап 4): проверка пространства включается атрибутом `TenantFilterEnabled` контроллера ревизий (экспорт в `DocumentRevisionController.acc`), по умолчанию выключена, чтобы не менять поведение существующих серверов. Системные документы проверяются и без него: коллекция спрашивается, входит ли документ в системное пространство (`SelectSystemDocuments` в `DocumentSharing.h`), и если это не удалось прочитать, запрос отклоняется. Расшарки учитываются через `DocumentShareManagers` (по порядку `CollectionIds`). Серверам продуктов включить атрибут там, где коллекции работают с фильтром пространства. `BackupRevision` и `ExportRevision` — заглушки и не проверяются.
- **Список** (этап 3): коллекция с переносом (`DocumentTenantTransfer`) берёт область видимости из заголовка `sharingScope`, как коллекция с расшариванием; без заголовка — `All`. Раньше такая коллекция без менеджера расшарок выбирала `Own`.
- **Перенос** (этап 5): проверки пространств перенесены в `CheckTransferSpaces`; цель `System` обходит её целиком.
- **Клиент** (этап 6): системный документ у не-su имеет `sharingAccess = View`: команды «Удалить», «Поделиться», «Перенести», «Переименовать» (также по F2) и «Установить описание» выключены, документ открывается только для чтения, в диалоге ревизий нет кнопок восстановления и удаления.
- **Пометка**: ячейка тегов (`TableCellTagsDelegate`, её `CollectionView` ставит в колонку тегов или в первую текстовую колонку) рисует перед текстом значок `Icons/System`, если у строки `isSystem`; подсказка по наведению — «Системный документ» для su и «Системный документ: изменять его может только суперпользователь» для остальных. Экран со своей ячейкой в этой колонке или с `showItemTags: false` значка не показывает. Редактор системного документа, открытого только для чтения, показывает свой баннер: «Это системный документ. Изменять его может только суперпользователь» (`setObjectReadOnly(objectId, readOnly, isSystem)` в `DocumentServiceBase` и `DocumentService`).
- **Удаление и восстановление**: удаление снимает привязки документа к пространствам, кроме системной, поэтому восстановленный системный документ остаётся системным. su восстанавливает его по id и внутри организации (`RestoreObjects`). Если пространства документов не прочитаны, восстановление отклоняется.
- **Удаление набором** (`RemoveElementSet`): системные документы пропускаются, также для su; их удаляют только по id. Набор из одних системных документов отклоняется с сообщением.
- **Уведомления**: перенос в системные документы и из них (`IDocumentTenantTransfer::CN_SYSTEM_DOCUMENTS`), а также удаление системного документа обновляют списки всех пространств, а не только пространства сессии. Обновление не называет документов.
- **Поля выбора** (`CFilterableSelectControllerComp`): предлагают документы своего пространства и системные; полученные по расшаркам не предлагаются.
- **Диалог переноса**: если среди выбранных есть системный документ, целью может быть и текущее пространство (`hasSystemDocuments`).
- **Ошибка чтения владельцев**: список отдаёт все документы страницы с `sharingAccess = View` и пишет ошибку в журнал; `GetDocumentAccess` отвечает ошибкой.
- **Переход по пути**: признак `isSystem`, который поставил список, сохраняется, если параметры перехода его не содержат, — баннер остаётся баннером системного документа.

Известные ограничения:

- Уведомления об изменениях в режиме «по пространству данных» (`CObjectCollectionChangeNotifierComp`) берут пространство сессии: изменение системного документа su вне организации доходит до подписчиков с фильтром пространства, но не до подписчиков, ограниченных одним пространством данных.
- Переход без параметра `readOnly` (история, внешняя ссылка) открывает системный документ как изменяемый; сохранение отклоняет сервер.
- Документ без привязки по-прежнему изменяем через правило «нет чужой привязки» в `SS_ACCESSIBLE` на любом уровне доступа; системных документов это не касается.
- Тесты на PostgreSQL пропускаются без `TEST_PG_HOST`; SQL фильтра проверен на SQLite.
- Аудит `TenantType` в продуктах (ProLife, Puma и др.) — отдельная задача в каждом репозитории.

Тесты:

- `Tests/DocumentShareSqlTest` — `testSystemDocuments_*`, `testTransfer_ReadsTheSpaceOfTheSystemDocuments`, `testTransfer_TellsTheChangeOfTheSystemDocuments`.
- `Include/imtservergql/Test` — `CSystemDocumentListTest`, `CDocumentRevisionAccessTest`, `CSystemDocumentTransferTest`, `CSystemDocumentRemovalTest`, `CWebSocketCredentialsTest::SystemDocumentChangeRefreshesEveryTenant`.
- `Tests/QmlTest/imtguigql/tst_TransferDocumentsDialog.qml` — `test_superuserGetsTheSystemTarget`, `test_systemDocumentsGetTheCurrentSpaceAsTarget`.
- `Tests/QmlTest/imtdocgui/tst_DocumentRevisionDialog.qml` — кнопки диалога ревизий; `tst_MultiDocumentCollectionView.qml`, `tst_SingleDocumentCollectionView.qml` — `test_navigationKeepsTheMarkOfASystemDocument`.
- `Tests/QmlTest/imtcolgui/tst_TableCellTagsDelegate.qml`, `Tests/QmlTest/imtdocgui/tst_DocumentServiceBase.qml` — значок и баннер системного документа.
