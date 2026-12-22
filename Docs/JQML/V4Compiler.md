# JQML v4: from interpreting definitions to compiled types

The plan of the work that moves JQML v4 from an engine that interprets the definitions of QML at every object it makes to one that
compiles every type once. It follows [V4Performance.md](V4Performance.md), which tells what was done before and how it is measured.

## Why

Showing the 500 rows of the IotPlatform device table costs about 540 ms, about 250 µs per cell; Qt makes such a cell in tens of
microseconds. No function takes more than 5 to 7 % of the time: the cost is spread over making objects, applying their properties one
by one, tracking what every binding reads, writing properties through their change handlers and looking names up in scripts. Every
one of these has to become several times cheaper, which means doing at compile time what is now done at run time.

## Rules

- The engine is changed in place (`Tools/JQML/v4/src`), one milestone at a time. After each one all the comparisons with Qt
  (`node test/desktop/run.mjs`) and the unit tests stay as they were: 516 of 517 (`ListView_035_reuse_model_replaced` is a decision
  about reuse, see V4Performance.md "Another model") and 87 of 88 (`incremental.mjs`).
- Every milestone is measured with `test/bench-iot.mjs` and the numbers are written to V4Performance.md.
- A milestone that does not pay is taken back.

## Milestones

1. **Type plans.** The chain of definitions an object is made from (a component and the use sites over it) is turned once into a plan:
   the prototype and the store of its properties, the renamed definitions of overridden properties, and for every property of every
   level what it is (a declaration, a constant, a binding, a handler, an attached property) with its compiled script, path, signal
   and whether a later level replaces it. Making an object runs the plan instead of `applyProperty` over the definitions.
2. **Ids known at compile time.** The ids of a scope are the ids of the definitions made in it; they are put into the scope when it
   is made, so a script that is compiled knows them. A name that is an id is read from the ids at once, a name that is not is not
   looked for in them.
3. **Properties in slots.** The values of declared properties are fields of the object itself, made by the constructor of the type,
   instead of an object beside it.
4. **Static dependencies.** A binding whose reads are all known at compile time (`id.property`, a property of the object itself)
   subscribes once, when it is made, and runs without recording what it reads.
5. **Subscriptions without sets.** The readers of a property are kept in arrays of the property, not in a map of sets per object.

## What the measurements say about the milestones

Measured on the build of the device table before the milestones (CPU profile, self time; about 760 ms with the profiler):

| Where | Time | What a milestone can take of it |
|---|---|---|
| engine.js | 326 ms | interpreting definitions in createItem, applyProperty, connectHandler, setValue: about 130 ms (milestone 1); tracking reads and marking readers: about 50 ms (milestones 4, 5) |
| items.js | 172 ms | setters and getters, layout, text |
| QML scripts | 141 ms | the code of the controls themselves (TableBase, TableRowViewer, the cell delegates) |
| garbage collector | 40 ms | |

A whole round of the benchmark makes about 680 000 name lookups (`"x" in object`) in scripts, a few tens of milliseconds:
milestone 2 can take little, and waits.

## Against Qt itself

`Tools/JQML/v4/test/bench-create.mjs` makes 3000 table cells (an Item with a Rectangle and a Text, their bindings and a handler) with
`createObject()`, here and, with `QT_QML_RUNNER`, in desktop Qt from the same file:

| Engine | One cell |
|---|---|
| JQML v4 before this work (2231ba7585) | 101 to 121 µs |
| JQML v4 now | 81 to 86 µs |
| Qt 6.12.1 (`qml.exe`, release) | 86 to 92 µs |

Making objects costs as much as in Qt already. The milestones make the engine cheaper around the objects, but a page that makes
thousands of objects stays as slow as it is in Qt; there only making fewer objects helps.

## State

| Milestone | State | Build of the table |
|---|---|---|
| before | | 600 ms |
| 1 | started: the renamed definitions of overridden properties are kept per chain (`overrideCache`); the bindings of an item with many are kept by key (`bindingOf`) | 585 ms |
| 1 | `createItem`, `evaluateFresh` and `settleNewObject` walk their lists by index and copy a list only when a binding of it runs | 565 to 575 ms |
| 1 | the rest not taken: after the caches above, everything `applyProperty` does for the table (declarations, constants, bindings, handlers and the setters they call) is 100 ms of a profiled build of 940 ms; what a plan can take of it (the dispatch, `propFact`, `isAssignable`, the checks of `setValue` and `assign`) is about 35 ms of it, 20 to 25 ms without the profiler, less than two runs of the benchmark differ by | |
| 2 | not taken: tried as a set of the ids each scope can hold (the ids of the document, or of the delegate a scope is made for), put into the shape of a script, so that a name asks only the ids that can have it; the root of the level of the item was not asked when it is the item. The build stayed at 575 to 592 ms: the time of the scripts of the table (TableRowViewer, TableCellDelegateBase, TableBase) is the work of their code, not the lookup of names | |
| 3 | not taken: accessors compiled for each property name (`this.$custom.width` instead of `this.$custom[name]`) made the build slower, 603 ms, and the heap 6 MB larger. The keyed load is not where the time goes, so moving the values into the object would not pay either | |
| 4 | not taken: `depend`, `endTracking` and `unsubscribe` take 32 ms of a profiled build together, about 20 ms without the profiler. A static binding still subscribes once when it is made, so the milestone takes only the check of each read against the reads of the last run: less than 10 ms | |
| 5 | not taken: a build renews the subscriptions of 53 700 bindings with 327 000 reads, and only 12 500 sets of readers are alive after it; keeping the readers in arrays does the same number of operations. `endTracking`, `unsubscribe`, `depend` and `markDirty` take about 30 ms of the 940 ms of a profiled build together | |
