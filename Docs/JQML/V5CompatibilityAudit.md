# JQML v5: роли моделей, локализованный ввод и autofill

Проверка от 15 декабря 2026 года по [ImtCore #1378](https://github.com/ImagingTools/ImtCore/issues/1378), пустым ячейкам Installations → Windows и наложению placeholder на сохранённые данные авторизации.

## Найденные причины и исправления

| Участок | Причина | Исправление |
| --- | --- | --- |
| `QtQml/Models/ModelContext.js` | Прокси делегата реализовывал чтение виртуальных ролей, но не `has`: `model.item` работало, а `'item' in model` возвращало `false`. | `has` проверяет наличие роли независимо от её значения, включая `null` и `undefined`. Служебные `index`, `modelData` и пустое имя роли спискового accessor поддерживаются отдельно. Сам оператор `in` не создаёт зависимость binding, как в нативном Qt. |
| `QtQml/Models/ListModel.js` | `dynamicRoles` сохранял значения строк, но не имена ролей в реестре модели. Адаптер `TableView` получал пустой список ролей. | Имена динамических ролей регистрируются при append/insert/init, set и setProperty. Значения и типы остаются индивидуальными для строк. Это также делает роли последующих строк доступными потребителям реестра, включая SortFilterProxyModel. |
| `QtQuick/Controls/Calendar.js` | Виртуальные индексы массива месяцев отсутствовали на объекте-цели. Методы массива пропускали такие элементы, а обращение к `Symbol.iterator` пыталось преобразовать символ в число. При заполнении календаря представления не получали уведомление, а роли month/year отсутствовали в реестре для TableView. | Добавлен `has` для индексов, числовое преобразование ограничено корректными строковыми индексами. Проверены итерация и `map`. Зарегистрированы month/year; заполнение посылает уведомление о сбросе модели. |
| `Runtime/index.js` | Чтение типа через пространство имён имело fallback к встроенным типам, а оператор `in` этого fallback не видел. | `has` учитывает те же источники типов, без создания singleton. |
| `QtQuick/Validator.js`, `DoubleValidator.js`, `IntValidator.js` | Числовые валидаторы разбирали только C-формат, тогда как `DoubleInputElementView` заменял точку на `Qt.locale().decimalPoint`. | Валидатор получает локаль браузера по умолчанию, учитывает явно заданную `locale`, разделители, цифры и знаки. Общие проверки диапазона и точности работают после преобразования к C-формату; fixup возвращает локализованный текст. |
| `QtQuick/TextField.js` | Значение, вставленное в DOM без `input`, оставляло QML `text` пустым. Обработка CSS autofill только на следующем кадре позволяла промежуточной перерисовке стереть значение. | Синхронизация при нативном focus/blur и немедленно при autofill animation, с повторной проверкой на следующем кадре. Последнее известное DOM-значение отличает внешнюю вставку от ожидающей перерисовки записи из QML. Новых таймеров опроса нет. |

Исправление ModelContext распространяется на ListView, GridView, Repeater и использующие их контролы проекта. В частности, проверки `"item" in rowDelegate.dataModel` в `TableCellDelegateBase.qml` и `TableRowCanvasViewer.qml` больше не требуют обходных решений.

## Область аудита прокси

Проверены все места создания `Proxy` в `Tools/JQML/v5/Runtime` на расхождение чтения виртуального свойства с оператором `in`.

У прокси геометрии в `Core/type.js`, списков детей в `QtQuick/Item.js`, строк ячеек в `QtQuick/TableView.js` и пикселей в `QtQuick/Context2D.js` обработчики `has` уже были. Прокси `ListModel.get`, списков и scoped view в `Core/type.js`, координат/путей карты и шрифта выделения используют свойства реального объекта-цели. Для них отсутствие отдельного `has` не скрывает виртуальные публичные поля. Аудит относится к чтению и `in`; полная совместимость всех операций JavaScript reflection здесь не заявляется.

## Сравнение с нативным Qt

Выполнены одинаковые QML-документы в установленном Qt 6.8.0 MSVC 2022 и в собранном v5. Qt запускался через qml.exe/qmltestrunner.exe с offscreen-платформой.

Добавлены три дифференциальных сценария; совпали все 49 строк результатов:

- `v5_model_role_membership.qml`: 8 строк — Repeater/ListView/GridView/TableView, чтение item, проверки существующих, отсутствующих, null и undefined ролей, служебных ролей, изменение значения существующей роли и отсутствие реактивной зависимости от одного `in`.
- `v5_validator_locales.qml`: 36 строк — C/de_DE/ru_RU/fr_FR/ar_EG, значения LAB, диапазон, точность, группировка, исправление ввода по Enter, экспонента, целые числа и арабские цифры.
- `v5_virtual_model_membership.qml`: 5 строк — типы пространства имён, начальные строки CalendarModel и роли month/year в Repeater и TableView.

Нативное сравнение подтверждает, что сам оператор `in` не создаёт реактивной зависимости binding. Оно также воспроизводит отсутствие начальных строк CalendarModel в подключённом Repeater до исправления уведомления представлений и реестра ролей.

Для запуска на этой машине из `Tools/JQML/v5`:

```powershell
$env:QML = 'D:/Qt/6.8.0/msvc2022_64/bin/qml.exe'
$env:QT_QUICK_BACKEND = 'software'
node tests/diff/run.js tests/diff/cases/v5_model_role_membership.qml tests/diff/cases/v5_validator_locales.qml tests/diff/cases/v5_virtual_model_membership.qml
```

`tests/diff/run.js` теперь запускает инструменты Qt напрямую, без `/bin/sh`, передаёт пути отдельными аргументами, включает вывод Qt в stderr на Windows и учитывает CRLF. Поэтому результаты можно воспроизвести на Windows штатным runner.

Сохраняются следующие границы сравнения:

- У уже созданного делегата Qt 6.8 позднее добавленная роль остаётся недоступной: прямое чтение даёт undefined, `in` — false. В v5 прямое чтение такой роли работало и до этой задачи; новый `has` согласован с этим чтением. Этот отдельный случай не является полным совпадением с Qt 6.8. Он проверен отдельно и не включён в 49 совпавших строк. При этом binding только от `in` не обновляется в обеих реализациях.
- При смене диапазона CalendarModel Qt 6.8 пересчитывает count по прежним датам; это подтверждено нативным запуском и [исходником 6.8](https://raw.githubusercontent.com/qt/qtdeclarative/6.8/src/quicktemplates/qquickcalendarmodel.cpp). В [исходнике 6.12](https://raw.githubusercontent.com/qt/qtdeclarative/6.12/src/quicktemplates/qquickcalendarmodel.cpp) count вычисляется по новым датам, как в v5. Нативный Qt 6.12 здесь не установлен; смена диапазона не входит в подтверждённое совпадение с Qt 6.8.
- Autofill относится к DOM браузера и не имеет прямого аналога в нативном TextInput. Для него остаются браузерные тесты, а не сравнение с desktop Qt.

## Проверка Rosa

Использован локальный `Substrates/SubstrateEditorBase.qml` из указанного дерева Rosa. Для изолированного запуска исключён импорт родительской папки; остальные цепочки контролов взяты из ImtCore. Ответ GraphQL подставлен в Chromium с одной тестовой спецификацией. Исходники Rosa не изменялись.

- Цепочка requestDataModel → HTTP response → optionModelReady → copyMe → ComboBox работает: один запрос, одна строка, currentIndex = 0, currentText = `Specification`. Пустой список из #1378 в этом сценарии **не воспроизведён**, его причина пока не установлена.
- Настоящий `DoubleInputElementView` до исправления при `de-DE` показывал `92,83`, сохранял value = 0 и acceptableInput = false. После исправления строки `92,83`, `3,01`, `-10,04` дают значения 92.83, 3.01, -10.04, acceptableInput = true и не показывают нижнюю подсказку ошибки.
- Изолированная сборка предупреждает об отсутствующих внешних типах `TagFilterDelegate`, `ConversationCollectionView` и ссылке `substrateClassColorEditor` в файле Rosa. Это ограничивает проверку всего продукта, но не указанные проверки модели и числового поля.

Для оставшегося пустого списка нужно воспроизведение в полном приложении с фактическим ответом запроса спецификаций и состоянием specificationOptionManager. Для autofill проверены события и порядок синхронизации в Chromium; конкретное стороннее расширение менеджера паролей не проверялось.

## Изменённые файлы

Все пути runtime ниже относительно `Tools/JQML/v5/`:

- `Runtime/QtQml/Models/ModelContext.js`
- `Runtime/QtQml/Models/ListModel.js`
- `Runtime/QtQuick/Controls/Calendar.js`
- `Runtime/QtQuick/Validator.js`
- `Runtime/QtQuick/DoubleValidator.js`
- `Runtime/QtQuick/IntValidator.js`
- `Runtime/QtQuick/TextField.js`
- `Runtime/index.js`
- `dist/core.js` — пересобран из исходников изолированной ветки PR на актуальном main.
- `tests/unit/ModelRoles.test.js`
- `tests/unit/LocaleValidators.test.js`
- `tests/web/AutofillSyncWeb.test.js`
- `tests/web/LocaleInputWeb.test.js`
- `tests/web/lib.js` — параметр локали для браузерных тестов.
- `tests/diff/run.js` — запуск нативного Qt на Windows.
- `tests/diff/cases/v5_model_role_membership.qml`
- `tests/diff/cases/v5_validator_locales.qml`
- `tests/diff/cases/v5_virtual_model_membership.qml`

Также добавлен этот отчёт `Docs/JQML/V5CompatibilityAudit.md`. Другие незакоммиченные изменения исходного рабочего дерева в PR не включены.

## Автоматические проверки

Из `Tools/JQML/v5`:

```powershell
node compiler/buildcore.js
node --test tests/unit
node --test tests/web
node --expose-gc --test --test-concurrency=1 tests/stress/Bindings.test.js tests/stress/Queues.test.js tests/stress/LargeModels.test.js tests/stress/Scale.test.js tests/stress/Leaks.test.js
```

Браузерные тесты запускаются с доступным Playwright через `JQML_PLAYWRIGHT` и `JQML_REQUIRE_PLAYWRIGHT=1`, чтобы отсутствие браузера не приводило к пропуску проверок. Новые unit-тесты выполняются на исходном runtime и на `dist/core.js`. Проверки LAB в браузере используют `de-DE` и `ru-RU`; unit-тесты дополнительно проверяют явную C-локаль, немецкую и французскую группировку, арабские цифры, изменение локали и локализованный fixup.

Итог после нативного сравнения: 514 unit-тестов, 70 браузерных тестов и 70 стресс-тестов runtime прошли, без пропусков. Стресс-проверки включают большие модели, обновление делегатов, очереди, масштабирование и освобождение объектов. `git diff --check` для затронутых файлов не выявил ошибок пробельных символов.

Проверки повторены в изолированной ветке PR от актуального main. Первый параллельный прогон дал сбой в существующем `Timers.test.js` (порядок срабатывания нулевых таймеров); полный повтор unit-набора без параллельной нагрузки прошёл: 514/514. Файл теста таймеров и реализация таймеров в PR не менялись.

Дополнительно запущен полный `node --expose-gc --test --test-concurrency=1 tests/stress`: до остановки прошли 21 проверка, включая compact runtime. Полный прогон остановлен на длительном `Compiler.test.js`; результат fuzz-теста компилятора не получен. Компилятор в этой задаче не менялся. После остановки отдельно выполнены все перечисленные выше стресс-тесты runtime.

Поведение локали сверено с документацией [IntValidator](https://doc.qt.io/qt-6/qml-qtquick-intvalidator.html), [QDoubleValidator](https://doc.qt.io/qt-6/qdoublevalidator.html) и [реализацией QML-валидаторов Qt 6.8](https://raw.githubusercontent.com/qt/qtdeclarative/6.8/src/quick/util/qquickvalidator.cpp).
