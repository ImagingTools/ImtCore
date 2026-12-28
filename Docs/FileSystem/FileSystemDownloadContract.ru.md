# Контракт файловой системы (только чтение)

Сверено с кодом ImtCore 2026-12-09. Примеры cURL проверены на работающем сервере, у которого источник — хранилище
файлов.

Контракт даёт клиенту файловое хранилище для чтения: список папки, ссылку для скачивания файла и подписку на изменения
папки. Что стоит за путями, клиент не знает: диск сервера, другой сервер с тем же контрактом или хранилище файлов
продукта. Запись — отдельный контракт: [FileSystemUploadContract.ru.md](FileSystemUploadContract.ru.md).

Диалог выбора папок в QML и настройки локального источника описаны в [FileSystemBrowser.md](FileSystemBrowser.md).
В части контракта тот документ отстаёт от кода. Где описания расходятся, верен этот документ.

## Содержание

- [1. Состав](#1-состав)
- [2. Пути](#2-пути)
- [3. Транспорт](#3-транспорт)
  - [3.1 Запросы: GraphQL по HTTP](#31-запросы-graphql-по-http)
  - [3.2 Подписка: WebSocket](#32-подписка-websocket)
  - [3.3 Права](#33-права)
- [4. Операции](#4-операции)
  - [4.1 `GetFileSystemEntries`: список папки](#41-getfilesystementries-список-папки)
  - [4.2 `GetDownloadLink`: ссылка на файл](#42-getdownloadlink-ссылка-на-файл)
  - [4.3 `OnFileSystemChanged`: изменения папки](#43-onfilesystemchanged-изменения-папки)
- [5. Интерфейс C++](#5-интерфейс-c)
  - [5.1 `IFileSystemStructureProvider`](#51-ifilesystemstructureprovider)
  - [5.2 `IFileDownloadLinkProvider`](#52-ifiledownloadlinkprovider)
  - [5.3 `IFileSystemChangeNotifier` и `IFileSystemChangeListener`](#53-ifilesystemchangenotifier-и-ifilesystemchangelistener)
  - [5.4 Клиентские компоненты](#54-клиентские-компоненты)
- [6. Настройка сервера](#6-настройка-сервера)
- [7. Примеры](#7-примеры)
  - [7.1 Вход](#71-вход)
  - [7.2 Корень](#72-корень)
  - [7.3 Папка](#73-папка)
  - [7.4 Страница, сортировка, фильтры, размеры папок](#74-страница-сортировка-фильтры-размеры-папок)
  - [7.5 Ошибка](#75-ошибка)
  - [7.6 Ссылка и скачивание](#76-ссылка-и-скачивание)
  - [7.7 Подписка](#77-подписка)
- [8. Ограничения](#8-ограничения)

## 1. Состав

| Часть | Где | Назначение |
|---|---|---|
| Схема GraphQL | [FileSystem.sdl](../../Sdl/imtbase/1.0/FileSystem.sdl) | `GetFileSystemEntries`, `GetDownloadLink`, подписка `OnFileSystemChanged` |
| Список папки | [`imtfile::IFileSystemStructureProvider`](../../Include/imtfile/IFileSystemStructureProvider.h) | `GetEntries` и `Stat`; его реализует любой источник |
| Ссылки | [`imtfile::IFileDownloadLinkProvider`](../../Include/imtfile/IFileDownloadLinkProvider.h) | Необязательный: ссылки умеет давать не каждый источник |
| Изменения | [`imtfile::IFileSystemChangeNotifier`](../../Include/imtfile/IFileSystemChangeNotifier.h) | Необязательный: наблюдение за папками |
| Правила запроса | [`imtfile::CFileSystemQueryTools`](../../Include/imtfile/CFileSystemQueryTools.h) | Фильтры, сортировка и страницы, одни для всех источников |
| Локальный источник | [`imtfile::CFileSystemStructureProviderComp`](../../Include/imtfile/CFileSystemStructureProviderComp.h) | Диск сервера |
| Удалённый источник | [`imtclientgql::CRemoteFileSystemStructureProviderComp`](../../Include/imtclientgql/CRemoteFileSystemStructureProviderComp.h), [`imtclientgql::CRemoteFileSystemChangeNotifierComp`](../../Include/imtclientgql/CRemoteFileSystemChangeNotifierComp.h) | Другой сервер с этим контрактом: список, `Stat`, ссылки, изменения |
| Сервер | [`imtservergql::CFileSystemControllerComp`](../../Include/imtservergql/CFileSystemControllerComp.h), [`imtservergql::CFileSystemPublisherComp`](../../Include/imtservergql/CFileSystemPublisherComp.h) | Обработчик запросов и публикатор подписки |
| Скачивание | [`imtrest::CFileDownloader`](../../Include/imtrest/CFileDownloader.h) | Скачивание по ссылкам с продолжением после обрыва и проверкой |
| QML | `ServerPathPicker`, `FileSystemBrowserDialog` в `Qml/imtguigql` | Выбор папки или файла |

Как части связаны. Подписи у стрелок от компонентов — атрибуты-ссылки в композиции, числа — обязательная ссылка
(`1`) или необязательная (`0..1`):

```mermaid
classDiagram
    class CHttpGraphQLServletComp
    class CWebSocketServletComp
    class CFileSystemControllerComp
    class CFileSystemPublisherComp
    class CFileDownloader
    class IFileSystemStructureProvider {
        <<interface>>
        +GetEntries(query, listing, error) bool
        +Stat(path, entry, error) bool
    }
    class IFileDownloadLinkProvider {
        <<interface>>
        +GetDownloadLink(path, link, error) bool
    }
    class IFileSystemChangeNotifier {
        <<interface>>
        +AddWatch(path, listener, watchId, error) bool
        +RemoveWatch(watchId)
    }
    class IFileSystemChangeListener {
        <<interface>>
        +OnFileSystemChanged(watchId, path)
    }
    class CFileSystemStructureProviderComp
    class CRemoteFileSystemStructureProviderComp
    class CRemoteFileSystemChangeNotifierComp
    class ProductSource["Источник продукта"]

    note for CHttpGraphQLServletComp "HTTP POST: GetFileSystemEntries, GetDownloadLink"
    note for CWebSocketServletComp "WebSocket: OnFileSystemChanged"

    CHttpGraphQLServletComp --> CFileSystemControllerComp : GqlRequestHandler
    CWebSocketServletComp --> CFileSystemPublisherComp : GqlSubscriberControllers
    CFileSystemControllerComp --> "1" IFileSystemStructureProvider : FileSystemProvider
    CFileSystemControllerComp --> "0..1" IFileDownloadLinkProvider : DownloadLinkProvider
    CFileSystemPublisherComp --> "1" IFileSystemChangeNotifier : ChangeNotifier
    CFileSystemPublisherComp ..|> IFileSystemChangeListener
    CFileDownloader ..> IFileDownloadLinkProvider : ссылки

    IFileSystemStructureProvider <|.. CFileSystemStructureProviderComp
    IFileSystemStructureProvider <|.. CRemoteFileSystemStructureProviderComp
    IFileDownloadLinkProvider <|.. CRemoteFileSystemStructureProviderComp
    IFileSystemChangeNotifier <|.. CRemoteFileSystemChangeNotifierComp
    IFileSystemStructureProvider <|.. ProductSource
    IFileDownloadLinkProvider <|.. ProductSource
    IFileSystemChangeNotifier <|.. ProductSource
```

- Локальный источник реализует только список папки: ссылок на скачивание и изменений у него нет.
- Удалённые компоненты реализуют все три интерфейса, но двумя классами.
- Источник продукта реализует те интерфейсы, которые умеет.
- Сам файл клиент скачивает в обход этих компонентов: обычным `GET` на адрес из ссылки. Последовательность показана
  в разделе 4.2.

## 2. Пути

- Путь — строка в форме источника. Клиент берёт пути из ответов: `path` элемента, `path` и `parentPath` списка. Путь
  известного объекта можно написать и вручную, но в той же форме: тот же регистр, те же разделители.
- Другое написание того же пути (обратные слэши, `..`, относительный путь) не обязательно найдётся. Регистр источник
  сравнивает по своим правилам: например, в хранилище `/releases` и `/Releases` — разные пути.
- Пустой путь — корень источника. У локального источника это папка `RootPath` или, при `AllowWholeFileSystem`, список
  дисков. У хранилища — его верхний уровень, в ответе `path: "/"`.
- Форма зависит от источника. Локальный: абсолютные пути ОС с `/` (`C:/Versions/1.0`, `/opt/service`). Хранилище:
  виртуальные пути от `/` (`/Releases/Windows/Product/1.0/setup.exe`).
- У `parentPath` отсутствие поля и пустая строка значат разное. Поля нет — выше ничего нет. Пустая строка — родитель
  есть, и это корень дисков: так у `C:/` при `AllowWholeFileSystem`.

> ⚠️ **Примечание!**
> Использование другого регистра для передачи пути (отличного от того, что было получено из ответа источника) **НЕ** определяется и **НЕ** ограничивается данным контрактом.
> Это зависит от реализации **конкретного конечного источника** и его правил сравнения путей по регистру!

## 3. Транспорт

### 3.1 Запросы: GraphQL по HTTP

Транспорт — [GraphQL over HTTP](https://graphql.github.io/graphql-over-http/draft/): `POST` с телом `application/json`
(`query`, `variables`, `operationName`); ответ — `application/json` в формате
[GraphQL Response](https://spec.graphql.org/October2021/#sec-Response). Ниже — только то, что задаёт ImtCore, и
отличия от спецификаций.

**Конечная точка.** Путь задаёт атрибут `CommandId` компонента `CHttpGraphQLServletComp` в композиции сервера;
в `StandardGraphQlHandlers.acc` — `<ProductName>/graphql`.

**Аутентификация.** Заголовок `x-authentication-token` с токеном сессии. Запрос без токена исполняется как анонимный и
отклоняется проверкой прав (раздел 3.3).

**Отличия разбора запроса:**

- операция должна быть явной (`query …`); краткая форма `{ … }` отклоняется с HTTP 400;
- исполняется только первое корневое поле документа, остальные игнорируются;
- определения переменных не проверяются; аргумент несовместимого типа отбрасывается без ошибки (`limit: "x"`
  равносилен отсутствию `limit`).

**Отличия ответа:**

- выборка полей не применяется: возвращаются все поля типа результата и `__typename`;
- поле без значения часто опускается, а не передаётся как `null` (`parentPath` корня, `entries` пустого списка,
  `alternativeUrls` без запасных адресов).

**Ошибки и коды HTTP:**

| Ситуация | HTTP | Тело |
|---|---|---|
| Ошибка выполнения: объекта нет, нет прав, путь неверен | 200 | `errors` без `data`, `extensions.type`: `Warning` |
| Запрос не разобран или операция неизвестна | 400 | `errors`, `extensions.type`: `Error` |
| Токен отклонён | 401 / 403 | 401 — без тела; 403 — `errors`, `extensions.type`: `Forbidden` |

`message` предназначен для пользователя: внутренние подробности источник в него не включает и пишет в журнал сервера.
Формулировки зависят от источника.

### 3.2 Подписка: WebSocket

WebSocket-сервер (`CWebSocketServerComp`) слушает отдельный порт; путь URL не проверяется: `ws://<сервер>:<порт>/`.
Протокол сообщений построен по образцу subscriptions-transport-ws (`graphql-ws`) с элементами протокола реального
времени AWS AppSync (`start_ack`, `connectionTimeoutMs`, `ka`), но ни с одним из них не совпадает. Поэтому ниже он
задан полностью:

| Клиент → сервер | Сервер → клиент |
|---|---|
| `{"type": "connection_init"}` | `{"type": "connection_ack", "payload": {"connectionTimeoutMs": 300000}}` |
| `{"id": "1", "type": "start", "headers": {"x-authentication-token": "<токен>"}, "payload": {"query": "subscription { OnFileSystemChanged(input: {path: \"/Releases\"}) { path } }"}}` | `{"type": "start_ack", "id": "1"}`, затем события `{"type": "data", "id": "1", "payload": {"data": {"OnFileSystemChanged": {"path": "/Releases"}}}}` |
| `{"id": "1", "type": "stop"}` | `{"type": "complete", "id": "1"}` |
| `{"type": "ping"}` | `{"type": "pong"}` |
| — | `{"type": "ka"}` время от времени; клиент его пропускает |
| — | Ошибка: `{"id": "1", "type": "error", "payload": [{"message": "…", "extensions": {"type": "Warning", "code": "…"}}]}` |

- Подпротокол не согласуется. Клиент не передаёт `Sec-WebSocket-Protocol`, если подпротокола нет в
  `SupportedSubprotocols` сервера: клиенты по стандарту WHATWG (браузеры, Node.js) разрывают соединение без
  подтверждённого подпротокола.
- Токен передаётся в поле `headers` сообщения `start`, а не в `connection_init` и не в заголовках рукопожатия.
- Имена `graphql-transport-ws` тоже приняты: `subscribe` вместо `start` (без `start_ack`, события — `next`) и
  `complete` вместо `stop`.
- Доступ подписок с токеном сервер проверяет заново: при изменениях доступа и без них не реже чем раз в
  `MaxCheckInterval` (300 с, атрибут `CWebSocketServletComp`). Если сессия закончилась или права изменились, сервер
  завершает подписку ошибкой с причиной в `extensions.code`: `Unauthorized`, `SessionForbidden`, `Forbidden`, `PermissionsChanged` или
  `AuthorizationUnavailable`. Клиент входит заново и подписывается снова.

### 3.3 Права

- `GetFileSystemEntries` и `GetDownloadLink`. Обработчик проверяет разрешение на команду: атрибуты `CommandPermissions`
  и `PermissionChecker` у `FileSystemController`. Отказ — ошибка `Invalid permissions for the user '<имя>'`.
- `OnFileSystemChanged`. Публикатор пускает пользователя, у которого есть одно из разрешений `ReadPermissions`.
- Доступ к самим папкам и файлам проверяет источник, от имени пользователя запроса. Наблюдение подписки запоминает
  пользователя, который подписался.

## 4. Операции

### 4.1 `GetFileSystemEntries`: список папки

Вход `GetFileSystemEntriesInput`, все поля необязательные:

| Поле | По умолчанию | Смысл |
|---|---|---|
| `path` | корень | Папка |
| `offset` | `0` | Первый элемент страницы; меньше 0 — как 0 |
| `limit` | `0` | Размер страницы; 0 и меньше — без ограничения |
| `nameFilter` | — | Фильтр по имени без учёта регистра. Маска: `*` — любые символы, `?` — один символ, остальное как есть. `/выражение/` — регулярное выражение. Ищется вхождение в любом месте имени: `*.exe` найдёт и `setup.exe.bak`. Если выражение в `/…/` неверное, фильтр ищет этот текст буквально, вместе с `/` |
| `extensionFilter` | — | Расширения файлов через `;` без точки: `exe;msi`. `*` или `none` — файлы без расширения. Папки остаются в списке всегда |
| `sortBy` | `Name` | `Name`, `Date` (по `lastModified`), `Size` (по `size`) |
| `sortAscending` | `true` | `false` — обратный порядок |
| `folderSizes` | `false` | `true`: размер папки — сумма размеров файлов внутри, вместе с вложенными папками; ссылки не раскрываются. Без него размер папки 0 |

> ⚠️ **Примечание**
> `folderSizes` может увеличивать время обработки запроса на некоторых системах.


Правила одинаковы для всех источников ImtCore, их применяет `CFileSystemQueryTools`:

- Сначала фильтры, потом сортировка, потом страница. `totalCount` и `hasMore` считаются по отфильтрованному списку.
- Папки, ссылки и диски всегда выше файлов, при любом направлении сортировки.
- `Name` сравнивает без учёта регистра, а числа — по значению: `1.9` идёт раньше `1.10`. При равных ключах порядок —
  по имени.
- У дисков `Size` сортирует по `totalBytes`, а `Date` — по `freeBytes`.
- `folderSizes` обходит папки страницы, а при `sortBy: Size` — все папки списка. На больших деревьях это долго.

Выход `GetFileSystemEntriesPayload`:

| Поле | Смысл |
|---|---|
| `path` | Путь папки в форме источника. У корня дисков — пустая строка |
| `parentPath` | Родитель. Поля нет — выше ничего нет; пустая строка — корень дисков |
| `entries` | Элементы страницы, тип `FileSystemEntry`. Поля нет, когда элементов нет |
| `totalCount` | Число элементов после фильтров |
| `hasMore` | За этой страницей есть ещё элементы |

`FileSystemEntry`:

| Поле | Смысл |
|---|---|
| `name` | Имя |
| `path` | Полный путь. Его передают в следующие запросы |
| `entryType` | `File`, `Dir`, `Symlink` (локальный диск), `Drive` (корень дисков) |
| `size` | Байты, `LongLong`. У папки 0, если не задан `folderSizes` |
| `lastModified` | Время изменения, ISO 8601 в UTC: `2026-12-09T04:03:24Z` |
| `totalBytes`, `freeBytes` | Объём и свободное место, только у `Drive` |

Что показывать, решает источник. Например, хранилище может не показывать файлы, загрузка которых ещё не закончена.

### 4.2 `GetDownloadLink`: ссылка на файл

Вход: `path` — путь файла, как его дал список.

Выход: `link` типа `DownloadLink`:

| Поле | Смысл |
|---|---|
| `url` | Самодостаточный адрес: обычный `GET` без других учётных данных. Может вести не на сервер GraphQL, а прямо в хранилище |
| `alternativeUrls` | Другие адреса того же содержимого по приоритету. Поля нет, если их нет |
| `expiresAt` | До какого времени действуют адреса, ISO 8601 в UTC. Это подсказка: часы клиента и источника могут расходиться |
| `size` | Размер, байты |
| `sha256` | SHA-256 содержимого, hex строчными буквами |
| `etag` | Строгий ETag в кавычках, как в заголовке `ETag`. Поля нет — источник не умеет продолжать скачивание |

- Ссылки выдаёт сервер, у `FileSystemController` которого задан `DownloadLinkProvider`. Без него ответ —
  `Download links are not supported`.
- Для пути папки или несуществующего файла источник возвращает ошибку.

Скачивание по ссылке. Так работает `imtrest::CFileDownloader`, а клиент на другом языке делает то же:

1. `GET url` → 200 с заголовками `ETag` и `Content-Length`.
2. Продолжение после обрыва: `Range: bytes=<уже скачано>-` и `If-Range: <etag>`. Ответы:
   - 206 с `Content-Range` — пришёл остаток;
   - 200 — файл изменился и пришёл целиком: прежние байты выбросить;
   - 416 с `Content-Range: bytes */<размер>` — всё уже скачано.
3. 401, 403, 404, 410 или `ETag` ответа не равен `etag` ссылки — ссылка устарела: запросить новую.
4. Соединение не устанавливается — взять следующий адрес из `alternativeUrls`.
5. В конце сверить размер и SHA-256 со ссылкой.

Получение файла целиком, от поиска пути до проверки содержимого:

```mermaid
sequenceDiagram
    autonumber
    participant C as Клиент
    participant S as Сервер GraphQL<br/>CFileSystemControllerComp
    participant P as Источник<br/>IFileSystemStructureProvider<br/>IFileDownloadLinkProvider
    participant D as Адрес из ссылки<br/>(например, хранилище)

    opt Путь файла ещё не известен
        C->>S: POST GetFileSystemEntries(input: {path: папка})<br/>x-authentication-token
        S->>P: GetEntries(query)
        P-->>S: FileSystemListing
        S-->>C: 200, entries: name, path, entryType, size
    end

    C->>S: POST GetDownloadLink(input: {path: путь файла})<br/>x-authentication-token
    S->>P: GetDownloadLink(path)
    alt Ссылка выдана
        P-->>S: DownloadLink
        S-->>C: 200, link: url, alternativeUrls, expiresAt, size, sha256, etag
    else Файла нет или нет прав
        P-->>S: отказ и текст ошибки
        S-->>C: 200, errors: message
    end

    C->>D: GET url, без токена
    alt Файл пришёл целиком
        D-->>C: 200, ETag, Content-Length, содержимое
    else Соединение оборвалось
        D--xC: 200, часть содержимого
        C->>D: GET url<br/>Range: bytes=скачано-<br/>If-Range: etag
        alt Файл тот же
            D-->>C: 206, Content-Range, остаток
        else Файл изменился
            D-->>C: 200, файл целиком: прежние байты выбросить
        else Всё уже скачано
            D-->>C: 416, Content-Range: bytes */размер
        end
    else Ссылка устарела
        D-->>C: 401, 403, 404, 410 или другой ETag
        C->>S: POST GetDownloadLink: новая ссылка
        S-->>C: 200, link
        C->>D: GET по новой ссылке
    else Адрес недоступен
        C->>D: GET следующего адреса из alternativeUrls
    end

    Note over C: Сверить размер и SHA-256<br/>с size и sha256 ссылки
```

### 4.3 `OnFileSystemChanged`: изменения папки

Вход: `path` — папка, как её дал список; пустой путь — корень.

Событие `FileSystemChangedEvent` несёт только `path` — путь подписки. Содержимого в событии нет: получив его, клиент
читает папку заново.

- Первое событие приходит сразу после подписки, даже если ничего не менялось: изменений до подписки сервер не знает.
  Клиент, который читает папку по каждому событию, включая первое, ничего не пропускает.
- Событие означает, что изменилось содержимое папки или сама папка: её переименовали, переместили, удалили или
  изменили права на неё. Если папки больше нет, следующее чтение вернёт ошибку, а подписка сама не закончится.
- Несколько изменений подряд могут прийти одним событием.
- События не хранятся. После разрыва соединения клиент подписывается заново и читает папку.
- Если папки нет, нет прав или нет входа, на `start` приходит `error`.

## 5. Интерфейс C++

Для тех, кто пишет источник или вызывает контракт из C++.

### 5.1 `IFileSystemStructureProvider`

- `GetEntries(query, listing, error)`. Поля `FileSystemQuery` совпадают со входом `GetFileSystemEntries`, только
  расширения — список `extensions`. `FileSystemListing` соответствует выходу: `resolvedPath`, `hasParent` и
  `parentPath`, `entries`, `totalCount`, `hasMore`.
- `Stat(path, entry, error)` — один элемент по пути. В GraphQL этой операции нет. Путь — как его дал `GetEntries`.
  Удалённый источник ищет элемент в списке родителя и допускает только лишний `/` в конце.
- Источник применяет к содержимому папки `CFileSystemQueryTools::ApplyQuery`. Тогда фильтры, сортировка и страницы
  работают так же, как у остальных источников.
- `error` может дойти до клиента как есть. Внутренних подробностей в нём быть не должно: их источник пишет в журнал
  сам.

### 5.2 `IFileDownloadLinkProvider`

- `GetDownloadLink(path, link, error)`. Интерфейс отдельный, потому что ссылки умеет давать не каждый источник.
- В `DownloadLink` неизвестный размер — `-1`, неизвестные `sha256` и `etag` — пустые строки, неизвестный срок —
  невалидный `QDateTime`.
- Правило для `error` то же, что в 5.1.

### 5.3 `IFileSystemChangeNotifier` и `IFileSystemChangeListener`

- `AddWatch(path, listener, watchId, error)` разрешает путь и проверяет доступ в контексте вызова (у публикатора —
  в контексте запроса подписки), и наблюдение их запоминает. Сам `AddWatch` слушателя не вызывает, но как только
  наблюдение заработало, слушатель вызывается один раз, даже без изменений.
- `RemoveWatch(watchId)`: после возврата слушатель этого наблюдения больше не вызывается. Исключение — слушатель,
  который снимает своё же наблюдение изнутри своего вызова. Нельзя вызывать `RemoveWatch`, держа блокировку, которую
  берёт слушатель.
- `IFileSystemChangeListener::OnFileSystemChanged(watchId, path)` вызывается из любого потока. Слушатель должен жить,
  пока не вернётся `RemoveWatch`.

### 5.4 Клиентские компоненты

- `CRemoteFileSystemStructureProviderComp` реализует `IFileSystemStructureProvider` и `IFileDownloadLinkProvider`
  для другого сервера через `IGqlClient` (и интерфейсы контракта записи, см.
  [FileSystemUploadContract.ru.md](FileSystemUploadContract.ru.md#54-клиентские-компоненты)). Атрибуты: `ApiClient`, `UrlParam` (другой адрес) и `Session`. С `Session`
  запросы идут от учётной записи сессии этого сервера (например, `imtauthgql::CRemoteSessionComp`), а не от
  пользователя текущего запроса. Ошибку удалённого источника вызывающий получает как есть. Если сервер недоступен или
  его ответ не читается, вызывающий получает общий текст, а причина пишется в журнал.
- `CRemoteFileSystemChangeNotifierComp` реализует `IFileSystemChangeNotifier` по подписке `OnFileSystemChanged`
  другого сервера. Атрибуты: `SubscriptionManager` и `NotificationDelayMs` (300 мс: изменения за это время дают одно
  событие).
  - Наблюдения одной папки делят одну подписку.
  - Событие приходит и тогда, когда сервер подтвердил подписку (в первый раз, после переподключения, после нового
    токена) или отказал в ней: изменения в промежутке неизвестны.
  - Слушатель вызывается в главном потоке приложения, нужен цикл событий.
  - Менеджер подписок и его WebSocket-клиент создают при старте приложения (`Flags="1"` в композиции).
- `imtrest::CFileDownloader` скачивает по ссылкам `IFileDownloadLinkProvider` с продолжением после обрыва. Байты идут
  в `<файл>.part`, рядом лежит `<файл>.part.etag`. Отказанную ссылку загрузчик меняет на новую (не больше
  `SetMaxLinkRenewals` раз, по умолчанию 3), проверяет размер и SHA-256 и заменяет файл одним шагом. `Download()`
  блокирует поток на всё время скачивания, поэтому его вызывают из рабочего потока. Подробности — в комментарии класса.

```cpp
// linkProvider: imtfile::IFileDownloadLinkProvider, e.g. imtclientgql::CRemoteFileSystemStructureProviderComp
imtrest::CFileDownloader downloader(linkProvider);

std::atomic<bool> isCanceled{false};	// Set from another thread to stop the download
QString error;
const imtrest::CFileDownloader::Result result = downloader.Download(
			QStringLiteral("/Releases/Windows/Product/1.0/setup.exe"),
			QStringLiteral("C:/Temp/setup.exe"),
			isCanceled,
			[](qint64 receivedBytes, qint64 totalBytes){
				// Called from the thread of the transfer: never wait for the calling thread here
			},
			error);
if (result != imtrest::CFileDownloader::Result::Completed){
	// 'error' tells why; the part file stays for the next attempt
}
```

## 6. Настройка сервера

Компоненты сервера, который отдаёт контракт:

- `ImtServerGqlPck/FileSystemController`
  - `FileSystemProvider` — источник, обязательно;
  - `DownloadLinkProvider` — источник ссылок; без него `GetDownloadLink` отказывает;
  - `CommandIds` — `GetFileSystemEntries`, `GetDownloadLink`;
  - `CommandPermissions` и `PermissionChecker` — права на команды.

  Компонент добавляют в `GqlRequestHandler` компонента `GraphQLServlet`.
- `ImtServerGqlPck/FileSystemPublisher`
  - `ChangeNotifier` — источник изменений;
  - `CommandIds` — `OnFileSystemChanged`;
  - `RequestManager`;
  - `ReadPermissions` — кто может подписаться.

  Компонент добавляют в `GqlSubscriberControllers` компонента `WebSocketServlet`.
- Источник — одно из трёх:
  - `ImtFilePck/FileSystemStructureProvider` — локальный диск; атрибуты `RootPath`, `AllowWholeFileSystem`,
    `ShowFiles`, `ShowHidden`;
  - `ImtClientGqlPck/RemoteFileSystemStructureProvider` и `ImtClientGqlPck/RemoteFileSystemChangeNotifier` — другой
    сервер;
  - компонент продукта, который реализует интерфейсы из раздела 5.

С удалёнными компонентами в роли источника сервер становится ретранслятором: отдаёт своим клиентам файловую систему
другого сервера, включая ссылки и подписку.

## 7. Примеры

Примеры — для bash или zsh, нужны `curl` и `jq`. Ответы сняты с работающего сервера, значения в них — для примера.

```sh
GQL_URL=http://files.example.com:7000/MyProduct/graphql    # адрес GraphQL сервера
WS_URL=ws://files.example.com:7001/                        # порт WebSocket сервера
```

### 7.1 Вход

Если сервер принимает вход ImtCore (запрос `Authorization` из `imtauth`):

```sh
TOKEN=$(curl -sS "$GQL_URL" -H 'Content-Type: application/json' \
  --data '{
    "query": "query($input: AuthorizationInput) { Authorization(input: $input) { token } }",
    "variables": {"input": {"login": "reader", "password": "<пароль>", "productId": "MyProduct"}}
  }' | jq -r '.data.Authorization.token')
```

На сервере с другим способом входа токен получают так, как принято там.

### 7.2 Корень

```sh
curl -sS "$GQL_URL" \
  -H 'Content-Type: application/json' \
  -H "x-authentication-token: $TOKEN" \
  --data '{"query": "query { GetFileSystemEntries(input: {}) { path parentPath totalCount hasMore entries { name path entryType size lastModified } } }"}' | jq
```

```json
{
  "data": {
    "GetFileSystemEntries": {
      "__typename": "GetFileSystemEntriesPayload",
      "entries": [
        {
          "__typename": "FileSystemEntry",
          "entryType": "Dir",
          "lastModified": "2026-12-09T04:03:24Z",
          "name": "Releases",
          "path": "/Releases",
          "size": 0
        }
      ],
      "hasMore": false,
      "path": "/",
      "totalCount": 1
    }
  }
}
```

`parentPath` нет: это корень.

### 7.3 Папка

Тот же запрос с переменными: значения не нужно экранировать внутри текста запроса.

```sh
curl -sS "$GQL_URL" \
  -H 'Content-Type: application/json' \
  -H "x-authentication-token: $TOKEN" \
  --data '{
    "query": "query($input: GetFileSystemEntriesInput) { GetFileSystemEntries(input: $input) { path parentPath totalCount hasMore entries { name path entryType size lastModified } } }",
    "variables": {"input": {"path": "/Releases/Windows/Product/1.0"}}
  }' | jq
```

```json
{
  "data": {
    "GetFileSystemEntries": {
      "__typename": "GetFileSystemEntriesPayload",
      "entries": [
        {
          "__typename": "FileSystemEntry",
          "entryType": "File",
          "lastModified": "2026-12-09T04:03:24Z",
          "name": "setup.exe",
          "path": "/Releases/Windows/Product/1.0/setup.exe",
          "size": 2101473
        }
      ],
      "hasMore": false,
      "parentPath": "/Releases/Windows/Product",
      "path": "/Releases/Windows/Product/1.0",
      "totalCount": 1
    }
  }
}
```

### 7.4 Страница, сортировка, фильтры, размеры папок

Первая страница по одному элементу, имена от Я к А:

```sh
curl -sS "$GQL_URL" \
  -H 'Content-Type: application/json' \
  -H "x-authentication-token: $TOKEN" \
  --data '{
    "query": "query($input: GetFileSystemEntriesInput) { GetFileSystemEntries(input: $input) { path totalCount hasMore entries { name entryType } } }",
    "variables": {"input": {"path": "/Releases/Windows/Product", "sortBy": "Name", "sortAscending": false, "offset": 0, "limit": 1}}
  }' | jq -c '.data.GetFileSystemEntries | {totalCount, hasMore, names: [.entries[]?.name]}'
```

```json
{"totalCount":2,"hasMore":true,"names":["1.1"]}
```

Следующая страница — `"offset": 1`.

Только установщики (маска по имени и список расширений):

```sh
curl -sS "$GQL_URL" \
  -H 'Content-Type: application/json' \
  -H "x-authentication-token: $TOKEN" \
  --data '{
    "query": "query($input: GetFileSystemEntriesInput) { GetFileSystemEntries(input: $input) { totalCount entries { name } } }",
    "variables": {"input": {"path": "/Releases/Windows/Product/1.0", "nameFilter": "setup*", "extensionFilter": "exe;msi"}}
  }' | jq -c '.data.GetFileSystemEntries | {totalCount, names: [.entries[]?.name]}'
```

```json
{"totalCount":1,"names":["setup.exe"]}
```

Папки по размеру содержимого, от больших к меньшим:

```sh
curl -sS "$GQL_URL" \
  -H 'Content-Type: application/json' \
  -H "x-authentication-token: $TOKEN" \
  --data '{
    "query": "query($input: GetFileSystemEntriesInput) { GetFileSystemEntries(input: $input) { entries { name entryType size } } }",
    "variables": {"input": {"path": "/Releases", "folderSizes": true, "sortBy": "Size", "sortAscending": false}}
  }' | jq -c '[.data.GetFileSystemEntries.entries[]? | {name, size}]'
```

### 7.5 Ошибка

```sh
curl -sS -w '\nHTTP %{http_code}\n' "$GQL_URL" \
  -H 'Content-Type: application/json' \
  -H "x-authentication-token: $TOKEN" \
  --data '{"query": "query { GetFileSystemEntries(input: {path: \"/releases\"}) { path } }"}'
```

```
{"errors":[{"extensions":{"type":"Warning"},"message":"The folder '/releases' is not found","path":["GetFileSystemEntries"]}]}
HTTP 200
```

Регистр не тот, поэтому папка не найдена. Ответ — HTTP 200 с `errors`, текст даёт источник.

### 7.6 Ссылка и скачивание

```sh
LINK=$(curl -sS "$GQL_URL" \
  -H 'Content-Type: application/json' \
  -H "x-authentication-token: $TOKEN" \
  --data '{
    "query": "query($input: GetDownloadLinkInput) { GetDownloadLink(input: $input) { link { url alternativeUrls expiresAt size sha256 etag } } }",
    "variables": {"input": {"path": "/Releases/Windows/Product/1.0/setup.exe"}}
  }' | jq '.data.GetDownloadLink.link')
```

```json
{
  "__typename": "DownloadLink",
  "etag": "\"sha256-037019c2c9c154253aacd660c4ff0b098b966faa4e43dc16b2cc8122c79704db\"",
  "expiresAt": "2026-12-09T04:25:20Z",
  "sha256": "037019c2c9c154253aacd660c4ff0b098b966faa4e43dc16b2cc8122c79704db",
  "size": 2101473,
  "url": "http://storage.example.com/…"
}
```

`alternativeUrls` нет: у этого файла один адрес.

```sh
URL=$(jq -r .url <<<"$LINK")
ETAG=$(jq -r .etag <<<"$LINK")
SHA256=$(jq -r .sha256 <<<"$LINK")

# Download: a plain GET, no other credentials
curl -fSL -o setup.exe "$URL"

# Check the content (Linux: sha256sum -c)
echo "$SHA256  setup.exe" | shasum -a 256 -c
```

Продолжить прерванное скачивание: `-C -` запрашивает остаток с размера файла (`Range`), а `If-Range` отдаёт остаток
только для того же содержимого:

```sh
curl -fSL -C - -H "If-Range: $ETAG" -o setup.exe "$URL"
```

- Сервер ответил 206 и прислал остаток — проверьте SHA-256, как выше.
- Файл уже скачан целиком — сервер отвечает 416, curl завершается без ошибки.
- Файл изменился — сервер отвечает 200 и шлёт файл целиком, а curl с `-C -` прерывается с кодом 33 и оставляет файл
  как был. Удалите файл и скачайте по новой ссылке.
- Ссылка устарела (истёк срок, файл удалён) — сервер отвечает 401, 403, 404 или 410, curl с `-f` прерывается с
  кодом 22. Запросите новую ссылку.

### 7.7 Подписка

cURL не отправляет сообщения по WebSocket, поэтому пример — на Node.js 20.10 и новее (до Node 22 нужен флаг
`--experimental-websocket`). Подойдёт любой клиент WebSocket, который шлёт сообщения из раздела 3.2.

```js
// subscribe.mjs - WS_URL=ws://files.example.com:7001/ TOKEN=... FOLDER=/Releases/Windows/Product \
//   node --experimental-websocket subscribe.mjs
const {WS_URL, TOKEN, FOLDER} = process.env;
const socket = new WebSocket(WS_URL);
const send = (message) => socket.send(JSON.stringify(message));

socket.onopen = () => send({type: "connection_init"});
socket.onmessage = (event) => {
	const message = JSON.parse(event.data);
	console.log(JSON.stringify(message));

	if (message.type === "connection_ack"){
		send({
			id: "1",
			type: "start",
			headers: {"x-authentication-token": TOKEN},
			payload: {query: `subscription { OnFileSystemChanged(input: {path: ${JSON.stringify(FOLDER)}}) { path } }`}
		});
	}
};
socket.onclose = (event) => console.log(`closed: ${event.code}`);
```

```
{"type":"connection_ack","payload":{"connectionTimeoutMs":300000}}
{"type":"start_ack","id":"1"}
{"type":"data","id":"1","payload":{"data":{"OnFileSystemChanged":{"__typename":"FileSystemChangedEvent","path":"/Releases/Windows/Product"}}}}
{"type":"ka"}
```

Первое событие `data` пришло сразу после подписки, следующее придёт после изменения папки. Ответ на подписку к
несуществующей папке:

```
{"id":"1","payload":[{"extensions":{"type":"Warning"},"message":"The folder '/NoSuchFolder' is not found"}],"type":"error"}
```

## 8. Ограничения

- Контракт только читает. Папки создаёт и файлы загружает контракт записи
  ([FileSystemUploadContract.ru.md](FileSystemUploadContract.ru.md)) по тем же путям. Переименования, перемещения и
  удаления нет ни в одном из них.
- `Stat` есть только в C++. Через GraphQL элемент находят в списке его папки.
- Один HTTP-запрос — одна операция. Выбор полей не уменьшает ответ.
- `folderSizes` на больших деревьях отвечает долго.
- Ссылка действует ограниченное время (`expiresAt`); отказанную ссылку заменяют новой.
- Событие подписки не говорит, что именно изменилось, — только что папка изменилась.
