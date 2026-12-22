# JQML v4: how items are kept light and how fast it is

What the engine of `Tools/JQML/v4` does so that a page with thousands of items stays fast, and how to measure it.

## Items

- **No item is a dictionary.** V8 turns an object into a slow hash table when properties are added to it after it is made. An item
  gets no properties of its own after its constructor:
  - The declared properties, signals, aliases, enums and functions of a QML definition are accessors on a prototype made once per
    definition (`Engine.layer`). An item is made with `Reflect.construct` on the prototype of its whole chain of definitions.
  - The values of declared properties are in `$custom`, an object whose fields are made in one order for every item of a type
    (`storeFor`), never by `Object.create(null)`.
  - `index` of a delegate is an accessor of a prototype of its own (`indexLayer`), the value is in `$custom`.
  - The emitter of a signal is kept in its signal record, the `nameChanged` signals of declared properties in `$chgSigs`, the functions
    in `$fns`. None of them is defined on the item.
- **Scripts are shared.** A binding, a handler or a function is compiled once per text and shape of its scope (`compileRaw`,
  `shapeId`) and called as `fn.call(item, scope)`. The definition keeps the function of the last shape (`compileFor`), so a delegate made
  a thousand times looks its scripts up once.
- **Bindings have one shape** (`class Binding`). A binding runs again only when it was marked after its last run (`marked`, `ran`).

## Frames

- The scene position of an item is worked out from its parents when it is asked for (`$sx`, `$sy`), not stored on every move.
- A ListView does not draw the delegates of its cache buffer that are wholly outside of it (as `FxViewItem` culls them in Qt).
- The sizes of plain text are kept until the text, its font, its width or its padding change (`Text.$metrics`).
- The order of children by `z` is kept until a child or a `z` changes (`zEpoch`).
- The main font of the `Style` is read once per frame (`Engine.mainFontFamily`).
- A read of a size or a position lays the scene out only when the item or an item above it has work queued (`$ensureGeometry`):
  a cell made in another row does not move it. While the device table shows its rows this leaves 104 of 907 layouts.
- The ids of a scope are an object of a fixed shape (`idsFor`), and the facts of a property of a definition (its path, the name of
  its signal, its constant value) are worked out once (`propFact`).
- Change handlers are polled from a plan made when the handlers change: geometry handlers only for the items that moved, handlers of
  declared properties never (they run at assignment).

## Measuring

The IotPlatform device table (the `Table` control, 24 columns, 40 px rows, cache buffer 500, 500 rows):

```
node --expose-gc --allow-natives-syntax Tools/JQML/v4/test/bench-iot.mjs [--rounds 7] [--profile build|reload|step|jump|redraw]
```

It needs `IotPlatform` next to `ImtCore`. `--profile` writes a CPU profile of the phase to the temporary folder.

Results on one machine (Node 22, median of the warm rounds, ms):

| Phase | Before (2231ba7585) | Now |
|---|---|---|
| build | 877 | 573 |
| reload | 64.7 | 41 |
| wheel step | 12.96 | 5.9 |
| scroll bar jump | 20.8 | 17.9 |
| redraw | 2.90 | 1.07 |
| items kept as dictionaries | 928 of 3737 | 0 |
| heap | 97.8 MB | 77.6 MB |

The same scenario in a browser with WebGL 2 (each frame waits for the GPU with `gl.finish()`): build 646 → 493, reload 50 → 39,
step 10.2 → 4.9, jump 16.9 → 15.0, redraw 3.3 → 1.7.

## Another model

A view with `reuseItems` that gets another model keeps its delegates and hands them to the rows of the new model, the first to the
first. Qt makes them anew (`ListView_035_reuse_model_replaced` fails on purpose): a delegate keeps what it remembered of its old row.
Making them anew (c6c1c0742f) cost the meters page of IotPlatform, which puts a new model into its table at every page of 500 rows
and at every address chosen in the tree, 1.3 to 1.5 s of browser work against 0.1 to 0.2 s (debug server, 1500 x 900). Handing them
on in reverse order, as the pool did before c8c8ca6b24, made the Print Process dialog of Rosa send requests without end; in order it
sends 3. A page that puts new rows into the same model (`clear()` and `createFromJson()`) keeps its delegates either way.

## What is left

Most of the time of building and scrolling the table is making the cells (`createObject` of a cell delegate for each of 24 columns of
a row, `TableRowViewer.fillRowCells`) and running their bindings and handlers. The interpretation of the definitions in
`createItem` (`applyProperty`, `declareProperty`, `setValue`) and the name lookups of the scripts are the next places to win.
