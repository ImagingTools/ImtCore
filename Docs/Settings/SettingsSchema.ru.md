# Настройки по схеме (imtsettings): инструкция для разработчиков

Статус: **прототип**. Ветка `feature/settings-schema-prototype` в ImtCore, Puma и Агентино.
Пример подключения — Puma: группы Ldap, Sessions, Security (SignIn, PasswordPolicy, RequestLimit, флаг
SecurityAudit) и пароль БД.

Документ для разработчиков приложений на ImtCore (серверов и их конфигураторов), которые хотят описать
часть настроек схемой, а не ParamSet в ACC, и для разработчиков Агентино.

## Содержание

1. [Зачем это нужно](#1-зачем-это-нужно)
2. [Как это работает](#2-как-это-работает)
3. [Подключение по шагам](#3-подключение-по-шагам)
4. [Формат схемы](#4-формат-схемы)
5. [Файл значений](#5-файл-значений)
6. [Компоненты и ACC](#6-компоненты-и-acc)
7. [CMake](#7-cmake)
8. [Пароли и хранилище секретов](#8-пароли-и-хранилище-секретов)
9. [Переход со старого XML и откат](#9-переход-со-старого-xml-и-откат)
10. [Агентино](#10-агентино)
11. [Изменение схемы в новой версии](#11-изменение-схемы-в-новой-версии)
12. [Проверка](#12-проверка)
13. [Сообщения и их причины](#13-сообщения-и-их-причины)
14. [Ограничения прототипа](#14-ограничения-прототипа)

---

## 1. Зачем это нужно

Обычные настройки приложения — это ParamSet в ACC, который `FileAutoPersistence` сериализует в XML. Прочитать
или изменить такие настройки может только код самого приложения или его конфигуратор. Поэтому Агентино, чтобы
показать и сохранить настройки сервиса, запускает конфигуратор (`--settings-export` / `--settings-import`).

Настройки по схеме описываются файлом `schema.json`. Он лежит в архиве `<бинарник>.settingsResources.zip` рядом с
бинарником, вместе с модулем `SettingsModel.js` из ImtCore. Этот модуль читает и пишет файл значений (JSON),
проверяет значения и строит GUI-представление. Его выполняют все участники:

- само приложение (компонент `ScriptedSettings`, движок QJSEngine);
- его конфигуратор (тот же компонент, так как конфигуратор включает ACC настроек приложения);
- агент Агентино — без запуска конфигуратора.

Все трое работают одним кодом той версии приложения, которая установлена, поэтому формат файла не расходится.

## 2. Как это работает

```
 <бинарник>.settingsResources.zip
   settings/schema.json        — описание параметров (пишет разработчик)
   settings/SettingsModel.js   — чтение, запись, проверка (из ImtCore)
          │
          ├── приложение и конфигуратор: ScriptedSettings ──► адаптеры в ACC (ScriptedNumericParam,
          │                                                     ScriptedEnableableParam, ScriptedTextParam,
          │                                                     ScriptedTracingConfiguration, ScriptedSelectionParam,
          │                                                     ScriptedFileNameParam)
          │                                                     └─► код приложения (INumericValue, IEnableableParam,
          │                                                         ITextParam, ITracingConfiguration,
          │                                                         ISelectionParam, IFileNameParam)
          └── агент Агентино: CServiceControllerComp (GetServiceConfigurator / Save)

 <папка данных>/<file из схемы>          — значения, JSON (мастер)
 <папка данных>/<legacyFile из схемы>    — старый XML: источник при первом запуске, копия для отката
 хранилище секретов из схемы             — пароли
```

- **Чтение.** При первом обращении к настройкам `ScriptedSettings` читает JSON. Если JSON нет, значения берутся
  один раз из старого XML (`legacyPath` параметров) или из умолчаний схемы, и JSON сразу записывается. Если
  JSON есть, но в нём нет параметра с `legacyPath` (параметр новый в этой версии схемы), его значение так же
  один раз дописывается из XML (раздел 9).
- **Запись.** Каждое изменение значения сразу записывается в JSON целиком, через временный файл. Отдельного
  сохранения по таймеру или при завершении нет: значения в памяти всегда совпадают с файлом.
- **Чужие изменения.** Если файл меняет другой процесс (агент, администратор), приложение перечитывает его само.
  Адаптеры и код получают обычные уведомления ACF (`istd::IChangeable`).
- **Своё изменение после чужого.** Перед записью значения `SetValue` сам читает файл, если тот изменился.
  Поэтому правка другого процесса, которую приложение ещё не перечитало, не теряется, а его наблюдатели получают
  уведомление о ней до записи нового значения.
- **Первый запуск.** Если папки настроек ещё нет, приложение начинает следить за ней, как только запишет первый
  JSON.
- **Чтение после изменения папки.** Файл читается не сразу, а когда его папка 200 мс не менялась, но не позже
  1 с после первого изменения. Windows не заменяет файл, пока он открыт у другого процесса. Писатель через
  временный файл (QSaveFile, агент) меняет папку перед каждой попыткой. Если читать сразу, файл оказывается
  открытым как раз в момент замены, и все попытки писателя получают «Отказано в доступе».
- **Файл занят или записан не до конца.** Если файл не удалось открыть или разобрать (его в этот момент пишет
  другой процесс, редактор пишет его на месте), чтение повторяется каждые 100 мс в течение 2 с, без блокировки
  цикла событий. Ошибка пишется в журнал, только когда попытки кончились. Пока файл не читается, изменения
  значений отклоняются: значения в памяти не записываются поверх чужой правки. Если не удалось прочитать
  старый XML при переносе, JSON с умолчаниями не создаётся: значения XML не теряются.

## 3. Подключение по шагам

1. Написать схему: `Partitura/<Пакет>.arp/<Приложение>Settings.schema.json` (раздел 4).
2. В ACC настроек добавить элемент `ImtSettingsPck/ScriptedSettings` и экспортировать его (раздел 6).
3. Параметры, которые нужны коду через ACC, заменить адаптерами `ImtSettingsPck/ScriptedNumericParam`,
   `ScriptedEnableableParam`, `ScriptedTextParam`, `ScriptedSelectionParam`, `ScriptedTracingConfiguration` или
   `ScriptedFileNameParam` с `Path` из схемы. Пределы в ACC больше не нужны — они в
   схеме; умолчание в ACC остаётся только на случай недоступной схемы.
4. В CMake сервера добавить `SETTINGS_SCHEMA` в `imt_add_settings_resources(...)` и `ImtCore::imtsettings` во
   все цели, ACC которых включает ACC настроек: сервер, его тестовые варианты, конфигуратор, плагины (раздел 7).
5. Для переноса старых значений указать `legacyFile` и `legacyPath` (раздел 9).
6. Для паролей указать `secretStore` и параметры типа `password` (раздел 8).
7. Проверить по разделу 12.

## 4. Формат схемы

### 4.1. Верхний уровень

```json
{
	"schemaVersion": 1,
	"file": "Puma/Puma Server/PumaServerSettings.json",
	"legacyFile": "Puma/Puma Server/PumaServerSettings.xml",
	"secretStore": {
		"storeFile": "Secrets/secrets.json",
		"masterKeyFile": "Keys/master.key"
	},
	"parameters": [ ... ]
}
```

| Поле | Обязательно | Значение |
|---|---|---|
| `schemaVersion` | да | Версия формата схемы, сейчас только `1`. Другую версию `SettingsModel.js` отклоняет |
| `file` | да | Файл значений |
| `legacyFile` | для переноса и для Агентино | Старый XML (сериализация `FileAutoPersistence`). Значения из него берутся один раз, когда JSON ещё нет. Агенту путь нужен ещё и для поиска папки данных сервиса (раздел 10) |
| `secretStore` | если есть `password` | Файлы хранилища секретов, которым пользуется приложение |
| `parameters` | да | Дерево параметров |

Все пути относительны папки данных приложения: атрибут `DataLocation` компонента `ScriptedSettings`, обычно
`CompanyDataLocation` (`C:\Users\Public\ImagingTools` на Windows). Пути должны совпадать с теми, которыми
пользуется само приложение: `legacyFile` — с `DefaultPath` его `FileAutoPersistence`, `secretStore` — с путями его
хранилища секретов.

### 4.2. Узлы

Каждый узел: `id` (обязательно), `name` и `description` — их пользователь видит в GUI Агентино, `type` и поля
типа.

| `type` | Поля | Хранится | В GUI |
|---|---|---|---|
| `group` | `parameters` — вложенные узлы | — | группа (ParamsSet) |
| `integer` | `default`, `min`, `max` | JSON | ConstrainedIntegerParam, если заданы `min` и `max`, иначе IntegerParam |
| `boolean` | `default` | JSON | EnableableParam |
| `text` | `default` | JSON | TextParam |
| `enum` | `options` — варианты, `default` — `id` варианта | JSON, `id` варианта | SelectionParam |
| `password` | `secret` — имя секрета в хранилище | хранилище секретов, в JSON никогда | PasswordParam |
| `path` | `pathType`, `default`, `allowEmpty`, `allowAbsolute`, `allowNetwork` | JSON, путь с `/` | FileNameParam |
| `schedule` | `default` — `{"startTime", "interval"}`, `maxInterval` | JSON, объект `{"startTime", "interval"}` | SchedulerParam |

У любого узла со значением может быть `legacyPath` — путь параметра в старом XML, и `legacyAttribute` — атрибут
в XML, если он не обычный для типа (раздел 9). Если значение лежит не в атрибуте параметра, а в элементе внутри
него (так пишет `CServerConnectionInterfaceParam`), `legacyElement` задаёт путь имён элементов внутри параметра. У
последнего элемента можно задать условие на атрибут: `"Host"` — текст элемента `<Host>`,
`"Interfaces/Interface[Protocol=http]"` с `legacyAttribute` `"Port"` — атрибут `Port` элемента
`<Interface Protocol="http" Port="7788"/>`. Элементы вложенных параметров (`<Parameters>` внутри) не учитываются.

**`restart`.** `"restart": true` у узла со значением: приложение берёт новое значение только при запуске
(например, читает его один раз). Работающий сервис Агентино ради такого параметра перезапускает, остальные
параметры схемы сохраняет без перезапуска (раздел 10). По умолчанию `false`: адаптеры схемы читают значение при
каждом обращении и сообщают об изменении. Признак нужен, если потребитель копирует значение при создании или
не наблюдает за ним; у Puma так у паролей БД и ключа SSL (секрет, записанный другим процессом, без уведомления).

**`replacesDefaults`.** Прежние умолчания узла со значением, если в новой версии схемы `default` изменён:
`"default": 28800, "replacesDefaults": [86400]`. Файл настроек хранит все значения, в том числе нетронутые
умолчания, поэтому без этого атрибута новый `default` до установленных сервисов не дошёл бы (раздел 11). При
чтении значение, равное одному из прежних умолчаний, заменяется текущим: и из JSON, и из старого XML. Сравниваются
значения в том виде, в каком их хранит JSON (путь относительно папки данных с `/`, время расписания
`yyyy-MM-ddTHH:mm`, ключи расписания в любом порядке). Приложение и конфигуратор после такой замены сразу
перезаписывают JSON и пишут в журнал «The defaults of … changed in this version», аудит настроек при запуске сервера
сообщает об изменении групп; агент Агентино показывает новые значения, файл не пишет. Значение, которое
пользователь сознательно выбрал равным прежнему умолчанию, тоже заменится: отличить его нельзя, как и в ACC-версии.
Схему с `replacesDefaults` у пароля, не списком, со значением не того типа или с текущим умолчанием в списке
модуль не принимает. Значение вне нынешних пределов или вариантов в списке допустимо: файл ещё может его хранить.

**`requiredWhen`.** Путь булева параметра (`"SslConfiguration/EnableSsl"`) у узла `text` или `path`: пока этот
параметр включён, значение не может быть пустым (у Puma так пути сертификата и ключа SSL). Правку, после которой
значение пустое, а прежде не было, модуль отклоняет с сообщением «Local Certificate / File path: needed while 'Enable
SSL' is on» — так Service Settings Агентино не сохранит включённый SSL без файлов. Если значение было пустым и до
правки, другие параметры менять можно: иначе неполные настройки нельзя было бы исправлять по частям. Файл с таким
значением читается как есть, с предупреждением в журнале («…/FilePath: empty while SslConfiguration/EnableSsl is
on»): его могли записать вручную или по одному значению (конфигуратор, адаптеры приложения), а приложение само
знает, чего ему не хватает. Схему, где `requiredWhen` не путь булева параметра или стоит не у текста и не у пути,
модуль не принимает. Есть ли файл и читается ли он, модуль не проверяет.

**Варианты `enum`.** Каждый вариант: `id` (обязательно, уникален в узле), `name` и `description` для GUI,
`value` — число для адаптера приложения (у уровня трассировки — сам уровень). В JSON хранится `id`, а не
`value`: так файл читается человеком, а числа можно поменять в новой версии. В GUI вариант выбирается по
индексу (`selectedIndex` у SelectionParam), агент переводит индекс в `id`.

```json
{
	"id": "TracingLevel",
	"name": "Tracing level",
	"type": "enum",
	"default": "off",
	"legacyPath": "Log/TracingLevel",
	"legacyAttribute": "TracingLevel",
	"options": [
		{"id": "off", "name": "Off", "value": -1},
		{"id": "operations", "name": "Main operations", "value": 0},
		{"id": "steps", "name": "Detailed steps", "value": 1},
		{"id": "details", "name": "All details", "value": 2}
	]
}
```

**Пути к файлам и папкам (`path`).**

```json
{
	"id": "BackupFolder",
	"name": "Backup folder",
	"type": "path",
	"pathType": "directory",
	"default": "Puma/Puma Server/Backups",
	"allowAbsolute": true,
	"legacyPath": "Backup/BackupFolder"
}
```

| Поле | Значение |
|---|---|
| `pathType` | `file` (по умолчанию) или `directory`. Передаётся в GUI (`pathType` у FileNameParam: 1 или 2), существование пути не проверяется |
| `default` | Путь относительно папки данных или абсолютный. Обязателен, если нет `allowEmpty` |
| `allowEmpty` | Пустой путь допустим (по умолчанию `false`) |
| `allowAbsolute` | Допустим путь вне папки данных на локальном диске (по умолчанию `false`) |
| `allowNetwork` | Допустим сетевой путь `\\server\share\...` (по умолчанию `false`) |

- **Хранение.** Путь внутри папки данных (атрибут `DataLocation`, раздел 6.1) хранится относительно неё:
  `Puma/Puma Server/Backups`, сама папка — `.`. Любой другой путь хранится абсолютным: `D:/Backups`,
  `//server/share/Backups`. Разделитель всегда `/`. Из пути убираются `.`, `..` и повторные `/`. Буква диска
  переводится в верхний регистр.
- **Сравнение с папкой данных.** Пути с буквой диска и сетевые сравниваются без учёта регистра (Windows), пути от
  `/` — с учётом (Linux). Поэтому `c:\users\public\imagingtools\Backups` хранится как `Backups`.
- **Отклоняются:**
  - относительный путь, выходящий из папки данных через `..`, если нет `allowAbsolute`; с ним такой путь хранится
    абсолютным;
  - путь вне папки данных без `allowAbsolute`;
  - сетевой путь без `allowNetwork`, неполный сетевой путь (`\\server`);
  - путь от текущей папки диска (`C:Backups`) и путь выше корня (`C:/../Backups`);
  - символы `<>:"|?*` и управляющие символы в именах;
  - пустой путь без `allowEmpty`.
- **В GUI** — FileNameParam с абсолютным путём, как его показывает конфигуратор. Принятый от GUI абсолютный путь
  внутри папки данных снова хранится относительным.
- **Папка данных** приходит модулю от хоста: `ScriptedSettings` передаёт свой `DataLocation`, агент — папку
  данных сервиса (раздел 10). Без неё абсолютные пути не переводятся в относительные, а GUI показывает путь, как
  он хранится.

**Расписание (`schedule`).** Время старта и интервал целиком, как `imtapp::ISchedulerParams` (резервное
копирование базы `CDatabaseAutomaticBackupComp`).

```json
{
	"id": "SchedulerParams",
	"name": "Scheduler",
	"type": "schedule",
	"default": {"startTime": "2020-01-01T04:00", "interval": 86400},
	"legacyPath": "Backup/SchedulerParams"
}
```

| Поле | Значение |
|---|---|
| `default` | `startTime` — `yyyy-MM-ddTHH:mm` или `dd-MM-yyyy HH:mm`, `interval` — секунды, `0` — выключено |
| `maxInterval` | Необязательно. Наибольший интервал в секундах |

- **Хранение.** В JSON `{"startTime": "2020-01-01T04:00", "interval": 86400}`: время до минуты, без часового
  пояса (местное время машины, как у `CSchedulerParams`). Пустое `startTime` допустимо только при интервале `0`.
- **Отклоняются:** интервал не целый или отрицательный, больше `maxInterval`, интервал без времени старта,
  время не в одном из двух форматов или несуществующая дата (`29-02-2021`).
- **В GUI** — SchedulerParam со временем в формате `dd-MM-yyyy HH:mm`, как его даёт контроллер представления
  расписания. Принятое от GUI время снова хранится как `yyyy-MM-ddTHH:mm`. Время и интервал всегда
  применяются вместе: отказ схемы не оставляет половину изменения.

**Путь параметра** складывается из `id` по дереву через `/`: `Sessions/SessionLifetime`. По нему к параметру
обращаются адаптеры (`Path`) и код (`IScriptedSettings`). `id` должны быть уникальны в пределах группы.

**Умолчания.** Если у `integer` нет `default`, умолчание — `min`, а без `min` — `0`. У `boolean` — `false`, у
`text` — пустая строка, у `enum` — первый вариант. У `path` без `default` умолчание — пустой путь, и тогда нужен
`allowEmpty`. У `schedule` — выключенное расписание без времени старта.

**Проверка при загрузке и при сборке.** `ScriptedSettings` и агент при загрузке схемы вызывают `describe` из
`SettingsModel.js`, сборка архива settingsResources — тоже (раздел 7). Он проверяет дерево узлов: у каждого `id`
непуст, без `/` и не повторяется в группе, `type` — один из известных, у группы `parameters` — список, у пароля
есть `secret`, а у схемы с паролями — `secretStore` с `storeFile` и `masterKeyFile`. У `integer` `min`, `max` и
`default` целые, `min` не больше `max`, умолчание в пределах; у `boolean` и `text` `default` своего типа. У
`enum` — что варианты есть, их `id` непусты и уникальны, а `default` — один из вариантов. У `path` — что
`pathType` равен `file` или `directory`, а `default` допустим по правилам узла. У `schedule` — что
`maxInterval` целое неотрицательное, а `default` допустим. И ещё `restart`, `replacesDefaults` и
`requiredWhen`. Ошибка в схеме делает настройки недоступными (раздел 13), а при сборке останавливает её.

Для параметров, которые показываются в конфигураторе через адаптер `ScriptedNumericParam`, задавайте у `integer`
и `min`, и `max`: контроллер представления ConstrainedIntegerParam без пределов параметр не покажет.

### 4.3. Пример (Puma)

```json
{
	"id": "Sessions",
	"name": "Sessions",
	"type": "group",
	"parameters": [
		{
			"id": "SessionLifetime",
			"name": "Session lifetime (s)",
			"description": "Seconds a session lives after its last refresh; then the user signs in again",
			"type": "integer",
			"default": 86400,
			"min": 1,
			"max": 31536000,
			"legacyPath": "Sessions/SessionLifetime"
		}
	]
}
```

Полная схема: `Puma/Partitura/PumaVoce.arp/PumaSettings.schema.json`.

## 5. Файл значений

```json
{
	"formatVersion": 1,
	"values": {
		"Sessions": {
			"AccessTokenLifetime": 3600,
			"SessionLifetime": 86400
		}
	}
}
```

- В файл попадают все параметры схемы, кроме паролей, — и изменённые, и со значением по умолчанию.
- Ключи, которых нет в схеме, при чтении пропускаются и при следующей записи исчезают.
- Файл можно править вручную. Работающее приложение перечитает его само.

**Правила чтения** (`load` в `SettingsModel.js`):

| Ситуация | Результат |
|---|---|
| Файла нет | Значения из `legacyFile` по `legacyPath`, иначе умолчания; файл сразу записывается |
| Параметра нет в файле | Значение из `legacyFile` по `legacyPath`, если XML есть, и файл сразу записывается; иначе умолчание схемы |
| Значение не того типа или вне пределов | Умолчание схемы и предупреждение в лог |
| Файл — не JSON или не объект | Ошибка: настройки не меняются |
| `formatVersion` больше поддерживаемого | Ошибка: файл не читается наугад |

## 6. Компоненты и ACC

Пакет `ImtSettingsPck` (ImtCore, `Impl/ImtSettingsPck`), библиотека `imtsettings` (`Include/imtsettings`).
Адаптеры соединений — в `imtcom` и `imtdb` (раздел 6.11).

**Уведомления.** Все адаптеры наследуют `CScriptedParamCompBase`. Изменение настроек адаптер передаёт своим
наблюдателям, только если значение его параметра (или группы) отличается от того, о котором он уведомил в последний
раз. Поэтому изменение, например, срока жизни сессии не доходит до наблюдателей базы данных и сервера. Чтение
значения уведомлением не считается: если наблюдатель одного адаптера прочитал другой адаптер раньше, чем тот узнал об
изменении настроек, другой адаптер всё равно уведомит своих. Значение
адаптер читает уже при подключении к настройкам (ACF вызывает `OnUpdate` нового наблюдателя). Наследник узнаёт о
новом значении в `OnSettingsValueChanged` до уведомления своих наблюдателей; `GetSettingsValueAt` и
`SetSettingsValueAt` читают и пишут параметр внутри группы адаптера.

### 6.1. ScriptedSettings

Настройки по схеме приложения, интерфейсы `imtsettings::IScriptedSettings` и `istd::IChangeable`.

| Атрибут | Значение |
|---|---|
| `DataLocation` | Папка, от которой отсчитываются пути схемы (`ifile::IFileNameParam`), обычно `CompanyDataLocation` |
| `ArchivePath` | Необязательно. Архив абсолютно или относительно папки exe. По умолчанию — свой `<exe>.settingsResources.zip` |
| `FindArchiveInFolder` | Без своего архива взять архив со схемой из папки exe (по умолчанию `false`): сначала архивы, у которых рядом есть exe их приложения, а если таких нет — все. Из нескольких берётся первый по имени, в журнал пишется предупреждение; выбрать другой можно параметром `--settings-service <exe>`. Так конфигуратор в пакете одного сервера берёт архив этого сервера, даже если в пакет попали архивы других серверов папки сборки. Включают только у конфигуратора: сервер с этим флагом взял бы архив другого сервера папки, например тестовый сервер — архив рабочего, и работал бы с его файлом |
| `LegacyFilePath` | Необязательно. XML старой сериализации приложения относительно `DataLocation` вместо `legacyFile` схемы. Тогда файл значений — файл того же имени с расширением `.json` в той же папке. У Puma сюда приходит тот же экспорт `SettingsFilePath`, что у `FileAutoPersistence`, поэтому у каждого сервера свой JSON рядом со своим XML |
| `AutoReload` | Перечитывать файл, если его изменил другой процесс (по умолчанию `true`) |
| `FromCommandLine` | Взять старый XML и архив из командной строки, если они там заданы (по умолчанию `false`). Включают только у конфигуратора (раздел 6.7) |
| `Log` | Лог для сообщений раздела 13 |

Загрузка отложена до первого обращения: компоненты создаются раньше QCoreApplication, а QJSEngine без него не
работает. Поэтому JSON создаётся, когда приложение впервые читает параметр схемы, а не в момент запуска.

У основного сервера `LegacyFilePath` должен совпадать с `legacyFile` схемы: Агентино ищет файл значений по
`file` схемы (раздел 10). Другой путь нужен тестовым и прочим серверам с той же схемой: у Puma
PumaServerPgTest и PumaServerSlTest пишут `PumaServerPgTestSettings.json` и `PumaServerSlTestSettings.json`.

Пример из `PumaSettings.acc`:

```xml
<Element Id="ScriptedSettings" PackageId="ImtSettingsPck" ComponentId="ScriptedSettings">
    <Data IsEnabled="true" Flags="0">
        <AttributeInfoMap>
            <AttributeInfo Id="AutoReload" Type="Boolean" ExportId="">
                <Data IsEnabled="true" Value="true"/>
            </AttributeInfo>
            <AttributeInfo Id="DataLocation" Type="Reference" ExportId="">
                <Data IsEnabled="true" Value="CompanyDataLocation"/>
            </AttributeInfo>
            <AttributeInfo Id="FindArchiveInFolder" Type="Boolean" ExportId="FindSettingsResourcesInFolder">
                <Data IsEnabled="true" Value="false"/>
            </AttributeInfo>
            <AttributeInfo Id="LegacyFilePath" Type="String" ExportId="SettingsFilePath">
                <Data IsEnabled="true" Value="Puma/Puma Server/PumaServerSettings.xml"/>
            </AttributeInfo>
            <AttributeInfo Id="Log" Type="Reference" ExportId="Log">
                <Data IsEnabled="false"/>
            </AttributeInfo>
        </AttributeInfoMap>
    </Data>
</Element>
...
<Component ExportedId="ScriptedSettings" ComponentId="ScriptedSettings"/>
```

Конфигуратор включает поиск архива у своего экземпляра настроек (`PumaServerConfigurator.acc`, элемент
`PumaSettings`): `FindSettingsResourcesInFolder` = `true`. Агент сообщает конфигуратору сервис (раздел 6.7).
Тогда архив берётся у сервиса, а поиск в папке нужен, только если конфигуратор запущен сам по себе.

### 6.2. ScriptedNumericParam

Числовой параметр схемы как `imeas::INumericValue` (одно значение) с пределами из схемы: для кода приложения и для
контроллеров представления конфигуратора (ConstrainedIntegerParam).

| Атрибут | Значение |
|---|---|
| `Settings` | Ссылка на `ScriptedSettings` |
| `Path` | Путь параметра в схеме, например `Sessions/SessionLifetime` |
| `DefaultValue` | Значение, если настройки недоступны (например, нет архива) |

- `SetValues` записывает значение через `ScriptedSettings`: с проверкой и сразу в JSON. Значение вне пределов
  отклоняется.
- Изменения настроек (в том числе из файла) передаются наблюдателям адаптера.
- В XML старой сериализации адаптер пишет копию значения в тег `Text`, при чтении этот тег игнорирует (раздел 9).

Пример из `PumaSessionSettings.acc` (было `ImtCorePck/TextStoredNumericParam` с `Values` и `Constraints`):

```xml
<Element Id="SessionLifetime" PackageId="ImtSettingsPck" ComponentId="ScriptedNumericParam">
    <Data IsEnabled="true" Flags="0">
        <AttributeInfoMap>
            <AttributeInfo Id="DefaultValue" Type="Real" ExportId="">
                <Data IsEnabled="true" Value="86400"/>
            </AttributeInfo>
            <AttributeInfo Id="Path" Type="Id" ExportId="">
                <Data IsEnabled="true" Value="Sessions/SessionLifetime"/>
            </AttributeInfo>
            <AttributeInfo Id="Settings" Type="Reference" ExportId="ScriptedSettings">
                <Data IsEnabled="false"/>
            </AttributeInfo>
        </AttributeInfoMap>
    </Data>
</Element>
```

Композит, в котором лежат адаптеры (у Puma — `Sessions`, `ComposedParamsSet`), остаётся в ACC. Его имена и
описания параметров показывает GUI самого конфигуратора, а Агентино берёт имена из схемы. Держите их одинаковыми.

Если композит вложен в другой композит, ссылку на `ScriptedSettings` пробрасывают через каждый уровень. Так у
Puma сделана политика паролей (`Security/PasswordPolicy/MinPasswordLength` и ещё три параметра):

- `PumaPasswordPolicySettings.acc`: у адаптеров атрибут `Settings` экспортирован как `ScriptedSettings`;
- `PumaSecuritySettings.acc`: у элемента `PasswordPolicy` атрибут `ScriptedSettings` экспортирован дальше под
  тем же именем (`ExportId="ScriptedSettings"`, без значения);
- `PumaSettings.acc`: у элемента `Security` атрибут `ScriptedSettings` ссылается на элемент `ScriptedSettings`.

В схеме этому соответствуют вложенные группы `Security` → `PasswordPolicy`. Конфигуратор и Агентино
объединяют их с остальными подгруппами `Security` (SignIn, RequestLimit, SecurityAudit), которые остаются в ACC.

### 6.3. ScriptedEnableableParam и ScriptedTextParam

Параметр `boolean` как `iprm::IEnableableParam` и параметр `text` как `iprm::ITextParam`: замена
`EnableableParam` / `ThreadSafeEnableableParam` и `TextParam` / `ThreadSafeTextParam`. Контроллеры
представления конфигуратора показывают их как раньше (EnableableParam, TextParam).

| Атрибут | Значение |
|---|---|
| `Settings` | Ссылка на `ScriptedSettings` |
| `Path` | Путь параметра в схеме, например `Ldap/LdapEnabled` |
| `DefaultEnabled` / `DefaultText` | Значение, если настройки недоступны (например, нет архива) |

- Имена атрибутов умолчания те же, что у прежних компонентов. При замене атрибут переносят вместе с его
  экспортом (у Puma — `DefaultRequestRateLimitEnabled`, `DefaultMfaRequiredForAdministrators`).
- `SetEnabled` / `SetText` пишут значение через `ScriptedSettings`, неизменённое значение файл не трогает.
- Потокобезопасны: значение читается из `ScriptedSettings` под его блокировкой, отдельный ThreadSafe-вариант не
  нужен.
- В XML старой сериализации пишут копию значения в тег `IsEnabled` / `Text`, как `iprm::CEnableableParam` и
  `iprm::CTextParam`; при чтении тег игнорируют.

Умолчание у параметра схемы одно на все приложения со схемой. Если приложение задаёт своё умолчание через
экспорт атрибута (у Puma тестовые серверы ставят `ServerTokensEnabled` = `true`), такой параметр пока
оставляют в ACC: схема этого различия не выражает.

### 6.4. ScriptedTracingConfiguration

Параметр `enum` как `ilog::ITracingConfiguration`: замена `BasePck/TracingConfiguration` (у Puma — композита
`ImtCoreVoce/LoggingParams`). Уровень — `value` выбранного варианта.

| Атрибут | Значение |
|---|---|
| `Settings` | Ссылка на `ScriptedSettings` |
| `Path` | Путь параметра в схеме, например `Log/TracingLevel` |
| `DefaultTracingLevel` | Уровень, если настройки недоступны или в JSON неизвестный вариант; `-1` — трассировка выключена |

- `GetTracingLevel` кеширует уровень до следующего изменения настроек: его спрашивает каждый компонент перед
  каждым подробным сообщением.
- `SetTracingLevel` выбирает вариант с точно таким `value`; уровень без варианта не меняет ничего.
- В XML старой сериализации пишет копию уровня в атрибут `TracingLevel` (для архивов ACF старше 6447 —
  `TacingLevel`), как `ilog::CTracingConfigurationComp`; при чтении атрибут игнорирует.
- Компонент живёт в ACC настроек, а не в композите группы. Поэтому ссылки на него (`TracingConfiguration` у
  `ConnectionCollection`, экспорт `TracingConfiguration`) указывают на сам элемент. Генератор
  SettingsConfigurator.qml сам находит путь до него через вложенные наборы параметров (`Log/TracingLevel`).

У Puma (`PumaSettings.acc`):

```xml
<Element Id="LoggingParams" PackageId="BasePck" ComponentId="ComposedParamsSet">
	<!-- Parameters: TracingConfiguration, ParametersId: TracingLevel -->
</Element>
<Element Id="TracingConfiguration" PackageId="ImtSettingsPck" ComponentId="ScriptedTracingConfiguration">
	<!-- Settings: ScriptedSettings, Path: Log/TracingLevel, DefaultTracingLevel: -1 -->
</Element>
```

### 6.5. ScriptedSelectionParam

Параметр `enum` как `iprm::ISelectionParam`. Это замена `BasePck/SelectionParam` с его списком вариантов.
Варианты берутся из схемы в её порядке, а сам адаптер служит их списком (`iprm::IOptionsList`, с `id`
вариантов). В JSON хранится `id` выбранного варианта. Представление `SelectionParam` конфигуратора
(`CSelectionParamRepresentationControllerComp`) работает с адаптером как с любым `ISelectionParam`.

| Атрибут | Значение |
|---|---|
| `Settings` | Ссылка на `ScriptedSettings` |
| `Path` | Путь параметра в схеме, например `SmtpServer/Encryption` |
| `DefaultOptionId` | Необязательно. Вариант, выбранный, если настройки недоступны |
| `FallbackOptions` | Необязательно. Варианты (`iprm::IOptionsList`), если настройки недоступны: например, прежний список параметра |
| `ArchiveOptions` | По умолчанию `false`. Писать в XML старой сериализации и варианты, как `iprm::COptionsManager` (раздел ниже) |

- `SetSelectedOptionIndex` записывает `id` варианта. Повторный выбор того же варианта файл не трогает.
  Отклоняются `NO_SELECTION` (у `enum` всегда есть значение), индекс вне вариантов и любой выбор, пока
  настройки недоступны.
- Если в JSON неизвестный вариант, выбран вариант `default` схемы. Обычно такое значение заменяет уже
  `ScriptedSettings` при чтении.
- Без настроек варианты берутся из `FallbackOptions` и выбран `DefaultOptionId`. Без `FallbackOptions`
  вариантов нет, выбор — `NO_SELECTION`.
- `CopyFrom` берёт вариант по `id`, если у выбранного варианта источника есть `id`, иначе по индексу. Вариант, которого
  нет в схеме, отклоняется.
- В XML старой сериализации адаптер пишет копию выбора с тегами `iprm::CSelectionParam` (`Index`, `OptionId`),
  а при чтении её игнорирует. Если у `id` вариантов схемы те же значения, что у прежнего списка, старая версия
  приложения прочитает выбор, а перенос из XML найдёт его по `legacyAttribute` = `OptionId`.
- С `ArchiveOptions` после выбора пишутся и варианты схемы (тег `Options`, в нём `OptionInfo` с `Name`,
  `Description`, `ID` и `Enabled`), как их пишет `COptionsManager` с `SetSelectionSerialized(true)`. Так хранят выбор
  `imtcom::CStaticOptionList` и списки SSL: без тега `Options` такой параметр старой версии файл не прочитает
  (`BeginMultiTag` вернёт `false`, а с ним и чтение набора). При чтении варианты пропускаются.

```xml
<Element Id="SmtpEncryption" PackageId="ImtSettingsPck" ComponentId="ScriptedSelectionParam">
	<!-- Settings: ScriptedSettings, Path: SmtpServer/Encryption -->
</Element>
```

У Puma так задано шифрование SMTP (`PumaVoce/PumaSmtpSettings`, экспорт `SmtpEncryptionParam`). Его читает
`ImtMailPck/SmtpClient` через ссылку `EncryptionParam`: варианты `ssl`, `startTls` и `none`. Без настроек выбора
нет, и клиент берёт свой атрибут `Encryption` (по умолчанию `ssl`, как было раньше).

Так же заданы выборы SSL у Puma (раздел 6.10): формат файлов, алгоритм и тип ключа, режим проверки и протокол.
У них `ArchiveOptions`, а в `FallbackOptions` — прежние списки `ImtComPck/Ssl*OptionList`.

Проверка — тесты `Tests/ScriptedSettingsTest` и `Tests/SmtpClientTest` (ImtCore, нужен `BUILD_TESTING`).

### 6.6. Параметры без адаптера

Адаптеры есть для `integer`, `boolean`, `text`, `enum` (выбор и уровень трассировки), `path` и `schedule`. Параметр без адаптера (например, нужен только Агентино) код
приложения читает напрямую:

```cpp
// Backup/Enabled — условный параметр типа boolean в схеме
I_REF(imtsettings::IScriptedSettings, m_settingsCompPtr);
...
const bool isEnabled = m_settingsCompPtr->GetValue("Backup/Enabled").toBool();

QString errorMessage;
if (!m_settingsCompPtr->SetValue("Backup/Enabled", true, &errorMessage)){
	// значение отклонено схемой или не записано; в настройках осталось старое
}

const QJsonObject info = m_settingsCompPtr->GetParameterInfo("Sessions/SessionLifetime");	// name, min, max, default...
```

Такой параметр не виден в GUI самого конфигуратора: для этого нужен адаптер.

Для `path` `GetValue` отдаёт путь, как он хранится: относительный путь отсчитывается от
`GetDataLocation()`. `SetValue` принимает и абсолютный путь и хранит его по правилам `path` (раздел 4.2).
Адаптер `ScriptedFileNameParam` (раздел 6.8) отдаёт путь сразу абсолютным.

### 6.7. Конфигуратор для нескольких сервисов папки

Один конфигуратор обслуживает все сервисы своей папки. У Puma это PumaServerConfigurator для PumaServerPg,
PumaServerSl и тестовых серверов. У тестовых серверов свой XML. Свой путь у конфигуратора один, и это файл
основного сервера. Поэтому агент передаёт ему сервис в командной строке (`imtbase::CCommandLineTools`):

- `--settings-file=<путь>` — старый XML сервиса (`SettingsPath` сервиса в Агентино);
- `--settings-service=<путь>` — exe сервиса: его архив `<exe>.settingsResources.zip`.

Агент передаёт оба ключа или ни одного: архив одного сервиса с файлом другого смешал бы их настройки.

| Компонент | Что делает |
|---|---|
| `ImtSettingsPck/SettingsFilePath` | Путь к файлу настроек: `DefaultPath` относительно `ReferencePath`, как у `RelativeFileNameParam`. С `FromCommandLine` файл берётся из `--settings-file` |
| `ScriptedSettings` с `FromCommandLine` | Старый XML из `--settings-file` (вместо `LegacyFilePath`), JSON — рядом, того же имени. Архив — сервиса из `--settings-service`. Если у сервиса архива нет, поиск в папке не выполняется |
| `SettingsCommandLineHandler` (`QmlClientFramework`, атрибут `SettingsFilePath`) | Если задан `--settings-file`, а конфигуратор работает с другим файлом, команда отклоняется и ничего не меняется. В результате есть `settingsFilePath` — файл, с которым работал конфигуратор. Экспорт настройки не меняет, поэтому файл не записывается: ACF `CAutoPersistenceComp` при завершении сохраняет только то, чего ещё нет в файле (ACF с ImagingTools/Acf#328; прежняя версия записывает файл при каждом завершении). Импорт записывает его сам (атрибут `SettingsPersistence`, в `QmlClientFramework` подключён `SettingsFileSerializer`) и только потом даёт результат. Если файл занят другим процессом или папка недоступна для записи, результат — `successful: false` с причиной, код возврата 1, а настройки остаются прежними |

Путь берётся при создании компонента, до чтения файла. ACF `CAutoPersistenceComp` при смене пути не перечитывает
уже прочитанный файл. Если путь сменить позже, он записал бы в новый файл настройки, прочитанные из прежнего.

`FileAutoPersistence` (ImtCoreVoce) экспортирует ссылку `FilePath`. Без неё используется прежний
`RelativeFileNameParam`. Подключение в `PumaSettings.acc`:

```xml
<Element Id="FileAutoPersistence" PackageId="ImtCoreVoce" ComponentId="FileAutoPersistence">
    ...
    <AttributeInfo Id="FilePath" Type="Reference" ExportId="">
        <Data IsEnabled="true" Value="SettingsFile"/>
    </AttributeInfo>
    ...
</Element>
<Element Id="SettingsFile" PackageId="ImtSettingsPck" ComponentId="SettingsFilePath">
    <!-- DefaultPath: экспорт SettingsFilePath, FromCommandLine: экспорт SettingsFromCommandLine,
         ReferencePath: CompanyDataLocation, PathType: 1 -->
</Element>
```

У `ScriptedSettings` тоже `FromCommandLine` = экспорт `SettingsFromCommandLine`. Конфигуратор
(`PumaServerConfigurator.acc`) задаёт у `PumaSettings` `SettingsFromCommandLine` = `true`, а у `Application`
`SettingsFilePath` = `PumaSettings/SettingsFile`. У серверов экспорт выключен: сервер работает только со своим
файлом.

Атрибуты `DefaultPath` и `LocationType` у `FileAutoPersistence` остаются: по ним генератор находит путь для
`SettingsConfigurator.qml` (раздел 7). Значения те же, что у `SettingsFile`.

### 6.8. ScriptedFileNameParam

Параметр `path` как `ifile::IFileNameParam`: замена `FilePck/RelativeFileNameParam` для кода приложения и для
представления `FileNameParam` конфигуратора (`CFileNameParamRepresentationControllerComp`).

| Атрибут | Значение |
|---|---|
| `Settings` | Ссылка на `ScriptedSettings` |
| `Path` | Путь параметра в схеме, например `Backup/BackupFolder` |
| `DefaultPath` | Путь, если настройки недоступны. Относительный путь — относительно `ReferencePath` |
| `ReferencePath` | Необязательно. Папка для `DefaultPath`, обычно `CompanyDataLocation`, как у прежнего `RelativeFileNameParam` |
| `PathType` | Тип пути, если настройки недоступны: `1` — файл, `2` — папка (по умолчанию `1`) |

- `GetPath` всегда отдаёт абсолютный путь. Относительный путь из JSON отсчитывается от папки данных
  `ScriptedSettings` (`IScriptedSettings::GetDataLocation()`), той же, от которой его считает `SettingsModel.js`.
  Поэтому второй ссылки на папку данных у адаптера нет.
- `GetPathType` — `pathType` схемы (`directory` → `PT_DIRECTORY`, иначе `PT_FILE`).
- `SetPath` записывает путь через `ScriptedSettings` с проверкой схемы: путь в папке данных станет
  относительным, недопустимый путь отклоняется (раздел 4.2). Относительный путь в `SetPath` считается от папки
  данных. Тот же путь в другой записи (`\` вместо `/`, `.`, регистр на Windows) файл не трогает.
- `CopyFrom` берёт путь любого `IFileNameParam`; если схема его отклонила, возвращает `false`.
- `SetPath` ничего не возвращает. Поэтому `CFileNameParamRepresentationControllerComp` применяет путь из
  представления через `CopyFrom(..., CM_STRICT)`: отказ схемы доходит до импорта конфигуратора
  (`successful: false`, файлы не меняются) и до сохранения через GraphQL. В режиме `CM_STRICT` обёртка модели
  не подменяет отказ копированием через архив (раздел 14). Если модель копирует только из своего типа, контроллер
  вызывает `SetPath` и считает путь отклонённым, если он не изменился.
- В XML старой сериализации адаптер пишет копию пути с тегом `Path`, как `ifile::CFileNameParam`, и всегда
  абсолютной. Старая версия приложения читает её своим `RelativeFileNameParam`: абсолютный путь он оставляет
  как есть. Ошибка ACF с путями относительно TEMP (раздел 9) копию не искажает. При чтении копия игнорируется.

```xml
<Element Id="SecurityAuditFile" PackageId="ImtSettingsPck" ComponentId="ScriptedFileNameParam">
	<!-- Settings: ScriptedSettings, Path: Security/SecurityAudit/SecurityAuditFile,
	     DefaultPath: Logs/SecurityAudit.log, ReferencePath: CompanyDataLocation, PathType: 1 -->
</Element>
```

`ScriptedSettings::SetValue` не записывает файл, если значение после приведения схемой не изменилось
(абсолютный путь в папке данных вместо хранимого относительного).

Проверка — `Tests/ScriptedSettingsTest` (адаптер на заглушке настроек и `SettingsModel.js` через
`CSettingsScript`).

### 6.9. ScriptedSchedulerParams

Параметр `schedule` как `imtapp::ISchedulerParams`: замена `ImtAppPck/SchedulerParams` для кода приложения
(например, `CDatabaseAutomaticBackupComp` через набор `Backup`) и для представления `SchedulerParam`
конфигуратора (`CSchedulerParamsRepresentationControllerComp`).

| Атрибут | Значение |
|---|---|
| `Settings` | Ссылка на `ScriptedSettings` |
| `Path` | Путь параметра в схеме, например `Backup/SchedulerParams` |
| `DefaultStartTime` | Время старта, если настройки недоступны, в формате `dd-MM-yyyy HH:mm` (как `StartTime` у `SchedulerParams`) |
| `DefaultInterval` | Интервал в секундах, если настройки недоступны; `0` — выключено |

- `GetStartTime` и `GetInterval` отдают расписание из JSON, без настроек — умолчания атрибутов.
- `SetStartTime` и `SetInterval` записывают расписание целиком: меняется одно, другое остаётся. Схема
  проверяет его целиком, поэтому включить интервал без времени старта нельзя. То же расписание (до минуты)
  файл не трогает.
- `CopyFrom` берёт время и интервал любого `ISchedulerParams` одной записью; если схема их отклонила,
  возвращает `false`.
- Контроллер представления `SchedulerParam` применяет время и интервал вместе через `CopyFrom(..., CM_STRICT)`:
  отказ схемы доходит до импорта конфигуратора и до сохранения через GraphQL. Если модель копирует только из
  своего типа, контроллер вызывает `SetInterval` и `SetStartTime`. Если расписание принято не целиком, он
  возвращает прежнее и сообщает об отказе.
- В XML старой сериализации адаптер пишет копию с тегами `CSchedulerParams` (`Interval`, `StartTime` в формате
  `dd-MM-yyyy HH:mm`): старая версия приложения читает её своим `SchedulerParams`. При чтении копия
  игнорируется.

```xml
<Element Id="SchedulerParams" PackageId="ImtSettingsPck" ComponentId="ScriptedSchedulerParams">
	<!-- Settings: ScriptedSettings, Path: Backup/SchedulerParams,
	     DefaultStartTime: 01-01-2020 04:00, DefaultInterval: 86400 -->
</Element>
```

Один экземпляр может входить в несколько наборов: у Puma `SchedulerParams` есть и в `Backup`, и в
`AdminBackup`.

Проверка — `Tests/ScriptedSettingsTest`.

### 6.10. Конфигурация SSL (Puma)

Композит `PumaVoce/PumaSslSettings` заменяет `ImtComVoce/FileBasedSslConfiguration` в `PumaSettings.acc`. Id элемента
прежний (`FileBasedSslConfiguration`), поэтому ссылки `SslConfiguration` в `PumaServerBase.acc` не меняются. Набор
устроен как прежний: те же `Id` параметров и вложенных наборов, `TypeId` `SslConfiguration` и `SslKey`. Поэтому
`imtcom::CSslConfigurationManagerComp` читает его без изменений, а XML пишется в прежнем виде.

| Параметр схемы | Адаптер |
|---|---|
| `SslConfiguration/EnableSsl` | `ScriptedEnableableParam` (атрибут `EnableSsl` композита — его `DefaultEnabled`) |
| `.../LocalCert`, `.../CaCert`: `EncodingFormat`, `FilePath` | `ScriptedSelectionParam`, `ScriptedFileNameParam` (`PathType` 1) |
| `.../PrivateKey`: `KeyAlgorithm`, `EncodingFormat`, `KeyType`, `FilePath` | `ScriptedSelectionParam`, `ScriptedFileNameParam` |
| `.../PrivateKey/KeyPassword` | `ImtCryptPck/SecretParam`: `SecretName` `ssl/keyPassword`, `ArchiveTagId` `Name` |
| `.../VerifyMode`, `.../Protocol` | `ScriptedSelectionParam` |

- `id` вариантов — строки перечислений `ISslConfigurationManager` (`pem`, `rsa`, `autoVerify`, `tlsV12OrLater` …),
  в порядке C++: менеджер переводит `id` в перечисление, а `CSslConfigurationAdapterComp` берёт алгоритм по индексу.
  Умолчания прежние: PEM, RSA, закрытый ключ, `autoVerify`, `tlsV12OrLater`.
- Пароль ключа раньше лежал в XML открытым текстом (`NameParam`). При первом запуске новой версии `SecretParam`
  переносит непустое значение в хранилище секретов (`MigrateLegacyValue`), а в XML пишет пустой `Name`.
- `CTcpServerComp` и `CWebSocketServerComp` наблюдают набор: изменение JSON при работающем сервере перезапускает их с
  новой конфигурацией, без перезапуска процесса.
- Пути к сертификатам и ключу — любые локальные, не сетевые. Пустой путь CA допустим (без проверки клиентов).

Проверено на PumaServerSlTest с самоподписанным сертификатом: HTTPS после включения в JSON (и при запуске, и на лету),
возврат к HTTP после выключения, XML того же вида, что раньше. С включённым SSL без файлов сервер не слушает порт и
пишет «Could not enable secure connection (SSL) on Tcp server, the server is not started». Поэтому у путей
сертификата и ключа `requiredWhen` `SslConfiguration/EnableSsl` (раздел 4.2): Service Settings не включит SSL без
них, а файл, где их нет, даёт предупреждение при чтении. Путь CA необязателен.

### 6.11. Соединения: ScriptedServerConnectionInterface и ScriptedDatabaseAccessSettings

Хост и порты сервера и параметры подключения к базе данных — группы схемы. Адаптеры отдают их с прежними
интерфейсами, поэтому серверы, движок БД и коллекция соединений сервиса не меняются.

| Компонент | Интерфейс | `Path` — группа с параметрами |
|---|---|---|
| `ImtComPck/ScriptedServerConnectionInterface` (`imtcom::CScriptedServerConnectionInterfaceComp`) | `IServerConnectionInterface` | `Host` (text), `HttpPort`, `WebSocketPort` (integer) |
| `ImtDatabasePck/ScriptedDatabaseAccessSettings` (`imtdb::CScriptedDatabaseAccessSettingsComp`) | `IDatabaseLoginSettings` | `Host`, `DatabaseName`, `UserName` (text), `Port` (integer) |

- **ScriptedServerConnectionInterface.** Протокол поддерживается, если задан атрибут его порта: `DefaultHttpPort`,
  `DefaultWebSocketPort`. Атрибуты и `DefaultHost` дают значения, пока настройки недоступны. `SetHost` и
  `SetPort` пишут в схему. Флаги соединения и пути — не настройки, они хранятся в памяти. С `ExternalEnableSSL`
  соединение безопасно, пока включён SSL: у Puma это `FileBasedSslConfiguration/EnableSsl`, и адреса сервера
  получают `https` и `wss`.
- **ScriptedDatabaseAccessSettings.** Атрибуты те же, что у `DatabaseAccessSettings`: `HostName`, `Port`,
  `DbName`, `UserName` дают значения без настроек; `DbPath` и `UseSSL` — не настройки. Пароль берётся из
  `PasswordParam` (секрет хранилища). Непустой пароль из старого XML адаптер переносит в `PasswordParam`, если
  тот пуст. В XML пароль больше не пишется.
- **Чтение при первом использовании.** Компоненты создаются раньше `QCoreApplication`, поэтому `ScriptedSettings`
  читает файл при первом обращении и без уведомления. Составные адаптеры хранят значения у себя. Если при
  создании адаптера настройки были недоступны, он читает их заново при следующем обращении
  (`CScriptedParamCompBase::TakeUnreadSettingsValue`). Иначе сервер слушал бы порты из ACC, а не из JSON. Дальше
  изменения приходят уведомлениями, как раньше.
- **XML для отката.** Адаптеры пишут значения в прежнем виде (`<Host>`, `<Interfaces>` и атрибуты
  `DatabaseAccessSettings`). Значения, прочитанные из XML, адаптер игнорирует: значения хранит JSON.
- **Перенос.** У `Server/Host` — `legacyElement` `Host`, у портов — `Interfaces/Interface[Protocol=…]` с
  `legacyAttribute` `Port`, у всех `legacyPath` `Server/ServerConnectionInterface`. У параметров БД —
  `legacyPath` `Database/DatabaseAccessSettings` и `legacyAttribute` по имени атрибута.
- **Отображение.** Для GUI в наборе рядом с составным адаптером стоят скалярные адаптеры тех же параметров
  (`ScriptedTextParam`, `ScriptedNumericParam`). Контроллеры `ServerConnectionParam` и `DatabaseAccessSettings`
  из представления убраны, поэтому составные параметры не показываются, а поля — показываются, в том числе на
  странице Service Settings Агентино.
- **На лету.** Порт, изменённый в JSON, работающий сервер подхватывает: `CTcpServerComp` и `CWebSocketServerComp`
  слушают новый порт. Адаптер БД уведомляет только об изменении группы `Database`, поэтому правка других
  настроек не переподключает движок БД (проверено юнит-тестом). Новые соединения берут новые параметры БД сразу
  (проверено 24.12 с PostgreSQL), но таблицы и миграции сервер создаёт только при запуске. Поэтому у Puma все
  параметры группы `Database` помечены `restart`.

У Puma сервер — композит `PumaVoce/PumaServerConnection` (набор `ServerConnectionInterface`, `Host`, `HttpPort`,
`WebSocketPort` с экспортом `ServerConnectionInterface`). Поэтому ссылки `Server/ServerConnectionInterface` в
`PumaServerBase.acc`, `RootDataController.acc` и `ConnectionCollection` не меняются. Тестовые серверы задают
свои порты и имя БД через `SETTINGS_DEFAULTS` (раздел 7).

Проверено на PumaServerSlTest: значения перенесены из XML при отсутствии групп в JSON. Смена `HttpPort` и
`WebSocketPort` в JSON на лету закрывает старый порт и открывает новый. XML получает новые порты в прежнем виде.
Изменение `Sessions/SessionLifetime` не затрагивает группы `Server` и `Database`. В Агентино (раздел 10)
группы Server и Database показываются отдельными полями на странице Service Settings. Порт, сохранённый там,
попадает в JSON и в копию соединений агента, а порт, изменённый в редакторе сервиса, — в JSON схемы.
PumaServerSlTest под агентом запускается на портах из JSON. После смены HTTP-порта на Service Settings и
WebSocket-порта в редакторе сервиса он слушает новые порты, а запросы через прокси агента идут на новый порт.

## 7. CMake

В CMake сервера:

```cmake
include(${IMTCOREDIR}/Config/CMake/SettingsResources.cmake)
imt_add_settings_resources(
	TARGET ${PROJECT_NAME}
	SETTINGS_ACC "${PROJECT_SOURCE_DIR}/../../../Partitura/PumaVoce.arp/PumaSettings.acc"
	SETTINGS_ELEMENT FileAutoPersistence
	APPLICATION_ACC "${PROJECT_SOURCE_DIR}/../${PROJECT_NAME}.acc"
	APPLICATION_ELEMENT Application
	CONNECTIONS_ELEMENT ConnectionCollection
	VIEW_QML "${PROJECT_SOURCE_DIR}/../../PumaServerConfigurator/Qml/PumaServerConfigurator.qml"
	SETTINGS_SCHEMA "${PROJECT_SOURCE_DIR}/../../../Partitura/PumaVoce.arp/PumaSettings.schema.json"
	OUTPUT_DIR "${AUX_INCLUDE_DIR}/${PROJECT_NAME}/SettingsResources"
)

target_link_libraries(${PROJECT_NAME} PRIVATE ImtCore::imtsettings ...)
```

- `SETTINGS_SCHEMA` кладёт в архив `settings/schema.json` (копию схемы) и `settings/SettingsModel.js` из
  ImtCore. При изменении схемы, модуля или ACC, из которых создаётся `SettingsConfigurator.qml` (в том числе вложенных
  из `PARTITURA_DIRS`), архив пересобирается.
- Схема приложения (с умолчаниями `SETTINGS_DEFAULTS`) проверяется при сборке архива тем же `describe` (раздел 4.2),
  его запускает Node.js (`Config/CMake/CheckSettingsSchema.js`). Ошибка останавливает сборку с сообщением вида
  `…/PumaSettings.schema.json: error: the settings schema of PumaServerSl is not valid: the type 'timetable' of
  'Backup/SchedulerParams' is not supported`. Node.js — `NODE_EXE`, иначе `3rdParty/nodejs/node.exe` ImtCore на
  Windows, иначе `node` из PATH; без него схема при сборке не проверяется (предупреждение при конфигурации), но
  проверяется при загрузке.
- `ImtCore::imtsettings` нужен **каждой** цели, ACC которой включает ACC настроек: иначе код, сгенерированный
  ARXC для `ImtSettingsPck`, не слинкуется. У Puma это PumaServerPg, PumaServerSl, их тестовые варианты,
  PumaServerConfigurator и PumaSettingsPlugin.
- Архив поставляется вместе с бинарником. Без него настройки схемы недоступны (раздел 13).
- Свой архив нужен каждому серверу со схемой, в том числе тестовому (у Puma — PumaServerPgTest и
  PumaServerSlTest): сервер ищет только свой `<exe>.settingsResources.zip`.
- `SETTINGS_DEFAULTS` (после `SETTINGS_SCHEMA`) задаёт умолчания этого приложения, где они отличаются от
  схемы: строки `<путь>=<значение JSON>`, например `"Server/HttpPort=17789"` и
  `"Database/DatabaseName=\"puma_test\""`. В архив попадает схема с этими умолчаниями
  (`Config/CMake/SetSettingsSchemaDefaults.cmake`), поэтому приложение и агент видят одни умолчания. Неизвестный
  путь, путь группы или неверный JSON останавливают сборку; значение не должно содержать `;`.
- Файлы схемы в архиве — файлы приложения. Если файл настроек SettingsConfigurator.qml (`DefaultPath`) не
  совпадает с `legacyFile` схемы, `legacyFile` становится этим файлом, а `file` — файлом с тем же именем и
  расширением `.json`. У PumaServerSlTest это `PumaServerSlTestSettings.xml` и `PumaServerSlTestSettings.json`, как
  сервер и берёт их через `LegacyFilePath`. По `legacyFile` агент находит папку данных (раздел 10), поэтому
  тестовые серверы работают в Агентино так же, как основной.
- Если путь к XML переопределён во вложенном композите, `SETTINGS_INSTANCE_ELEMENT` задаётся путём через `/`. У
  Puma путь задаёт `PumaServerBase`, поэтому у всех серверов `SETTINGS_INSTANCE_ELEMENT PumaServerBase/PumaSettings`.
  Иначе SettingsConfigurator.qml тестового сервера указывает на XML основного, и агент меняет соединения и
  уровень трассировки там.

## 8. Пароли и хранилище секретов

```json
"secretStore": {"storeFile": "Secrets/secrets.json", "masterKeyFile": "Keys/master.key"},
...
{"id": "DatabasePassword", "name": "Database password", "type": "password", "secret": "database/password"}
```

- Пароль никогда не попадает в JSON и не возвращается в GUI: представление всегда содержит пустой текст.
- Пустой пароль при сохранении означает «не менять».
- Непустой пароль Агентино записывает в хранилище секретов приложения под именем `secret`.
- Само приложение читает пароль как раньше — через свой `ImtCryptPck/SecretParam` с тем же `SecretName`. Имя
  секрета в схеме и в ACC должно совпадать.
- Мастер-ключ защищён DPAPI в области пользователя (Windows). Агент может записать пароль, только если работает
  под той же учётной записью, что и сервис. Иначе он сообщит об ошибке и ничего не изменит.

## 9. Переход со старого XML и откат

**Перенос.** Когда JSON ещё нет, значения берутся из `legacyFile`. `legacyPath` — это путь из `Id` элементов
`<Parameter Id="...">` в XML:

```xml
<Parameter Id="Sessions">
    <Parameters>
        <Parameter Id="SessionLifetime" Text="86400"/>
```

соответствует `"legacyPath": "Sessions/SessionLifetime"`. Значение берётся из атрибута `Text` (или `Value`) для
`integer` и `text`, из `IsEnabled` для `boolean`, из `Path` для `path` и из `StartTime` и `Interval` для `schedule`
(`<Parameter Id="SchedulerParams" Interval="86400" StartTime="01-01-2020 04:00"/>`). Другой атрибут задаёт `legacyAttribute`: у уровня
трассировки это `TracingLevel` (`<Parameter Id="TracingLevel" TracingLevel="1"/>`). Для `enum` в атрибуте ищется
`id` варианта, а затем `value` (так `1` становится `steps`). Недопустимое значение заменяется умолчанием с
предупреждением.

Относительный путь в XML (`RelativeFileNameParam` ACF) отсчитывается от папки самого XML. Модуль переводит его в
абсолютный, а затем по правилам `path` — в относительный к папке данных. Пустой `Path` оставляет умолчание без
предупреждения. Если папка XML неизвестна, относительный путь не переносится (предупреждение, умолчание).

ACF до исправления `CAutoPersistenceComp` (ветка `fix/autopersistence-temp-in-target-folder`) писал такие пути
относительно папки временных файлов процесса. Если TEMP и папка XML на разной глубине (служба под LocalSystem),
путь в XML искажён, и перенос возьмёт искажённый путь. Проверьте значение перед переносом.
Пароли модуль не переносит: они и раньше были в хранилище секретов. Исключение — пароль ключа SSL Puma: его
переносит в хранилище сам сервер (раздел 6.10).

**Дописывание.** Параметр может появиться в схеме позже, чем JSON: так у Puma `BackupFolder`,
`SecurityAuditFile` и `SchedulerParams` перешли в схему, когда у установок уже был JSON с остальными параметрами. Если в JSON нет
параметра с `legacyPath`, `load` сообщает о нём (`legacyMissing`). Тогда `ScriptedSettings` читает XML, берёт
значения только таких параметров (`legacyAdded`) и записывает JSON; остальные значения JSON не меняются. В лог
пишется «The settings A, B were taken from '...xml' into '...json'». Если узла нет и в XML, действует умолчание,
как раньше, и при следующем чтении XML читается снова, пока JSON не будет записан. Агент Агентино тоже берёт
такие значения из XML, но JSON при чтении не пишет: значения попадут в JSON при сохранении или при запуске
сервиса.

**Откат на старую версию.** `FileAutoPersistence` продолжает сохранять XML. Адаптеры пишут туда копию текущего
значения в формате прежних компонентов: `ScriptedNumericParam` — в тег `Text`, как `TextStoredNumericParam`;
`ScriptedEnableableParam` — в `IsEnabled`; `ScriptedTextParam` — в `Text`; `ScriptedTracingConfiguration` — в
`TracingLevel`; `ScriptedFileNameParam` — абсолютный путь в `Path`; `ScriptedSelectionParam` — `Index` и `OptionId`
(с `ArchiveOptions` и варианты); `ScriptedSchedulerParams` — `Interval` и `StartTime`. Поэтому старая версия приложения,
запущенная на тех же файлах, видит актуальные значения.

Копию пишет приложение, когда сохраняет XML (`CAutoPersistenceComp`):

- при изменении настроек во время работы (`StoreOnChange`): сохранение через конфигуратор или Агентино, правка
  JSON, которую подхватило слежение за файлом;
- при штатной остановке (`StoreOnEnd`). У консольного приложения ACF, на котором собраны серверы Puma, это выход
  по клавише `q` в окне консоли сервера.

Агент Агентино на Windows останавливает сервис не штатно: `QProcess::terminate()` посылает WM_CLOSE окнам
процесса, а у консольного сервера их нет, и через 500 мс агент завершает процесс (`CProcessHostComp`). Поэтому
под агентом на Windows копия пишется только при изменении настроек во время работы.

Конфигуратор тоже пишет копию, когда сохраняет XML с параметрами вне схемы. Запуск XML не пишет: при старте файл
записывается, только если его нет (`StoreOnBegin`). Принудительно завершённый процесс XML тоже не пишет.

Поэтому изменения при остановленном сервисе (сохранение агентом, правка JSON) попадают в копию только после
изменения настроек при работающем сервисе или после его штатной остановки (под агентом на Windows — только
первым способом). До этого откат на старую версию видит
в XML прежние значения.

Проверено 25.12 на PumaServerPgTest:

- правка JSON при работающем сервере переписала XML;
- правка при остановленном сервере и следующий запуск, завершённый принудительно, XML не изменили;
- выход по `q` (сервер завершился сам за 2 с, код 0) записал XML, в том числе значение, изменённое в JSON при
  остановленном сервере.

## 10. Агентино

Агент (`CServiceControllerComp`) работает со схемой, если в архиве сервиса есть `settings/schema.json`.

**Требования к сервису:**

- **`SettingsPath` сервиса** в Агентино указывает на старый XML, и путь заканчивается на `legacyFile` схемы
  архива (у тестового сервера — его собственный файл, раздел 7).
  По нему агент находит папку данных: например, `C:/Users/Public/ImagingTools/Puma/Puma Server/PumaServerSettings.xml`
  минус `Puma/Puma Server/PumaServerSettings.xml`.
- **`VIEW_QML` в архиве.** Если в архиве есть схема и `settingsViewMain.qml`, конфигуратор не обязателен. Без
  конфигуратора агент показывает и сохраняет только параметры схемы.
- **Учётная запись.** Для паролей агент должен работать под той же учётной записью, что и сервис (раздел 8).

Папку данных для параметров `path` агент берёт ту же, что для поиска файла значений: `SettingsPath` минус
`legacyFile`. Папка XML — папка `SettingsPath`. Поэтому агент хранит и показывает пути так же, как сам сервис.

**Редактор пути на странице Service Settings.** Редактор `FileNameParam` конфигуратора выбирает путь диалогом
браузера, то есть на машине пользователя, а не сервиса. Поэтому страница до построения формы заменяет его своим
(`SettingsController.setParamEditor`): поле ввода пути и кнопка **Browse...**, которая показывает файловую систему
машины агента (`ServerPathPickerElementView`, команда `GetFileSystemEntries` с заголовком `clientid` агента).
Папку или файл редактор выбирает по `m_pathType`. Путь, который схема не принимает (например, вне папки данных
без `allowAbsolute`), агент отклоняет при сохранении, ничего не записывая, и причина видна во всплывающем
сообщении.

**Чтение (GetServiceConfigurator):**

1. экспорт через конфигуратор, если он есть;
2. значения схемы из JSON (или из XML, если JSON нет; агент при чтении JSON не создаёт);
3. объединение: группы схемы сливаются с группами конфигуратора, параметр с тем же `id` заменяется параметром
   схемы.

**Сохранение (Save, UpdateServiceConfiguratorSettings):**

1. параметры схемы берутся из присланного представления и проверяются;
2. если хоть одно значение отклонено, ничего не сохраняется;
3. остальное представление импортируется через конфигуратор;
4. затем пишутся секреты и JSON.

Конфигуратору агент передаёт exe сервиса и его `SettingsPath` (`--settings-service`, `--settings-file`,
раздел 6.7). Так тестовый сервер показывает и сохраняет свои настройки, а не настройки основного сервера.
Конфигуратор, который не может работать с другим файлом, отклоняет команду. Конфигуратор, собранный до этого,
ключи пропускает и работает со своим файлом, как раньше. Если у сервиса нет `SettingsPath`, ключи не передаются.

Работающий сервис подхватывает новый JSON сам. Запись JSON повторяется до 1 с: файл может быть открыт у другого
процесса в момент замены. Сервис сам не мешает записи: он читает файл, когда папка перестала меняться (раздел 2).

**Сохранение у работающего сервиса.** Если сервис запущен, страница сначала отправляет настройки с `whileRunning`.
Агент сохраняет их без перезапуска, если все изменённые параметры — параметры схемы без `restart`
(`applyRepresentation` отдаёт `changed` и `restart`: изменённые пути и те из них, что требуют перезапуска).
Значение, равное текущему, изменением не считается; новый пароль считается всегда. Иначе агент ничего не
записывает и отвечает `restartRequired`: параметры конфигуратора, сервис без схемы, модель из архива, собранного
до этого (она не отдаёт `restart`), или параметр с `restart`. Тогда страница предлагает перезапуск: остановка,
сохранение, запуск, как раньше. Если параметров для конфигуратора нет, агент вызывает только его экспорт, и файл
работающего сервиса конфигуратор не пишет.

**Уровень трассировки** на вкладке сервиса агент меняет через `SettingsConfigurator.qml`. Если в схеме есть
параметр `enum`, у которого `legacyPath` совпадает с путём уровня в XML (`tracingLevelPath`, у Puma
`Log/TracingLevel`), агент читает и пишет уровень в JSON схемы: так же, как сам сервис через
`ScriptedTracingConfiguration`. Уровень — `value` варианта. Для уровня без варианта берётся ближайший меньший
вариант (4 → `details`), а если меньшего нет — наименьший; редактор сервиса затем показывает уровень, который
записан. Неизменённый уровень файл не трогает. Если схему или файл настроек найти не удалось, агент пишет
предупреждение и работает с XML, как раньше.

Если в редакторе сервиса изменён только уровень, а у его параметра в схеме нет `restart`, работающий сервис агент
не перезапускает: он пишет уровень в JSON, а сервис перечитывает файл и применяет уровень сам. Сервис
перезапускается, как раньше, если вместе с уровнем изменены соединения, у параметра уровня есть `restart` или уровень
хранится в XML (схемы нет, или в ней нет такого параметра).

**Соединения.** `getConnections` конфигуратора отдаёт путь соединения в XML (`path`, например
`Server/ServerConnectionInterface`). Если в схеме есть параметры с этим `legacyPath` и `legacyElement` `Host`,
`Interfaces/Interface[Protocol=http]` или `Interfaces/Interface[Protocol=websocket]`, агент
(`CSettingsConfiguratorConnectionCollection`) читает и пишет хост и порты в JSON схемы, остальное — в XML. Интерфейс по
умолчанию соединения следует за значениями, поэтому прокси агента подключается к порту, который сервис слушает
сейчас. После сохранения Service Settings агент обновляет копию соединений и уровня трассировки сервиса в своём
`ServicesSettings.xml`: иначе редактор сервиса показал бы старые порты, а следующее изменение сервиса записало
бы их обратно. Перед тем как отдать сервис редактору (`GetService`), агент так же сверяет копию с файлом
настроек: файл мог измениться без агента, например вручную. Архив, собранный до этого, `path` не отдаёт, и
соединения читаются и пишутся в XML, как раньше.

**SSL соединения.** Если у интерфейса соединения в ACC есть ссылка `ExternalEnableSSL` (у Puma —
`FileBasedSslConfiguration/EnableSsl` у элемента `Server`), генератор пишет в `SettingsConfigurator.qml` путь
переключателя SSL в XML (`securePath`, у Puma `SslConfiguration/EnableSsl`) и его значение по умолчанию, а
`getConnections` отдаёт `secure`. Агент ставит соединению флаг `CF_SECURE`, пока SSL включён; если в схеме есть
булев параметр с этим `legacyPath`, значение берётся из JSON. Флаг «Secure Connection» в редакторе сервиса
Агентино следует за ним; изменить SSL из редактора нельзя — он включается в настройках сервиса (Service Settings).
Архив без `securePath` оставляет флаг таким, каким его задал редактор, как раньше.

**Журнал сервиса (Service Log).** Генератор берёт у элемента приложения в ACC (`APPLICATION_ELEMENT`, у Puma —
`ConsoleApplicationSqlLogFramework`) атрибуты `SqlLogFilePath` и `LogLocationType` и пишет в
`SettingsConfigurator.qml` путь SQLite-журнала (`serviceLogRelativePath`, `serviceLogLocationType`).
`getServiceLogPath(<бинарник сервиса>)` даёт полный путь по тем же правилам, что `getSettingsPath()`; расположения
101–103 считаются от бинарника сервиса, а не агента. Агент читает журнал своим репозиторием (`ServiceLogRepository`
в `Partitura/AgentinoAgentVoce.arp`, атрибут `ServiceLogRepositoryFactory` у страницы журнала, подписчика журнала
и `ServiceController`) и плагин сервиса не загружает. Пока сервис журнал не записал, страница пуста, а агент файл не
создаёт. Если `SqlLogFilePath` задан без `LogLocationType`, генератор предупреждает и журнал в архив не пишет.
Архив без журнала (собранный раньше или у сервиса без SQLite-журнала) — журнал читается плагином `ServiceLog`,
как раньше.

**Файл настроек сервиса.** Соединения и уровень трассировки агент читает и пишет в файле `SettingsPath` сервиса,
а JSON схемы ищет рядом с ним. `getSettingsPath()` конфигуратора берётся, только если у сервиса нет
`SettingsPath`. Раньше агент всегда брал `getSettingsPath()`. Тогда сервис, зарегистрированный с другим файлом
(например, с копией настроек), показывал на вкладках соединения из файла по умолчанию и менял их там же.

В ACC агента для этого есть `ServiceSecretStore` и атрибут `ServiceSecretStoreFactory` у `ServiceController`
(`Partitura/AgentinoAgentVoce.arp/Handlers.acc`). Для нового сервиса в Агентино ничего менять не нужно.

## 11. Изменение схемы в новой версии

| Изменение | Что произойдёт |
|---|---|
| Новый параметр | В JSON его нет. С `legacyPath` значение один раз берётся из XML, и JSON записывается (раздел 9); без него действует `default` и запишется при следующем сохранении |
| Удалён параметр | Ключ игнорируется и исчезает из JSON при следующей записи |
| Сужены пределы | Значение вне новых пределов заменяется умолчанием с предупреждением |
| Изменено `default` | **Не действует**, если значение уже записано в JSON: файл хранит все значения, как XML в ACC-версии. Чтобы новое умолчание дошло до установленных сервисов, прежнее указывается в `replacesDefaults` (раздел 4): значение, равное ему, заменяется новым |
| Переименован `id` | Как удаление и добавление: значение теряется. Для переноса — отдельная миграция (пока нет) |
| Несовместимый формат файла | Увеличить `formatVersion` в `SettingsModel.js` и добавить в `load` преобразование старой версии |

Схема, `SettingsModel.js` и бинарник поставляются одним архивом одной версии. Поэтому агент всегда работает той
версией модуля, которая соответствует установленному сервису.

## 12. Проверка

На копии данных или на тестовой машине. Перед проверкой сохраните старый XML и файл секретов.

1. **Модуль.** Тесты `SettingsModel.js` без сборки: `node --test Tests/SettingsModelTest/SettingsModel.test.mjs`
   (перенос, проверка, представление и применение `enum`, `path` и `schedule`, проверка схемы).
   Адаптеры `ScriptedSelectionParam`, `ScriptedFileNameParam` и `ScriptedSchedulerParams`: тест
   `ScriptedSettingsTest`, собирается при `BUILD_TESTING=ON`. Адаптеры соединений: тест `ConnectionSettingsTest`. Отказ модели в контроллерах `FileNameParam`, `EnableableParam` и `SelectionParam`: тест `ServerSettingsTest`.
2. **Архив.** В `<бинарник>.settingsResources.zip` есть `settings/schema.json` и `settings/SettingsModel.js`.
3. **Перенос.** Удалите JSON, запустите конфигуратор с `--settings-export=<файл>`. Ожидается:
   - JSON создан;
   - значения в нём взяты из XML;
   - в экспорте группы схемы с пределами из схемы.
4. **Импорт.** `--settings-import=<файл>` с допустимым значением меняет JSON. Недопустимое значение даёт
   `successful: false`, файлы не меняются.
5. **Сервер.** Запустите сервер, измените JSON вручную. Ожидается в логе «The settings file '...' was changed and
   read again», и новое значение действует. У Puma: срок жизни токена (`exp - iat` в JWT) равен
   `AccessTokenLifetime`.
6. **Агентино.** Страница «Service Settings» сервиса:
   - показывает группы схемы;
   - Save меняет JSON, работающий сервис подхватывает изменение;
   - значение вне пределов отклоняется с сообщением;
   - без конфигуратора видны и сохраняются только группы схемы.
7. **Откат.** Старая версия приложения на тех же файлах видит значения из XML-копии (если копия успела
   обновиться, раздел 9).

## 13. Сообщения и их причины

| Сообщение | Причина |
|---|---|
| The settings described by a schema are not available, their defaults are used: ... | Нет архива, в нём нет `schema.json` или `SettingsModel.js`, или схема не читается. Адаптеры отдают `DefaultValue` |
| The schema of the settings gives no settings file | В схеме нет `file` |
| The settings were taken from '...xml' into '...json' | Первый запуск: значения перенесены из XML |
| The settings A, B were taken from '...xml' into '...json' | В JSON не было параметров A, B с `legacyPath`: их значения дописаны из XML (раздел 9) |
| Unable to read '...xml': ..., the settings A, B are not taken from it | Старый XML занят дольше 2 с при дописывании; JSON не изменён, чтение повторится при следующем изменении папки или запуске |
| The settings file '...' was created with the defaults | JSON и XML не найдены |
| ...: <путь>: X is out of the allowed limits A...B, the default is used | Недопустимое значение в JSON (или `... in the legacy settings` — в XML) |
| ...: <путь>: 'x' is none of the options a, b, c, the default is used | У `enum` в JSON (или в XML) нет такого варианта |
| <имя>: no option is selected | Агент: в присланном SelectionParam индекс не указывает на вариант; ничего не сохранено |
| ... the enum '<путь>' has no options / ... an option without an ID ... / the default '...' ... is none of its options | Ошибка в `enum` схемы, найдена при загрузке (`describe`) |
| ... the path '<путь>' has the path type '...', not file or directory / the default of the path '<путь>' is not allowed: ... | Ошибка в `path` схемы, найдена при загрузке (`describe`) |
| ...: '<значение>' is out of the settings location | Путь вне папки данных, а у узла нет `allowAbsolute` |
| ...: '<значение>' is a network path, it is not allowed | Сетевой путь, а у узла нет `allowNetwork` |
| ...: '<значение>' is not a complete network path / is relative to the current folder of the drive C: / leads out of the root ... / has a character not allowed in a path / no path is given | Недопустимый путь (раздел 4.2) |
| ...: '<значение>' is relative to the unknown folder of the legacy settings, the default is used | Перенос: хост не сообщил папку XML, относительный путь из XML не взят |
| ...: a schedule with an interval needs a start time | У `schedule` интервал больше 0, а времени старта нет |
| ...: the interval X is negative / is greater than the maximal interval N / '...' is not an integer | Недопустимый интервал `schedule` |
| ...: the start time '...' is neither yyyy-MM-ddTHH:mm nor dd-MM-yyyy HH:mm | Время старта `schedule` не в формате или несуществующая дата |
| ... the schedule '<путь>' has the maximal interval '...' / the default of the schedule '<путь>' is not allowed: ... | Ошибка в `schedule` схемы, найдена при загрузке (`describe`) |
| ... the type '...' of '<путь>' is not supported / ... has no ID ... / there are two parameters '<путь>' / the password '<путь>' has no secret / the schema has passwords, but no secretStore ... / ... of the integer '<путь>' ... | Ошибка в дереве узлов схемы (`describe`, раздел 4.2) |
| <схема>: error: the settings schema of <цель> is not valid: ... | Сборка: схема приложения не прошла `describe` (раздел 7); архив не собран |
| imt_add_settings_resources: Node.js was not found ... | Конфигурация: Node.js не найден, схемы при сборке не проверяются |
| Unable to read the settings file '...', the settings are not changed: ... | JSON повреждён или более новой версии формата (после повторов в течение 2 с) |
| Unable to read '...': ..., the settings are not changed | JSON занят другим процессом дольше 2 с; значения прочитаются при следующем изменении файла |
| Unable to read '...xml': ..., the settings are not taken from it | Старый XML занят при переносе дольше 2 с; JSON не создан, перенос повторится при следующем изменении папки или запуске |
| Unable to set '<путь>': the settings file '...' could not be read | Значение не изменено: файл занят или записан не до конца, поэтому поверх него ничего не пишется |
| The settings file '...' was changed and read again | Файл изменил другой процесс, значения применены |
| Unable to set '<путь>': ... | Значение отклонено схемой или файл не записан |
| No description of '<путь>' in the schema | `Path` адаптера не найден в схеме |
| Unable to write '...': ... / Unable to write the settings file '...': ... | Файл занят дольше 1 с или нет прав на папку |
| The settings file '...' of the service is not the legacy settings file '...' of its schema | Агент: `SettingsPath` сервиса не заканчивается на `legacyFile` |
| ... (the other settings were saved by the configurator) | Агент: группы конфигуратора сохранены, а параметры схемы — нет |
| Unable to save the secret '...' ... cannot be used by the account of the agent | Агент работает под другой учётной записью, чем сервис (DPAPI) |
| The schema of the settings of the service gives no secret store | В схеме есть `password`, но нет `secretStore` |

## 14. Ограничения прототипа

- **Типы.** Только `integer`, `boolean`, `text`, `enum`, `password`, `path`, `schedule` и `group`. Нет дробных
  чисел. Соединения — группы из `text` и `integer` (раздел 6.11); список соединений и их тип по-прежнему даёт
  SettingsConfigurator.qml.
- **Соединения.** Открытые соединения с БД при смене её параметров остаются прежними; новые берут новый пароль после
  кэша секрета (до 60 с), остальные параметры — сразу, но таблицы и миграции сервер создаёт только при запуске. Пути
  и флаги соединения не настройки: после перезапуска они снова из ACC. Все параметры группы `Database` у Puma и
  пароль ключа SSL помечены `restart`: Service Settings ради них перезапускает сервис. Флаг
  «Secure Connection» в редакторе сервиса Агентино не следует за SSL сервиса.
- **Адаптеры.** Есть `ScriptedNumericParam`, `ScriptedEnableableParam`, `ScriptedTextParam`,
  `ScriptedSelectionParam`, `ScriptedTracingConfiguration`, `ScriptedFileNameParam` и `ScriptedSchedulerParams`.
  Пароли код читает через хранилище секретов, остальное — через `IScriptedSettings`.
- **Редактор расписания.** SchedulerParamEditor меняет только время суток. Дату он сохраняет; если времени старта
  не было, ставит `01-01-2000`. Предлагает интервалы «выключено», день, неделя и месяц. Другой интервал (например,
  из JSON) он показывает без выбранного варианта. Интервал без времени старта он не отправляет: при выборе интервала
  ставит время 00:00. Дата старта в будущем откладывает резервное копирование по расписанию до неё
  (`CDatabaseAutomaticBackupComp`, копирование при запуске она не отменяет); задать её можно только в JSON.
- **Поле времени.** TimeInput оставляет клавиатуру у себя: окно выбора открывается без фокуса и после нажатия,
  которым поле получило фокус. В веб-клиенте поле ввода получает нажатие раньше сцены, и окно, открытое в том же
  нажатии, это нажатие перехватывало: фон окна его закрывал, или открывалось второе окно. Время вводится как
  `09:15` (применяется сразу), `0915` или `915` (при уходе из поля или по Enter); стрелки и колесо окна выбора
  меняют его сразу. Открытие поля без изменений время не отправляет.
- **Редактор пути.** В самом конфигураторе FileNameParamEditor выбирает файл или папку диалогом машины, на которой
  конфигуратор запущен; ввода пути текстом нет. На странице Service Settings Агентино путь вводится текстом или
  выбирается на машине сервиса (раздел 10). Другой хост встроенного конфигуратора, который показывает его не на
  машине сервиса, тоже должен заменить редактор `FileNameParam`.
- **Отказ копирования.** Адаптеры собраны через `TModelCompWrap`. Если адаптер отклоняет `CopyFrom` (например,
  варианта нет в схеме), обёртка копирует объект через архив. Прочитанное значение адаптер игнорирует, поэтому
  настройки не меняются, но `CopyFrom` возвращает `true`. Контроллеры `FileNameParam` и `SchedulerParam` поэтому
  копируют в режиме `CM_STRICT` (разделы 6.8 и 6.9). Контроллеры `EnableableParam` и `SelectionParam` вызывают `SetEnabled` и
  `SetSelectedOptionIndex` и передают их отказ дальше (например, если настройки недоступны или вариант
  выключен). Неизменённое значение они не применяют: так полный экспорт импортируется и в модели, состояние
  которых изменить нельзя.
- **Уровни трассировки.** В редакторе сервиса Агентино уровни от 0 до 4, а в схеме Puma — до 2. Уровень без
  варианта агент заменяет ближайшим меньшим (раздел 10).
- **Группа Log в GraphQL сервера.** Для `ITracingConfiguration` нет контроллера представления, поэтому раздела Log
  нет в `GetServerSettings` / `SetServerSettings` самого сервера (не было и раньше).
- **Умолчание на приложение.** Умолчания приложения задаёт `SETTINGS_DEFAULTS` при сборке архива (раздел 7). Значение
  адаптера без настроек (`DefaultValue`, атрибуты) по-прежнему задаёт ACC.
- **Проверка схемы.** При сборке и загрузке проверяются дерево узлов, их типы и умолчания (раздел 4.2). Не
  проверяется то, что зависит от машины: существование файлов путей, доступность хранилища секретов. Без Node.js
  схема при сборке не проверяется.
- **Дублирование.** Путь и умолчание записаны и в схеме, и в адаптере (`DefaultValue`). Имена и описания — и в
  схеме, и в композите ACC.
- **Без архива.** Параметры схемы недоступны: адаптеры отдают `DefaultValue`, а конфигуратор не показывает их
  группу. Архив обязателен при развёртывании.
- **Выбор архива конфигуратором без агента.** Запущенный сам по себе, конфигуратор работает с файлом основного
  сервера. Если в папке несколько архивов со схемой (у Puma — PumaServerPg, PumaServerPgTest, PumaServerSl и
  PumaServerSlTest), он берёт первый по имени. Задайте `ArchivePath`, если схемы различаются. Агент передаёт
  сервис сам (раздел 6.7).
- **Старый конфигуратор.** Собранный до `--settings-file`, конфигуратор пропускает этот ключ. Для тестового
  сервера он покажет и сохранит настройки основного сервера, как раньше.
- **Плагины в агенте.** Плагин настроек, загруженный внутри агента (PumaSettingsPlugin), архив сервиса не находит.
- **Создание JSON.** Файл появляется при первом обращении к настройкам, а не при запуске приложения.
- **XML-копия.** Сервис пишет её при изменении настроек во время работы и при штатной остановке (выход по `q` в
  консоли). При запуске и при принудительном завершении он её не пишет; агент Агентино на Windows сервис
  завершает принудительно. Изменения, сделанные при остановленном сервисе, до этого в копию
  не попадают, и откат их не видит (раздел 9).
- **SSL.** При включённом SSL схема требует пути сертификата и ключа (`requiredWhen`, раздел 4.2), но не проверяет,
  что файлы есть и читаются: сервер с такими настройками не слушает порт (раздел 6.10). Конфигуратор задаёт
  значения по одному и пустой путь не отклоняет, остаётся предупреждение при чтении. Пароль ключа после отката на старую версию пуст: он в хранилище секретов,
  и зашифрованный ключ старая версия не прочитает, пока пароль не введён снова. Относительный путь к сертификату в
  старом XML прежний сервер открывал от своей рабочей папки, а перенос считает его от папки XML: проверьте такие
  пути после переноса.
- **Аудит.** Изменение JSON при работающем сервере (запись агентом, правка файла) попадает в аудит изменений
  настроек (`SettingsAudit`, событие `ConfigurationChanged` с изменёнными параметрами, без автора), если
  `ServerSettingsAdministration` создаётся при старте сервера (`Flags="1"`, см. ServerSettings.md). Изменение при
  остановленном сервере (так сохраняет агент, когда сервис не запущен или перезапускается) сервер сообщает при
  следующем запуске (`Changed while the application did not run: ...`), если у аудита задан `SettingsFilePath`: он
  сравнивает настройки с состоянием прошлого запуска в `<имя>.audit.json`. Автора у таких событий нет; удалённый
  файл состояния скрывает изменения до следующего запуска. Автора правки через Агентино записывает сервер Агентино в
  свой журнал аудита: `ConfigurationChanged` (сервис, агент, пользователь, изменённые параметры без значений, причина
  отказа), `ServiceMasterKeyImported` (восстановление мастер-ключа из файла восстановления),
  `ServiceMasterKeyExported` (выгрузка файла восстановления) и `ServiceMasterKeyRotated` (новый мастер-ключ); событие сервиса с ним
  связывается по времени и сервису.
