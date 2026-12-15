# Coding Agent Guidelines

These rules apply across the organization unless a repository-specific `AGENTS.md` or other local instructions override them.

## 1. Follow local instructions first

- Always follow repository-specific instructions, coding standards, and workflows.
- If local guidance conflicts with this file, the more specific repository-level guidance wins.

## 2. Work minimally and safely

- Make the smallest change that fully solves the task.
- Avoid unrelated refactors, formatting-only changes, or scope creep.
- Keep pull requests focused and easy to review.
- Preserve backward compatibility unless a breaking change is explicitly required.

## 3. Use the right source of truth

- If the repository depends on parent repositories, shared libraries, or upstream services, check them before guessing behavior.
- Prefer upstream or shared repositories as the source of truth for public interfaces, shared data models, and cross-repository behavior.
- If required context is missing, state what is missing and proceed only with the information available.

## 4. Follow organization-wide structural standards

- Use  the repository `ImagingTools/Acf` as the formatting reference repository.
- Use  the repository `ImagingTools/ImtCore` as the directory structure reference repository.
- QML UIs must follow the structure and style used in  the repository `ImagingTools/ImtCore`.
- Component tests must be organized like in the repository `ImagingTools/Acf`.
- Data model primitives must be implemented like in  the repository `ImagingTools/Acf`.
- Constants of a primitive or other literal type (`int`, `bool`, `double`, `qint64`, enums, `QLatin1StringView`, `std::string_view`) are `constexpr`, not `static const` or `const`. At namespace scope write `constexpr int s_maxDepth = 8;` without `static`, because `constexpr` already gives internal linkage. In a header shared by several files use `inline constexpr`, in a class `static constexpr`. `const` or `static const` stays for types that cannot be `constexpr`, such as `QString`, `QByteArray` and `QStringLiteral`, and for a value computed at run time. Align the `=` with tabs within a group of consecutive constants. When you change a file, bring its old constants to this rule in the same change.

## 5. Keep documentation in /Docs

- Store all documentation, including `.md` files, under `/Docs`.
- Organize documentation into appropriate subdirectories within `/Docs`.
- Do not place documentation at the repository root unless there is a documented exception.

## 6. Maintain quality

- Understand the existing code path before changing it.
- Update or add tests when behavior changes.
- Check impacted call sites, configs, and data formats.
- Do not leave known breakage unresolved.
- For server-side changes, go through `Docs/Development/ServerChangeChecklist.md` before writing the code and again before asking for review.

## 7. Be careful with security and dependencies

- Never add secrets, tokens, credentials, or personal data to code, logs, tests, or documentation.
- Treat authentication, authorization, and access-control changes as sensitive.
- Do not add new dependencies unless there is a strong justification.

## 8. Communicate clearly

- State assumptions clearly when requirements are ambiguous.
- Ask for clarification instead of guessing when needed.
- Summarize what changed, why it changed, and how it was verified.
## 9. QML 
Правила написания QML
При изменении QML-кода обязательно соблюдай следующие ограничения:
 
весь QML пиши по аналогии с уже существующими QML-файлами в репозитории;
не использовать QML Quick Controls, только собственные controls проекта;
не использовать конструкции вида prop: { ... };
допускаются только максимально простые конструкции, максимум тернарные операторы;
обращения к свойствам, сигналам и функциям других типов — строго через id;
не использовать сложный синтаксис и сложные QML-конструкции;
максимально упрощать код и сохранять стиль существующих экранов.

## 9. Preferred output from the agent

When completing a task, the agent should provide:

- A short summary of the change
- The files changed
- Tests run or why tests were not run
- Any remaining risks or follow-up work

## 10. Compositions (`.acc` and `.accl`)

- Servers and applications are assembled from components in `.acc` composites, not in code. Prefer a configurable component over a subclass of one-line overrides.
- Attributes, references and factories set in an `.acc` follow the declaration in the component header (the `I_ATTR`, `I_TEXTATTR`, `I_REF`, `I_FACT` macros), not the C++ type behind it. This applies to the `Type` of an attribute and to its multiplicity and interface. Check the component header, or a composition that already uses the same component, before writing an entry.

### Layout of a composition

A composition is a visual schema. Every `.acc` has a sibling `.accl` with a `PositionMap` of `X`/`Y` per element, and one more `PositionMap` per `EmbededRegistry` (spelled like that in the files). When a change adds, removes or renames components in an `.acc`, change its `.accl` in the same commit: the layout is part of the work, not a cosmetic follow-up. A change that only edits attributes or connections of existing components does not need an `.accl` change.

- **Every element has an entry, and nothing else does.** A new element gets a position. A removed or renamed element loses or changes its entry. Embedded registries have their own `PositionMap` with their own origin, never the coordinates of the parent.
- **Grid and canvas.** `X` and `Y` are multiples of 25, never negative, and inside the extent the existing compositions use: `X` up to about 1300, `Y` growing downwards, preferably not beyond 900. Never place elements at `0, 0`, at a default, or outside the canvas.
- **No two elements on one spot or on top of each other.** Keep at least 175 between elements in one row and at least 75 between elements in one column, which is one row of the editor grid. The usual spacing is 250 and 125.
- **Layers, top to bottom.** Entry and aggregating components (demultiplexers, joiners, root handlers) go on the top rows, the components they use below them, and leaf components (parameters, locations, constants) at the bottom. Components of the same role share a row. Put a new element next to the one that references it, in the free slot of its role, so that the connections stay short.
- **Group instead of stacking.** A registry has about 5 elements, up to 25 at most. Once it grows beyond about 12 or contains a group that belongs together (a repository with its delegate and extractors, a handler with its permissions and headers provider), make that group its own composition: an embedded registry placed as one element, or a new `.acc` / `.accl` pair next to the others. Do not append a feature to the end of a large flat registry, and do not pile it into one corner of the canvas.
- **Touch only what the change touches.** Do not move untouched elements, and do not re-align a composition on the side. If a registry has to be reorganized, do it in its own commit and say so.
- **Check before you finish.** In each `.accl` you changed: every element of the `.acc` has exactly one entry, no coordinates repeat, all values are on the 25 grid and inside the canvas, and the spacing rule holds. Report what you checked. If you could not open the schema in the editor, say the layout is unchecked visually.
- **Fix broken layouts you find.** Many existing compositions have elements at `0, 0`, outside the canvas, off the grid or on top of each other. When you change a composition and find such a layout, fix the affected elements in the same change, or in a separate commit if there are many, and say so in the summary. This is the exception to the rule above about not moving untouched elements.
