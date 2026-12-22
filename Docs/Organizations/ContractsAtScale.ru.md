# Контракты на больших данных

Контракт может связывать группу из десятков тысяч пользователей, список из пятидесяти тысяч людей и организацию с тысячами контрактов. Здесь описано, что сервер читает при таком объёме и чего он не читает. Общая модель контрактов описана в [Contracts.ru.md](Contracts.ru.md), контракты с группами — в [GroupContracts.ru.md](GroupContracts.ru.md).

Правило: число запросов не растёт с числом пользователей, ответов, записей журнала или контрактов. Растёт только число порций.

## 1. Пользователи групп внутреннего контракта

`imtauth::IContractGroupMembers`, реализация `imtauthdb::CContractGroupMembersComp`, элемент `ContractGroupMembers` в `ContractSqlRepository.acc`.

- **Область.** Это связанные группы и все группы ниже них. Дерево разворачивает менеджер (`CContractManagerComp::ReadMemberScope`): у организации мало групп.
- **Таблицы.** Пользователи, членства и ответы соединяются в одном запросе:
  - пользователь активен;
  - у него есть активное членство в организации;
  - в его документе есть одна из групп области: в PostgreSQL `?|`, в SQLite `json_each`;
  - ответ подтягивается `LEFT JOIN` по ключу `contractId.userId`.
- **`ListMembers`.** Страница для GUI: один запрос считает всех, принявших, отказавшихся и подходящих под фильтр, второй читает порцию.
- **`FilterMembers`.** Отбирает пользователей группы из переданного списка. Это подписчики рассылки изменений или получатели порции предложения. Один запрос на 500 ID.
- **`GetUnansweredMemberIds`.** Не ответившие, по курсору `UserId`, для напоминания (`OfferTerms`). Один запрос на порцию 1000.
- **Без компонента** менеджер читает каждого пользователя отдельно. Этот путь оставлен для конфигураций без SQL.

## 2. Журнал контракта

`imtauth::IContractJournal`, реализация `imtauthdb::CContractJournalComp`, элемент `Journal` в `ContractEventSqlRepository.acc`, атрибут `ContractJournal` менеджера.

- **Колонки.** В таблице `TenantContractEvents` добавлены колонки `IsPrivate`, `PeerTenantId` и `SubjectId`.
  - Таблица прежней версии получает их при старте (`CContractEventDbDelegateComp::CreateTableIfNeeded`).
  - Значения заполняются из `Data` порциями по 500 `Id` в одной транзакции с `ALTER TABLE`. Порция записывается одним `UPDATE … FROM (VALUES …)`. Сбой откатывает всё, и следующий старт повторяет заполнение.
  - Запись, которую не удалось прочитать, становится приватной.
  - Индексы: `(ContractId, Time)` для страниц и `(ContractId, Type, SubjectId)` для поиска.
- **Приватность** проверяется в SQL: `IsPrivate = 0 OR TenantId = читатель OR PeerTenantId = читатель`. Запись с `IsPrivate IS NULL` считается приватной. Такая запись может появиться, если старый сервер пишет в уже обновлённую базу. Читатель без организации видит только общие записи.
- **`IContractProvider::ListEvents`** заменил `GetEvents`. Он отдаёт страницу, новые записи первыми, с фильтром по видам событий и общим числом записей. Это два запроса.
- **GQL `GetContractEvents`.** Новый вход `GetContractEventsInput`: `eventTypes`, `offset`, `count` (по умолчанию 50, не больше 500). В ответе `totalCount`. Имена организаций читаются один раз на страницу.
- **Напоминание о дате** (`RecordReminder`) ищет свою запись одним запросом (`FindEvent`) и не читает журнал.
- **GUI.** `ContractJournalPage` сам читает порции по 50 и показывает фильтр по видам: условия и подпись, права, документы, ответы пользователей, внутренние записи. Страница читает журнал, когда её открывают, и после каждого чтения контракта. `ContractView` журнал больше не читает.

## 3. Ответы пользователей

`GetMemberAcceptances(contractId, userIds)` читает ответы только переданных пользователей, порциями по 500. Рассылка предложения читает ответы получателей текущей порции, а не всех.

## 4. Контракты организации

- **`ReadContracts`.** Менеджер берёт контракты из кэша, а остальные читает из SQL-коллекции по `Id` (`CollectionSelection::ReadObjectsByIds`). Это один запрос на 200 контрактов. Так работают:
  - `GetContractsOfParty`;
  - `ReadContractsInStates`;
  - `GetContractsGivingTo`;
  - `GetAudienceContracts`;
  - листание списка.
