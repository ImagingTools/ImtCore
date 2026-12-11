# Контракт файловой системы (запись)

Сверено с кодом ImtCore 2026-12-11. Примеры cURL проверены на работающем сервере, у которого источник — хранилище
файлов.

Контракт даёт клиенту запись в файловое хранилище: создание папок и загрузку файлов, в том числе новых версий.
Объекты адресуются путями контракта чтения ([FileSystemDownloadContract.ru.md](FileSystemDownloadContract.ru.md)):
клиент берёт путь папки из списка и дописывает имя нового объекта. Загрузка идёт в два этапа. Сервер открывает её и
выдаёт билет и адрес ресурса загрузки, а содержимое клиент передаёт кусками прямо в этот ресурс, не через GraphQL.

## Содержание

- [1. Состав](#1-состав)
- [2. Участники и этапы](#2-участники-и-этапы)
- [3. Пути, транспорт и права](#3-пути-транспорт-и-права)
- [4. Операции](#4-операции)
  - [4.1 `CreateFileSystemFolder`: новая папка](#41-createfilesystemfolder-новая-папка)
  - [4.2 `BeginFileUpload`: открытие загрузки](#42-beginfileupload-открытие-загрузки)
  - [4.3 Ресурс загрузки: передача содержимого](#43-ресурс-загрузки-передача-содержимого)
  - [4.4 Продолжение после обрыва](#44-продолжение-после-обрыва)
  - [4.5 `RenewFileUploadTicket`, `CancelFileUpload`, `GetFileUploadStatus`](#45-renewfileuploadticket-cancelfileupload-getfileuploadstatus)
  - [4.6 `OnFileUploadStateChanged`: состояние загрузки](#46-onfileuploadstatechanged-состояние-загрузки)
  - [4.7 Состояния и сроки](#47-состояния-и-сроки)
- [5. Интерфейс C++](#5-интерфейс-c)
  - [5.1 `IFileSystemFolderCreator`](#51-ifilesystemfoldercreator)
  - [5.2 `IFileUploadProvider`](#52-ifileuploadprovider)
  - [5.3 `IFileUploadStateNotifier` и `IFileUploadStateListener`](#53-ifileuploadstatenotifier-и-ifileuploadstatelistener)
  - [5.4 Клиентские компоненты](#54-клиентские-компоненты)
- [6. Настройка сервера](#6-настройка-сервера)
- [7. Примеры](#7-примеры)
  - [7.1 Папки](#71-папки)
  - [7.2 Открытие загрузки](#72-открытие-загрузки)
  - [7.3 Передача содержимого](#73-передача-содержимого)
  - [7.4 Состояние, продление, отмена](#74-состояние-продление-отмена)
  - [7.5 Подписка](#75-подписка)
- [8. Ограничения и связь с контрактом чтения](#8-ограничения-и-связь-с-контрактом-чтения)

## 1. Состав

| Часть | Где | Назначение |
|---|---|---|
| Схема GraphQL | [FileSystemUpload.sdl](../../Sdl/imtbase/1.0/FileSystemUpload.sdl) | `CreateFileSystemFolder`, `BeginFileUpload`, `RenewFileUploadTicket`, `CancelFileUpload`, `GetFileUploadStatus`, подписка `OnFileUploadStateChanged` |
| Папки | [`imtfile::IFileSystemFolderCreator`](../../Include/imtfile/IFileSystemFolderCreator.h) | `CreateFolder` |
| Загрузки | [`imtfile::IFileUploadProvider`](../../Include/imtfile/IFileUploadProvider.h) | Открытие, новый билет, отмена и состояние загрузки |
| Состояния загрузок | [`imtfile::IFileUploadStateNotifier`](../../Include/imtfile/IFileUploadStateNotifier.h), [`imtfile::IFileUploadStateListener`](../../Include/imtfile/IFileUploadStateListener.h) | Необязательный: наблюдение за загрузкой; слушатель получает изменения её состояния |
| Протокол ресурса загрузки | [`imtfile::FileUploadProtocol`](../../Include/imtfile/FileUploadProtocol.h) | Служебные заголовки и коды отказов |
| Удалённый источник | [`imtclientgql::CRemoteFileSystemStructureProviderComp`](../../Include/imtclientgql/CRemoteFileSystemStructureProviderComp.h) | Тот же компонент, что для чтения: ещё и папки и загрузки другого сервера |
| Сервер | [`imtservergql::CFileSystemUploadControllerComp`](../../Include/imtservergql/CFileSystemUploadControllerComp.h), [`imtservergql::CFileSystemUploadPublisherComp`](../../Include/imtservergql/CFileSystemUploadPublisherComp.h) | Обработчик запросов и публикатор подписки |
| Загрузка | [`imtrest::CFileUploader`](../../Include/imtrest/CFileUploader.h) | Второй этап с продолжением после обрыва |

Как части связаны. Подписи у стрелок от компонентов — атрибуты-ссылки в композиции, числа — обязательная ссылка
(`1`) или необязательная (`0..1`):

```mermaid
classDiagram
    class CHttpGraphQLServletComp
    class CWebSocketServletComp
    class CFileSystemUploadControllerComp
    class CFileSystemUploadPublisherComp
    class CFileUploader
    class IFileSystemFolderCreator {
        <<interface>>
        +CreateFolder(path, folderPath, error) bool
    }
    class IFileUploadProvider {
        <<interface>>
        +BeginUpload(request, upload, message) Status
        +RenewUploadTicket(uploadId, target, message) Status
        +CancelUpload(uploadId, message) Status
        +GetUploadStatus(uploadId, status, message) Status
    }
    class IFileUploadStateNotifier {
        <<interface>>
        +AddUploadWatch(uploadId, listener, watchId, error) bool
        +RemoveUploadWatch(watchId)
    }
    class IFileUploadStateListener {
        <<interface>>
        +OnFileUploadStateChanged(watchId, uploadId, state, message)
    }
    class CRemoteFileSystemStructureProviderComp
    class ProductSource["Источник продукта"]
    class UploadResource["Ресурс загрузки источника"]

    note for CHttpGraphQLServletComp "HTTP POST: CreateFileSystemFolder, BeginFileUpload, ..."
    note for CWebSocketServletComp "WebSocket: OnFileUploadStateChanged"

    CHttpGraphQLServletComp --> CFileSystemUploadControllerComp : GqlRequestHandler
    CWebSocketServletComp --> CFileSystemUploadPublisherComp : GqlSubscriberControllers
    CFileSystemUploadControllerComp --> "0..1" IFileSystemFolderCreator : FolderCreator
    CFileSystemUploadControllerComp --> "0..1" IFileUploadProvider : UploadProvider
    CFileSystemUploadPublisherComp --> "1" IFileUploadStateNotifier : StateNotifier
    CFileSystemUploadPublisherComp ..|> IFileUploadStateListener
    CFileUploader ..> IFileUploadProvider : открытие, билеты, состояние
    CFileUploader ..> UploadResource : HEAD, PUT

    IFileSystemFolderCreator <|.. CRemoteFileSystemStructureProviderComp
    IFileUploadProvider <|.. CRemoteFileSystemStructureProviderComp
    IFileSystemFolderCreator <|.. ProductSource
    IFileUploadProvider <|.. ProductSource
    IFileUploadStateNotifier <|.. ProductSource
    ProductSource ..> UploadResource : резерв, подтверждение
```

- Записи в локальный источник (диск сервера) нет. Пишут в хранилище продукта, которое реализует интерфейсы из раздела
  5, или в другой сервер с этим контрактом через удалённый источник.
- Ресурс загрузки — HTTP-сервер источника, который принимает содержимое. ImtCore задаёт его протокол (раздел 4.3) и
  клиента (`CFileUploader`), но не сам ресурс.

## 2. Участники и этапы

| Участник | Роль | Интерфейс |
|---|---|---|
| Клиент | Создаёт папки, открывает загрузки, передаёт байты | — |
| Сервер | Проверяет права, имя, размер и квоты, заводит файл или новую версию, выдаёт билет и адреса ресурса загрузки, узнаёт о завершении | GraphQL: `FileSystemUpload.sdl` |
| Ресурс загрузки | Принимает и хранит содержимое, проверяет размер и SHA-256, сообщает серверу о завершении | HTTP: протокол раздела 4.3 |

Загрузка идёт в два этапа:

1. **Открытие** — `BeginFileUpload`. Сервер проверяет запрос, заводит файл или новую версию и сеанс загрузки и
   возвращает дескриптор: `uploadId`, билет, адреса ресурса загрузки, размеры кусков.
2. **Передача** — клиент отправляет содержимое кусками (`PUT`) прямо в ресурс загрузки, предъявляя билет. Получив
   последний байт, ресурс сверяет размер и SHA-256, сохраняет содержимое и сообщает серверу. Загрузка переходит в
   состояние `Committed`, и файл появляется в списках контракта чтения.

```mermaid
sequenceDiagram
    autonumber
    participant C as Клиент
    participant S as Сервер<br/>(GraphQL)
    participant R as Ресурс загрузки<br/>(HTTP)

    opt Папки ещё нет
        C->>S: CreateFileSystemFolder(input: {path})
        S-->>C: path
    end

    Note over C,R: Этап 1: открытие загрузки
    C->>S: BeginFileUpload(input: {path, size, sha256})
    S->>S: права, имя, размер, квоты<br/>файл или версия, сеанс загрузки
    S->>R: резерв места
    R-->>S: резерв принят
    S-->>C: status: Ok, upload: uploadId, ticket, url, chunkSize

    Note over C,R: Этап 2: передача содержимого
    C->>R: HEAD url<br/>Authorization: Bearer ticket
    R-->>C: 200, X-Storage-Upload-Offset
    loop каждый кусок, кроме последнего
        C->>R: PUT url<br/>Content-Range: bytes s-e/size
        R-->>C: 204, X-Storage-Upload-Offset
    end
    C->>R: PUT последний кусок
    R->>R: размер и SHA-256, содержимое сохранено
    R->>S: загрузка завершена
    S-->>R: принято
    R-->>C: 201
```

Резерв места и сообщение о завершении — дело источника, клиенту они не видны.

## 3. Пути, транспорт и права

**Пути.**

- Путь нового объекта — путь существующей папки, как его дал контракт чтения, затем `/` и имя: `/Builds/1.0`,
  `/Builds/1.0/tool.zip`. Корень — `/`, объект в корне — `/Builds`. Один `/` в конце допускается.
- Путь, который ведёт к объекту, есть только у объекта, который виден в списках контракта чтения. Файл, загрузка
  которого не закончена, в списках не виден, но имя занимает.
- Какие имена допустимы и как они сравниваются, решает источник. В хранилище имя проверяется по правилам
  `imtfile::CFileNameTools::CheckFileName`, а уникальность — без учёта регистра. Корень у каждого пользователя свой:
  его пространство. Объект, созданный в корне, попадает в пространство пользователя запроса.

**Транспорт.** Запросы и подписка — как в контракте чтения:
[GraphQL по HTTP](FileSystemDownloadContract.ru.md#31-запросы-graphql-по-http) и
[WebSocket](FileSystemDownloadContract.ru.md#32-подписка-websocket). Ресурс загрузки — HTTP, раздел 4.3.

**Права.**

- Команды. Обработчик проверяет разрешение на команду: атрибуты `CommandPermissions` и `PermissionChecker` у
  `FileSystemUploadController`. Подписку публикатор разрешает пользователю, у которого есть одно из разрешений
  `ReadPermissions`.
- Папки, файлы и загрузки проверяет источник, от имени пользователя запроса. В хранилище для создания нужно право
  `Write` на папку, в корне — разрешение на загрузку файлов, для новой версии — `Write` на файл.
- С загрузкой работает пользователь, который её открыл. Хранилище разрешает ещё и администратору файлов тенанта.

## 4. Операции

### 4.1 `CreateFileSystemFolder`: новая папка

Мутация `CreateFileSystemFolder(input: CreateFileSystemFolderInput): CreateFileSystemFolderPayload!`.

| Поле | Смысл |
|---|---|
| `input.path` | Путь новой папки (раздел 3), обязательно |
| `path` | Выход: путь новой папки так, как его даст контракт чтения |

Отказ — ошибка GraphQL: `errors` с текстом причины, HTTP 200. Так приходят занятое имя, недопустимое имя, путь к
несуществующей или невидимой папке, нет права на создание. Тексты зависят от источника (раздел 7.1).

### 4.2 `BeginFileUpload`: открытие загрузки

Мутация `BeginFileUpload(input: BeginFileUploadInput): BeginFileUploadPayload!`.

| Поле входа | Смысл |
|---|---|
| `path` | Путь файла, обязательно |
| `newVersion` | `true` — новая версия файла по пути. Иначе новый файл; если имя занято, отказ `NameConflict` |
| `size` | Размер содержимого в байтах, обязательно. Его называет `Content-Range` каждого куска |
| `sha256` | SHA-256 содержимого, hex; необязательно. Если задан, ресурс загрузки отклонит другое содержимое |
| `mimeType`, `description`, `versionComment` | Тип содержимого, описание файла, комментарий к версии |
| `allowSameContent` | Новая версия: разрешить содержимое, совпадающее по SHA-256 с хранимой версией |
| `idempotencyKey` | Ключ клиента для повтора запроса, ответ на который потерян, например UUID; до 128 символов. Ключи разных пользователей не пересекаются |

Выход — `status`, `message` (причина отказа) и `upload` (дескриптор, только при `status: Ok`). Отказ приходит в
`status`, а не в `errors`: HTTP 200, `data` заполнено. Ошибка GraphQL значит, что запрос не исполнен вовсе: например,
у сервера нет источника загрузок (`Uploads are not supported`). Отклонённый токен — не отказ загрузки, а `401`, как в
[контракте чтения](FileSystemDownloadContract.ru.md#31-запросы-graphql-по-http). Это касается и сервера, который
передаёт запрос другому серверу с токеном клиента (раздел 5.4): если тот сервер не принял токен, ответ тоже `401`, и
клиент обновляет учётные данные. Так же отвечают операции раздела 4.5.

| `status` | Когда |
|---|---|
| `Ok` | Загрузка открыта |
| `InvalidRequest` | Неверный размер, SHA-256 или путь |
| `NotFound` | Папка или файл пути не найдены или не видны пользователю |
| `AccessDenied` | Нет права создать файл в папке или записать новую версию |
| `NameConflict` | Имя занято |
| `FileTooLarge` | Размер больше предела сервера для одного файла |
| `QuotaExceeded` | Загрузка превысила бы квоту сервера: место или число файлов, разрешённые, например, пользователю |
| `SameContent` | Новая версия совпадает по SHA-256 с хранимой, а `allowSameContent` не задан |
| `NoStorageAvailable` | Ни одно хранилище не принимает загрузку или до него не дойти |
| `InternalError` | Сбой сервера; запрос можно повторить позже |

Дескриптор `FileUploadDescriptor`:

| Поле | Смысл |
|---|---|
| `uploadId` | Загрузка: её берут продление, отмена, состояние и подписка |
| `versionNumber` | Номер версии, которую делает загрузка; нет — у источника нет версий |
| `ticket` | Билет — непрозрачная строка; клиент передаёт её как есть в `Authorization: Bearer` |
| `url`, `alternativeUrls` | Адрес ресурса загрузки и другие адреса того же ресурса по приоритету. `alternativeUrls` нет, если других адресов нет |
| `chunkSize` | Рекомендованный размер куска |
| `maxChunkSize` | Наибольший кусок, который примет ресурс |
| `expiresAt` | До какого момента загрузка открыта, ISO 8601 в UTC |
| `ticketExpiresAt` | Срок билета, ISO 8601 в UTC; только подсказка: отклонённый билет меняют на новый (раздел 4.5) |

После открытия новый файл уже занимает имя, но в контракте чтения его нет, пока загрузка не станет `Committed`.
Новая версия меняет содержимое файла только после подтверждения: до него контракт чтения отдаёт прежнюю версию.

Если ответ на `BeginFileUpload` потерян (обрыв соединения, тайм-аут), загрузка могла открыться, но её `uploadId`
клиенту не узнать: незавершённого файла нет в контракте чтения, а остальные операции принимают только `uploadId`.
Повтор без ключа для нового файла получил бы `NameConflict`, и имя оставалось бы занятым до срока загрузки. Поэтому
запрос повторяют с тем же `idempotencyKey`:

| Загрузка ключа у этого пользователя | Ответ на повтор |
|---|---|
| Открыта, подтверждается или подтверждена | `Ok` и дескриптор той же загрузки с новым билетом. Ресурс продолжает с принятого смещения; для подтверждённой загрузки `HEAD` показывает полный размер, а `GetFileUploadStatus` — `Committed` |
| Та же, но другой путь, `newVersion`, `size` или `sha256` | `InvalidRequest`: ключ принадлежит другой загрузке |
| Первый запрос с этим ключом ещё исполняется | `InternalError`: запрос повторяют позже |
| Закончилась (`Cancelled`, `Expired`, `Failed`) или ключа нет | Открывается новая загрузка, как без повтора |

Ключ задаёт клиент. Чтобы пережить и падение самого клиента, он хранит ключ вместе со своей задачей до первого
запроса. Ключ без потерянного ответа ничего не меняет: первый запрос с ним открывает загрузку как обычно.

### 4.3 Ресурс загрузки: передача содержимого

> ⚠️ **Примечание!**
> Из протокола передачи стандартизирован только частичный `PUT` с `Content-Range`
> ([RFC 9110, 14.5](https://www.rfc-editor.org/rfc/rfc9110#section-14.5)), и сам RFC оговаривает, что его поддержка
> зависит от договорённости клиента и сервера. Для состояния продолжаемой загрузки (смещение, размер, срок,
> завершение) RFC пока нет. Его описывают черновик IETF
> [Resumable Uploads for HTTP](https://datatracker.ietf.org/doc/draft-ietf-httpbis-resumable-upload/) (на декабрь
> 2026 — ревизия 16, последнее обсуждение в рабочей группе) и открытый протокол
> [tus 1.0](https://tus.io/protocols/resumable-upload). Служебные заголовки контракта — собственные
> ([`imtfile::FileUploadProtocol`](../../Include/imtfile/FileUploadProtocol.h)), их стандартные аналоги:
>
> | Контракт | Аналог | Статус аналога |
> |---|---|---|
> | `X-Storage-Upload-Offset` | `Upload-Offset` | Черновик IETF; tus |
> | `X-Storage-Upload-Length` | `Upload-Length` | Черновик IETF; tus |
> | `X-Storage-Upload-Expires` (Unix-время, мс) | `Upload-Limit: max-age=<секунды>`; в tus — `Upload-Expires` (HTTP-date) | Черновик IETF; tus |
> | `X-Storage-Chunk-Sha256` (hex) | `Content-Digest: sha-256=:<base64>:` | [RFC 9530](https://www.rfc-editor.org/rfc/rfc9530) |
> | `X-Storage-Error` | Problem Details; `error` и `error_description` в `WWW-Authenticate` | [RFC 9457](https://www.rfc-editor.org/rfc/rfc9457), [RFC 6750](https://www.rfc-editor.org/rfc/rfc6750) |
> | `201`/`202` при завершении | `Upload-Complete` | Черновик IETF |
>
> `HEAD` для смещения, `DELETE` для отмены и `409` с верным смещением при разрыве совпадают с черновиком и tus. Куски
> там дописываются методом `PATCH` (тип `application/partial-upload` в черновике, `application/offset+octet-stream`
> в tus), а не `PUT`. Префикс `X-` для новых заголовков не рекомендуется
> ([RFC 6648](https://www.rfc-editor.org/rfc/rfc6648)).

Билет передаётся в `Authorization: Bearer <ticket>` ([RFC 6750](https://www.rfc-editor.org/rfc/rfc6750)), в
параметрах запроса он не принимается. Диапазоны — `Content-Range` по
[RFC 9110, 14.4](https://www.rfc-editor.org/rfc/rfc9110#section-14.4); `complete-length` равен `size` загрузки.

| Метод | Назначение |
|---|---|
| `PUT` | Кусок содержимого |
| `HEAD` | Сколько байт принято: `200` с `X-Storage-Upload-Offset`, `X-Storage-Upload-Length` (размер загрузки), `X-Storage-Upload-Expires` (срок, Unix-время в мс), `Cache-Control: no-store` |
| `DELETE` | Отмена, равносильна `CancelFileUpload`: `204` (отменена или уже закончилась неудачей), `409` (уже подтверждена), `404` |
| `OPTIONS` | Необязательно: предварительный запрос CORS браузера, без билета. Хранилище отвечает `204` для разрешённых источников страниц (`Origin`), иначе `403` |

Требования к `PUT`:

| Заголовок | Требование |
|---|---|
| `Content-Range` | `bytes s-e/size`, `e < size`. Не передаётся только для пустого файла: один `PUT` с пустым телом |
| `Content-Length` | `e - s + 1`, не больше `maxChunkSize`. Тело с `Transfer-Encoding: chunked` не принимается |
| `X-Storage-Chunk-Sha256` | Необязательно: SHA-256 куска, hex. При несовпадении кусок не записывается |

Порядок кусков задаёт смещение `o` — сколько байт ресурс уже принял:

- `s > o` — разрыв: `409` и `X-Storage-Upload-Offset: o`;
- `s ≤ o ≤ e` — записывается только часть после `o`;
- `e < o` — тело отбрасывается, ответ как на принятый кусок: повтор безопасен.

Параллельные `PUT` одной загрузки не допускаются (`409`).

| Ответ на `PUT` | Когда |
|---|---|
| `204` + `X-Storage-Upload-Offset` | Кусок принят, ожидается следующий |
| `201` | Последний кусок принят, сервер подтвердил загрузку. Повторный `PUT` после этого снова даёт `201` |
| `202` | Содержимое сохранено, подтверждение сервера ещё не пришло: итог — в `GetFileUploadStatus` или подписке |
| `400` | Неверный `Content-Range` или его `complete-length` не равен размеру загрузки; неверный `X-Storage-Chunk-Sha256` |
| `401` + `WWW-Authenticate: Bearer` + `X-Storage-Error` | Нет билета (`ticket-missing`), билет не принят (`ticket-invalid`) или истёк (`ticket-expired`) |
| `403` | Билет другой загрузки или операции |
| `404` | Загрузка неизвестна ресурсу |
| `409` | Разрыв перед куском (с `X-Storage-Upload-Offset`) или параллельная запись |
| `410` | Загрузка отменена, истекла или закончилась неудачей |
| `411` | Нет `Content-Length` или тело передаётся с `Transfer-Encoding: chunked` |
| `413` | Кусок больше `maxChunkSize` или выходит за размер загрузки |
| `422` + `X-Storage-Error: chunk-checksum` | SHA-256 куска не совпал; кусок не записан, его повторяют |
| `422` + `X-Storage-Error: file-checksum` | SHA-256 содержимого не совпал с заявленным; загрузка `Failed` |
| `503` + `Retry-After` + `X-Storage-Error: agent-read-only` | Ресурс временно не принимает загрузки |
| `507` | Нет места |

Ответы на `HEAD` и `DELETE` дают те же отказы `401`, `403`, `404`, `410`. Тело ответов `201` и `202` — JSON источника;
контракт его не задаёт, клиент ImtCore его не читает.

### 4.4 Продолжение после обрыва

| Ситуация | Действие клиента |
|---|---|
| Соединение оборвалось, ответа на кусок нет | `HEAD` и продолжить с `X-Storage-Upload-Offset`. Ресурс хранит принятые байты, в том числе часть оборванного куска |
| `409` с `X-Storage-Upload-Offset` | Продолжить с этого смещения |
| `401` или `403` | `RenewFileUploadTicket` и продолжить с того же смещения: принятое не теряется. Отказ `UploadExpired` — загрузка закрыта: итог в `GetFileUploadStatus`, она могла быть уже подтверждена |
| `503` + `X-Storage-Error: agent-read-only` | Повторить после паузы `Retry-After`. Другие адреса ведут к тому же ресурсу |
| `503` без `X-Storage-Error` | Ответил прокси на пути: следующий адрес из `alternativeUrls`, на нём `HEAD` |
| `404` или `410` | Узнать итог в `GetFileUploadStatus`: подтверждённая загрузка закончена, отменённая, истёкшая или неудавшаяся — нет, загружать заново через `BeginFileUpload` |
| Все байты переданы, ответа на последний кусок нет | `HEAD` показывает полный размер; итог — в `GetFileUploadStatus` |
| Соединение не устанавливается | Следующий адрес из `alternativeUrls` |
| Нет ответа на `BeginFileUpload` | Повторить `BeginFileUpload` с тем же `idempotencyKey` (раздел 4.2) |

### 4.5 `RenewFileUploadTicket`, `CancelFileUpload`, `GetFileUploadStatus`

Все три принимают `input: {uploadId}` и отвечают статусом из раздела 4.2 с сообщением.

| Операция | Результат |
|---|---|
| `RenewFileUploadTicket` (мутация) | `ticket`, `url`, `alternativeUrls`, `ticketExpiresAt`. Отказы: `NotFound`; `UploadExpired` — загрузка уже закрыта или истекла; `NoStorageAvailable` — до ресурса сейчас не дойти, загрузка остаётся открытой до своего срока |
| `CancelFileUpload` (мутация) | `Ok`, также для уже отменённой или неудавшейся загрузки; для подтверждённой — `InvalidRequest`. Ресурс узнаёт об отмене в течение секунд и затем отвечает `410` |
| `GetFileUploadStatus` (запрос) | `uploadId` (и при отказе), `uploadState`, `expiresAt` |

### 4.6 `OnFileUploadStateChanged`: состояние загрузки

Подписка `OnFileUploadStateChanged(input: FileUploadIdInput): FileUploadStateEvent!`. Событие: `uploadId`,
`uploadState`, `message` — причина, если загрузка закончилась неудачей.

- Источник сообщает о сменах состояния, о которых знает сам. Хранилище сообщает о конце загрузки: `Committed`,
  `Cancelled`, `Expired`, `Failed`.
- Текущее состояние при подписке не приходит, события не хранятся. Поэтому после подписки и после переподключения
  клиент спрашивает `GetFileUploadStatus`.
- Подписаться на чужую или неизвестную загрузку нельзя: отказ приходит сообщением `error`.

### 4.7 Состояния и сроки

```mermaid
stateDiagram-v2
    [*] --> Reserved: BeginFileUpload
    Reserved --> Receiving: первый кусок
    Receiving --> Committing: принят весь объём
    Committing --> Committed: сервер подтвердил
    Committing --> Failed: размер или SHA-256 не совпали
    Reserved --> Expired: срок или простой
    Receiving --> Expired: срок или простой
    Reserved --> Cancelled: CancelFileUpload или DELETE
    Receiving --> Cancelled: CancelFileUpload или DELETE
    Committed --> [*]
```

Новый файл, первая загрузка которого отменена, истекла или не прошла проверку, освобождает имя.

Сроки задаёт источник: срок загрузки (`expiresAt`) и срок билета (`ticketExpiresAt`); загрузка без новых байтов может
истечь раньше. В хранилище по умолчанию:

| Срок или размер | По умолчанию | Последствие |
|---|---|---|
| Билет | 1 ч | `401` с `ticket-expired`; `RenewFileUploadTicket` |
| Загрузка целиком | 24 ч | Загрузка `Expired` |
| Простой загрузки | 30 мин | Загрузка `Expired`; принятое удаляется |
| Подтверждение после последнего куска | 3 с | `202` вместо `201` |
| Рекомендованный кусок | 8 МиБ | — |
| Наибольший кусок | 16 МиБ | `413` |

## 5. Интерфейс C++

Для тех, кто пишет источник или вызывает контракт из C++.

### 5.1 `IFileSystemFolderCreator`

- `CreateFolder(path, folderPath, error)`: путь — как в разделе 3, `folderPath` — путь новой папки для контракта
  чтения.
- Папка — запись типа `FileSystemEntry::Type::Dir`. Содержимого у неё нет, поэтому она создаётся одним вызовом. У
  файла содержимое есть: файл пишется через `IFileUploadProvider` в два этапа, а содержимое идёт на ресурс загрузки.
  Ссылки и диски через контракт не создаются.
- Интерфейс отдельный от `IFileSystemStructureProvider`: тот только читает, а писать умеет не каждый источник. И
  отдельный от `IFileUploadProvider`: источник может создавать папки, не имея ресурса загрузки.
- `error` может дойти до клиента как есть. Внутренних подробностей в нём быть не должно: их источник пишет в журнал
  сам.

### 5.2 `IFileUploadProvider`

- `BeginUpload(request, upload, message)`, `RenewUploadTicket(uploadId, target, message)`,
  `CancelUpload(uploadId, message)`, `GetUploadStatus(uploadId, status, message)` возвращают `Status` — статус
  раздела 4.2. Пользователь — тот, что в контексте текущего запроса.
- `UploadRequest` соответствует входу `BeginFileUpload`, `UploadDescriptor` — дескриптору. Билет и адреса —
  `UploadTarget`: его же даёт `RenewUploadTicket`. Неизвестные сроки — невалидный `QDateTime`, отсутствие версий —
  `versionNumber` 0.
- `UploadRequest::idempotencyKey` источник обрабатывает по правилам раздела 4.2 и сам проверяет его длину.
  `UploadDescriptor::idempotencyKey` источник не заполняет: там ключ хранит `CFileUploader`, пока у загрузки нет
  `uploadId`.
- `message` — причина отказа для клиента, правило то же, что для `error` в 5.1.

### 5.3 `IFileUploadStateNotifier` и `IFileUploadStateListener`

- `AddUploadWatch(uploadId, listener, watchId, error)` находит загрузку пользователя текущего вызова (у публикатора —
  запроса подписки). Текущее состояние наблюдение не сообщает: кому оно нужно, спрашивает `GetUploadStatus` после
  `AddUploadWatch` и так ничего не пропускает.
- `RemoveUploadWatch(watchId)`: после возврата слушатель этого наблюдения больше не вызывается. Исключение —
  слушатель, который снимает своё же наблюдение изнутри своего вызова.
- `IFileUploadStateListener::OnFileUploadStateChanged(watchId, uploadId, state, message)` вызывается из любого потока.
- Имена методов отличаются от `IFileSystemChangeNotifier`: один источник может реализовать оба интерфейса.

### 5.4 Клиентские компоненты

- `CRemoteFileSystemStructureProviderComp` реализует `IFileSystemFolderCreator` и `IFileUploadProvider` для другого
  сервера, с теми же атрибутами и сессией, что для чтения. Отказ удалённого сервера вызывающий получает его статусом
  и сообщением. Ошибка GraphQL удалённого сервера (например, загрузки не поддерживаются) и недоступный сервер дают
  `InternalError`; если сервер недоступен, сообщение общее, а причина пишется в журнал. Без сессии запрос идёт с
  токеном клиента этого сервера. Если удалённый сервер отвечает на него `401`, `FileSystemUploadController` этого
  сервера возвращает ошибку запроса, а не `InternalError` в `status`, и сервлет отвечает клиенту `401`
  (`imtgql::CGqlRequestContextManager::ForwardedErrorScope`). С сессией `401` относится к токену сессии: сессия
  входит заново и запрос повторяется, а если отклонён и повтор, клиент получает `InternalError`.
- `imtrest::CFileUploader` выполняет второй этап. Без `uploadId` в дескрипторе он открывает загрузку сам: размер и,
  если его нет в запросе, SHA-256 берёт у локального файла. Затем передаёт куски, начиная со смещения, которое дал
  `HEAD`. Отклонённый билет меняет на новый (не больше `SetMaxTicketRenewals` раз за вызов, по умолчанию 3). Если
  источник не даёт билет, потому что загрузка закрыта, загрузчик спрашивает её состояние: загрузка могла быть уже
  подтверждена, а ответ на последний кусок — потеряться. При ошибке соединения или сервера, в том числе на `503` без
  `X-Storage-Error`, берёт следующий адрес; `503` с `agent-read-only` завершает вызов сразу. После `202` ждёт
  подтверждения через `GetUploadStatus` не дольше `SetCommitTimeout` (по умолчанию 60 с).
  - Повторов по времени нет: если адресов не осталось, вызов возвращает `Failed`, а загрузка остаётся открытой.
    Дескриптор после вызова говорит, что дальше. Если в нём есть `uploadId`, следующий вызов продолжит с того места, где
    остановился ресурс, в том числе после перезапуска приложения. Если `uploadId` нет, следующий вызов откроет новую
    загрузку.
  - Загрузку загрузчик открывает с `idempotencyKey`: ключом запроса или новым UUID. Пока у загрузки нет `uploadId`,
    ключ остаётся в дескрипторе. Если `BeginUpload` вернул `InternalError` (так удалённый источник сообщает и о
    потерянном ответе), вызов возвращает `Failed`, и следующий вызов с этим дескриптором получает загрузку, которую
    открыл потерянный ответ, а не `NameConflict`. Другой отказ загрузку не открывает, и ключ из дескриптора убирается.
    Вызывающий, который хранит свой ключ вместе с задачей, восстановит загрузку и без дескриптора, например после
    падения приложения.
  - Загрузку, которая не может закончиться (ресурс её потерял, нет места, файл не тот), загрузчик отменяет сам. Если до
    источника не дойти и отменить не удалось, загрузка остаётся в дескрипторе, и следующий вызов отменяет её снова.
    Если вызывающий отказался от открытой загрузки, он отменяет её через `CancelUpload`; иначе она занимает имя до
    своего срока.
  - Нужен статус отказа при открытии (например, `NameConflict` или `SameContent`)? Тогда вызывающий открывает
    загрузку сам через `BeginUpload` и передаёт загрузчику полученный дескриптор.
  - `Upload()` блокирует поток на всё время загрузки, поэтому его вызывают из рабочего потока. Подробности — в
    комментарии класса.

```cpp
// uploadProvider: imtfile::IFileUploadProvider, e.g. imtclientgql::CRemoteFileSystemStructureProviderComp
imtrest::CFileUploader uploader(uploadProvider);

imtfile::IFileUploadProvider::UploadRequest request;
request.path = QStringLiteral("/Releases/Windows/Product/1.1/setup.exe");
request.mimeType = QStringLiteral("application/octet-stream");

// Kept between the calls (also over a restart): a next call goes on with the same upload
imtfile::IFileUploadProvider::UploadDescriptor upload;

std::atomic<bool> isCanceled{false};	// Set from another thread to stop the upload; it stays open
QString error;
const imtrest::CFileUploader::Result result = uploader.Upload(
			QStringLiteral("C:/Build/setup.exe"),
			request,
			upload,
			isCanceled,
			[](qint64 sentBytes, qint64 totalBytes){
				// Called from the calling thread and from the thread of a request: never wait for the calling thread here
			},
			error);
if (result != imtrest::CFileUploader::Result::Completed){
	// 'error' tells why; with an upload ID in 'upload' the next call goes on from where the upload resource is
}
```

## 6. Настройка сервера

Компоненты сервера, который отдаёт контракт:

- `ImtServerGqlPck/FileSystemUploadController`
  - `FolderCreator` — источник папок; без него `CreateFileSystemFolder` отказывает;
  - `UploadProvider` — источник загрузок; без него операции загрузок отказывают ошибкой `Uploads are not supported`;
  - `CommandIds` — `CreateFileSystemFolder`, `BeginFileUpload`, `RenewFileUploadTicket`, `CancelFileUpload`,
    `GetFileUploadStatus`;
  - `CommandPermissions` и `PermissionChecker` — права на команды.

  Компонент добавляют в `GqlRequestHandler` компонента `GraphQLServlet`.
- `ImtServerGqlPck/FileSystemUploadPublisher`
  - `StateNotifier` — источник состояний загрузок;
  - `CommandIds` — `OnFileUploadStateChanged`;
  - `RequestManager`;
  - `ReadPermissions` — кто может подписаться.

  Компонент добавляют в `GqlSubscriberControllers` компонента `WebSocketServlet`.
- Источник — компонент продукта, который реализует интерфейсы раздела 5, или
  `ImtClientGqlPck/RemoteFileSystemStructureProvider` — другой сервер. Обычно это тот же компонент, что источник
  чтения: тогда пути записи и чтения совпадают.

Публикатор и обработчик записи независимы от компонентов чтения. Сервер может отдавать чтение без записи.

## 7. Примеры

Примеры — для bash или zsh, нужны `curl`, `jq` и `shasum` (в Linux — `sha256sum`). Токен — как в
[разделе 7.1 контракта чтения](FileSystemDownloadContract.ru.md#71-вход). Ответы сняты с работающего сервера;
идентификаторы, адреса и сроки — для примера.

```sh
GQL_URL=http://files.example.com:7000/MyProduct/graphql   # адрес GraphQL сервера
```

### 7.1 Папки

```sh
curl -sS "$GQL_URL" \
  -H 'Content-Type: application/json' \
  -H "x-authentication-token: $TOKEN" \
  --data '{
    "query": "mutation($input: CreateFileSystemFolderInput) { CreateFileSystemFolder(input: $input) { path } }",
    "variables": {"input": {"path": "/Builds"}}
  }'
```

```json
{"data":{"CreateFileSystemFolder":{"__typename":"CreateFileSystemFolderPayload","path":"/Builds"}}}
```

Вложенная папка — тем же запросом с путём `/Builds/1.0`. Отказы приходят в `errors`; ниже — ответы хранилища на
`/Builds/1.0` (второй раз), `/BUILDS`, `/Builds/a:b`, `/Missing/1.0`, `/` и `Builds/2.0`:

```json
{"errors":[{"extensions":{"type":"Warning"},"message":"NameConflict: the name '1.0' is taken in the folder","path":["CreateFileSystemFolder"]}]}
{"errors":[{"extensions":{"type":"Warning"},"message":"NameConflict: the owner has the name 'BUILDS' at the root already","path":["CreateFileSystemFolder"]}]}
{"errors":[{"extensions":{"type":"Warning"},"message":"The name contains the character ':', which is not allowed","path":["CreateFileSystemFolder"]}]}
{"errors":[{"extensions":{"type":"Warning"},"message":"The folder '/Missing' is not found","path":["CreateFileSystemFolder"]}]}
{"errors":[{"extensions":{"type":"Warning"},"message":"The path '/' is not valid","path":["CreateFileSystemFolder"]}]}
{"errors":[{"extensions":{"type":"Warning"},"message":"The path 'Builds/2.0' is not valid","path":["CreateFileSystemFolder"]}]}
```

### 7.2 Открытие загрузки

```sh
FILE=tool.zip
SIZE=$(wc -c < "$FILE" | tr -d ' ')
SHA256=$(shasum -a 256 "$FILE" | cut -d' ' -f1)
KEY=$(uuidgen | tr 'A-Z' 'a-z')   # ключ повтора: тот же запрос с ним отдаёт ту же загрузку

UPLOAD=$(jq -n --arg sha "$SHA256" --argjson size "$SIZE" --arg key "$KEY" '{
    query: "mutation($input: BeginFileUploadInput) { BeginFileUpload(input: $input) { status message upload { uploadId versionNumber ticket url alternativeUrls chunkSize maxChunkSize expiresAt ticketExpiresAt } } }",
    variables: {input: {path: "/Builds/1.0/tool.zip", size: $size, sha256: $sha, mimeType: "application/zip", idempotencyKey: $key}}
  }' | curl -sS "$GQL_URL" -H 'Content-Type: application/json' -H "x-authentication-token: $TOKEN" --data @-)

URL=$(jq -r '.data.BeginFileUpload.upload.url' <<<"$UPLOAD")
TICKET=$(jq -r '.data.BeginFileUpload.upload.ticket' <<<"$UPLOAD")
CHUNK=$(jq -r '.data.BeginFileUpload.upload.chunkSize' <<<"$UPLOAD")
UPLOAD_ID=$(jq -r '.data.BeginFileUpload.upload.uploadId' <<<"$UPLOAD")
```

```json
{
  "data": {
    "BeginFileUpload": {
      "__typename": "BeginFileUploadPayload",
      "status": "Ok",
      "upload": {
        "__typename": "FileUploadDescriptor",
        "chunkSize": 1048576,
        "expiresAt": "2026-12-10T09:24:06Z",
        "maxChunkSize": 16777216,
        "ticket": "…",
        "ticketExpiresAt": "2026-12-09T10:24:06Z",
        "uploadId": "4c514ea4-3fb9-4674-97b4-0740e93effa1",
        "url": "http://storage-1.example.com:7391/storage/v1/uploads/4c514ea4-3fb9-4674-97b4-0740e93effa1",
        "versionNumber": 1
      }
    }
  }
}
```

Если ответа нет, тот же запрос с тем же `KEY` (блок выше без строки `KEY=…`) отдаёт ту же загрузку: тот же
`uploadId`, новый `ticket`. Тот же ключ с другим `size` — отказ ниже; без ключа или с новым ключом — `NameConflict`:
имя уже занято этой загрузкой.

```json
{"data":{"BeginFileUpload":{"__typename":"BeginFileUploadPayload","message":"The idempotency key is of another upload of the user","status":"InvalidRequest"}}}
```

Отказ — в `status`: имя занято, папки нет, новая версия с тем же содержимым (`newVersion: true` без
`allowSameContent`):

```json
{"data":{"BeginFileUpload":{"__typename":"BeginFileUploadPayload","message":"NameConflict: the name 'tool.zip' is taken in the folder","status":"NameConflict"}}}
{"data":{"BeginFileUpload":{"__typename":"BeginFileUploadPayload","message":"The folder '/Missing' is not found","status":"NotFound"}}}
{"data":{"BeginFileUpload":{"__typename":"BeginFileUploadPayload","message":"SameContent: the content is the same as in the version 1","status":"SameContent"}}}
```

### 7.3 Передача содержимого

Цикл начинает со смещения, которое сообщает ресурс, поэтому он же продолжает прерванную загрузку:

```sh
offset_of() { tr -d '\r' < "$1" | awk -F': ' 'tolower($1) == "x-storage-upload-offset" {print $2}'; }

curl -sS -I -H "Authorization: Bearer $TICKET" "$URL" > headers.txt
OFFSET=$(offset_of headers.txt)

while [ "$OFFSET" -lt "$SIZE" ]; do
  END=$(( OFFSET + CHUNK < SIZE ? OFFSET + CHUNK - 1 : SIZE - 1 ))
  tail -c +$((OFFSET + 1)) "$FILE" | head -c $((END - OFFSET + 1)) > chunk.bin
  STATUS=$(curl -sS -D headers.txt -o result.json -w '%{http_code}' -X PUT "$URL" \
    -H "Authorization: Bearer $TICKET" \
    -H 'Content-Type: application/octet-stream' \
    -H "Content-Range: bytes $OFFSET-$END/$SIZE" \
    -H "X-Storage-Chunk-Sha256: $(shasum -a 256 chunk.bin | cut -d' ' -f1)" \
    --data-binary @chunk.bin)
  echo "bytes $OFFSET-$END/$SIZE: HTTP $STATUS"
  case "$STATUS" in 201|202|204|409) OFFSET=$(offset_of headers.txt) ;; *) break ;; esac
done
```

```
bytes 0-1048575/2621440: HTTP 204
bytes 1048576-2097151/2621440: HTTP 204
bytes 2097152-2621439/2621440: HTTP 201
```

Пустой файл — один `PUT` без `Content-Range`:

```sh
curl -sS -X PUT "$URL" -H "Authorization: Bearer $TICKET" -H 'Content-Type: application/octet-stream' -H 'Content-Length: 0'
```

Ответы ресурса на ошибки:

```
HEAD                               → 200, X-Storage-Upload-Offset: 0, X-Storage-Upload-Length: 2621440,
                                     X-Storage-Upload-Expires: 1796894646443, Cache-Control: no-store
PUT без Authorization              → 401, WWW-Authenticate: Bearer, X-Storage-Error: ticket-missing
PUT bytes 100-109 при принятых 0   → 409, X-Storage-Upload-Offset: 0
PUT с неверным Chunk-Sha256        → 422, X-Storage-Error: chunk-checksum, X-Storage-Upload-Offset: 0
```

После `201` файл виден в контракте чтения:

```json
{"data":{"GetFileSystemEntries":{"__typename":"GetFileSystemEntriesPayload","entries":[{"__typename":"FileSystemEntry","entryType":"File","lastModified":"2026-12-09T09:24:06Z","name":"tool.zip","path":"/Builds/1.0/tool.zip","size":2621440}],"hasMore":false,"parentPath":"/Builds","path":"/Builds/1.0","totalCount":1}}}
```

### 7.4 Состояние, продление, отмена

Продлевают и отменяют открытую загрузку. Здесь `UPLOAD_ID` — новая версия `tool.zip`, открытая как в разделе 7.2 с
`newVersion: true`:

```sh
gql_upload() {  # operation, selection
  jq -n --arg id "$UPLOAD_ID" --arg op "$1" --arg fields "$2" '{
      query: ("mutation($input: FileUploadIdInput) { " + $op + "(input: $input) { " + $fields + " } }"),
      variables: {input: {uploadId: $id}}
    }' | curl -sS "$GQL_URL" -H 'Content-Type: application/json' -H "x-authentication-token: $TOKEN" --data @-
}

gql_upload RenewFileUploadTicket 'status message ticket url alternativeUrls ticketExpiresAt'
gql_upload CancelFileUpload 'status message'
```

```json
{"data":{"RenewFileUploadTicket":{"__typename":"FileUploadTicketPayload","status":"Ok","ticket":"…","ticketExpiresAt":"2026-12-09T10:24:06Z","url":"http://storage-2.example.com:7391/storage/v1/uploads/9bb7602b-cad2-4b8b-a567-dc71c57374d4"}}}
{"data":{"CancelFileUpload":{"__typename":"CancelFileUploadPayload","status":"Ok"}}}
```

Повторная отмена — `Ok` с сообщением, отмена подтверждённой загрузки (первой загрузки `tool.zip`) — отказ:

```json
{"data":{"CancelFileUpload":{"__typename":"CancelFileUploadPayload","message":"The upload is Cancelled","status":"Ok"}}}
{"data":{"CancelFileUpload":{"__typename":"CancelFileUploadPayload","message":"The upload is Committed","status":"InvalidRequest"}}}
```

Состояние — запросом `query`; ниже ответы для подтверждённой загрузки и для неизвестной:

```sh
jq -n --arg id "$UPLOAD_ID" '{
    query: "query($input: FileUploadIdInput) { GetFileUploadStatus(input: $input) { status message uploadId uploadState expiresAt } }",
    variables: {input: {uploadId: $id}}
  }' | curl -sS "$GQL_URL" -H 'Content-Type: application/json' -H "x-authentication-token: $TOKEN" --data @-
```

```json
{"data":{"GetFileUploadStatus":{"__typename":"FileUploadStatusPayload","expiresAt":"2026-12-10T09:24:06Z","status":"Ok","uploadId":"4c514ea4-3fb9-4674-97b4-0740e93effa1","uploadState":"Committed"}}}
{"data":{"GetFileUploadStatus":{"__typename":"FileUploadStatusPayload","message":"The upload '00000000-0000-0000-0000-000000000000' is not found","status":"NotFound","uploadId":"00000000-0000-0000-0000-000000000000"}}}
```

### 7.5 Подписка

Скрипт [раздела 7.7 контракта чтения](FileSystemDownloadContract.ru.md#77-подписка) с запросом
`subscription { OnFileUploadStateChanged(input: {uploadId: "…"}) { uploadId uploadState message } }`. Подписка открыта,
затем передан последний кусок:

```
{"type":"connection_ack","payload":{"connectionTimeoutMs":300000}}
{"type":"start_ack","id":"1"}
{"type":"data","id":"1","payload":{"data":{"OnFileUploadStateChanged":{"__typename":"FileUploadStateEvent","uploadId":"917bb048-1763-426e-aace-08663645884a","uploadState":"Committed"}}}}
{"type":"ka"}
```

Подписка на неизвестную загрузку:

```
{"id":"1","payload":[{"extensions":{"type":"Warning"},"message":"The upload '00000000-0000-0000-0000-000000000000' is not found"}],"type":"error"}
```

## 8. Ограничения и связь с контрактом чтения

- Контракт создаёт папки и загружает файлы. Переименования, перемещения и удаления в нём нет.
- Новая версия загружается только для файла, который виден в контракте чтения. Файл, первая загрузка которого не
  закончена, недоступен ни для чтения, ни для новой версии.
- Свойства файла, которых нет в контракте (метки, собственные права, политики версий), источник задаёт по умолчанию.
- Папка видна в контракте чтения сразу после создания, файл — после подтверждения загрузки. Подписчики
  `OnFileSystemChanged` на его папку получают событие.
- Пути в контракте чтения сравниваются посимвольно, а имена хранилища уникальны без учёта регистра. Поэтому при папке
  `Builds` путь `/builds` не найдётся, а создать `builds` рядом с `Builds` нельзя.
- Адреса дескриптора ведут к одному ресурсу загрузки, на который выписан билет. Другой ресурс — только через новую
  загрузку.
- Проверка сертификата ресурса загрузки по отпечатку в контракт не входит, как и для ссылок контракта чтения.
- Тексты отказов зависят от источника; ответы в примерах сняты с хранилища.