- **`HasCommonContract`** (канал «общий контракт»). Заключённые контракты обеих организаций отбирает база: `PartyTenantId`, `PartyTenantIds`, продукт и состояние.
- **Незавершённые контракты стороны** (`GetUnendedContractsOfParty`): черновики, переговоры, подпись, отклонённые и заключённые. База отбирает их по стороне, продукту и состоянию. Так читают шаблон ролей (`ApplyRoleTemplate`) и выбор получателей прав (`CollectAllocationTargets`), и завершённые контракты не читаются.
- **Смена получающих групп** находит контракты, дающие организации права, по индексу выдач (`GetContractsGivingTo`), без контрактов, где организация только участник.
- **Контрагенты и кандидаты в стороны** (Puma) считаются и ищутся в базе: `CounterpartyProvider`, `PartyCandidateProvider`. Чтение в памяти осталось только запасным путём.

### Что осталось в памяти

- `CContractRelationshipProvider` и запасные пути контрагентов читают все контракты организации. Запросов немного, но каждый контракт разбирается из JSON.
- Время чтения 5000 контрактов почти целиком уходит на разбор документов, а не на запросы (см. раздел 8).
- Пустая дата раньше разбиралась по формату (`QDateTime::fromString`), около 0,4 мс в Debug. У контракта около 20 дат, и большинство пустые. Acf `CPrimitiveTypesSerializer::SerializeDateTime` теперь сразу возвращает для пустой строки ту же пустую дату.
- Остальное время уходит на JSON-архив Acf: на каждом теге `CJsonReadArchiveBase::BeginTag` копирует объект и ищет ключ дважды.

## 5. Кэш выдач

Кэш контрактов, дающих права (`GetContractsGivingTo`), сбрасывает только сохранение или удаление контракта (`m_contractGeneration`). Ответ пользователя, внутренние данные стороны и записи журнала его не сбрасывают.

## 6. Напоминание о датах

`IContractProvider::GetContractsEndingWithin(days, cursor, count)` отдаёт порцию контрактов, отсортированных по `Id`, после курсора. `CContractReminderComp` обходит их порциями по 200.

Если коллекция не следует курсору, обход останавливается, а не повторяет ту же порцию. Остальные контракты он прочитает при следующей проверке. Курсор работает только с SQL-коллекцией. Другая коллекция отдаёт одну порцию за проверку.

## 7. Тесты

- `ContractSqlTest`, на SQLite, а в PostgreSQL при заданных `TEST_PG_*`:
  - `testGroupMembers_*`: страницы, счётчики, число запросов не зависит от числа пользователей;
  - `testJournal_PagesPrivacyKindsAndAnOlderDatabase`: миграция старой таблицы, приватность, `NULL`, порции, фильтр, `FindEvent` одним запросом;
  - `testContracts_ReadByTheirIdsInPortions`;
  - `testCommonContract_SelectedByBothPartiesAndTheState`;
  - `testEndingContracts_PortionsAfterACursor`;
  - `testDates_EmptyReadAsBeforeAndValuesUnchanged`: пустая дата читается так же, как её давал разбор по формату, записанные даты не меняются;
  - `testBenchmark_LargeData`: замеры раздела 8, запускается при `CONTRACT_BENCH=1`.
- `OrganizationLookupTest`:
  - `testGroupMembers_ReadInTheDatabaseWithTheNestedGroups`;
  - `testMemberAcceptances_OnlyOfTheUsersAskedAbout`;
  - `testGrantCache_KeptByAnswersAndRecordsDroppedByAContract`;
  - `testJournal_PagesAndTheReminderLookupInTheDatabase`;
  - `testReceivedGroups_TellTheContractsGivingPermissions`;
  - `testUnendedContracts_WithoutTheEndedOnesAndTheDraftsOfOthers`.
- Postman (Puma, папка «Group contracts»): `GetContractEvents` с `count`, `eventTypes` и `offset`.
- QML `tst_ContractView`:
  - `test_contractJournalReadsPagesAndFilters`;
  - `test_contractJournalIgnoresLateReadsAndMembers`;
  - `test_theJournalPageReadsWhenShownAndAfterAChange`.

## 8. Замеры

`ContractSqlTest::testBenchmark_LargeData`, SQLite в памяти, сборка Debug. «До» — прежний способ чтения рядом с новым. Для пользователей групп «до» воспроизводит прежние три запроса на пользователя.

| Что | До | После |
|---|---|---|
| Страница из 50 пользователей группы на 10 000 | 2484 мс, 30 000 запросов | 87 мс, 2 запроса |
| Отбор 10 000 подписчиков по группе | — | 197 мс, 20 запросов |
| Страница журнала из 50 000 записей | 74 403 мс, чтение и разбор всех записей | 91 мс, 2 запроса |
| Поиск записи напоминания | то же | 0 мс, 1 запрос |
| 5000 контрактов организации | 44 990 мс, 5000 запросов | 25 запросов: SQL 82 мс, разбор 13 665 мс |

Разбор 5000 контрактов занимал 43 с, из них 40 с — пустые даты. После правки Acf — 13,7 с.

Ограничения замера:

- SQLite в памяти не показывает задержку сети. В PostgreSQL каждый сэкономленный запрос стоит дороже.
- В Release разбор дат и JSON быстрее, поэтому разница «до» и «после» для контрактов там меньше.
