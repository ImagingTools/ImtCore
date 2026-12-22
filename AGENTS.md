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

### Reuse existing code and preserve behavior

- Before adding a helper or override, check the base class, sibling implementations and shared libraries such as Acf, imtbase and imtdb. Reuse an existing implementation when its behavior matches. Omit overrides that only repeat the inherited behavior.
- When several callers need the same logic, share it in the closest common module. Keep domain-specific rules in their owning module. Before merging similar code, compare defaults, missing and empty values, error handling and side effects.
- Keep behavior changes separate from cleanup. Preserve which field supplies each value and which writes, revisions and notifications an operation produces. For example, keep collection metadata distinct from document fields unless their contract explicitly links them.
- Add public methods and components only for a concrete use case. For each new QML file, verify how the application will package and load it.
- Before deleting apparently unused code, check dependent repositories, component registrations and runtime loading. For QML, check resource aliases, file paths and dynamic loaders as well as `qmldir` and `.qrc`. If usage is uncertain, keep the file and report the uncertainty.

### Core design principles

Apply these principles when designing a new system or changing an existing architecture. Verify them before requesting review.

- **Design for large data volumes.** Where data can grow, estimate the expected volume and bound memory use and data transfer per request or batch. Filter at the source and use pagination, streaming, or batch processing as the operation allows.
- **Optimize SQL from the start.** Design queries and indexes together. Check existing indexes against filters, joins, and sort order, including tenant scope. Add missing indexes in the same change and verify query plans on representative data. Avoid N+1 queries.
- **Enforce tenant isolation.** Define which data is shared and which belongs to a tenant. Derive tenant scope from trusted context and enforce it on reads and writes, including in caches and background jobs. Deny tenant-scoped operations when the scope is missing or unauthorized. Test that one tenant cannot read or modify another tenant's data.
- **Review every solution for security.** Identify trust boundaries and potential misuse during design. Before review, verify input validation, authorization, and protection of sensitive data, including in logs and error responses. Add negative tests for relevant failure and abuse cases.

## 7. Be careful with security and dependencies

- Never add secrets, tokens, credentials, or personal data to code, logs, tests, or documentation.
- Treat authentication, authorization, and access-control changes as sensitive.
- Do not add new dependencies unless there is a strong justification.

## 8. Communicate clearly

- State assumptions clearly when requirements are ambiguous.
- Ask for clarification instead of guessing when needed.
- Summarize what changed, why it changed, and how it was verified.

## 9. UI and UX design principles

### Start with the user's task

- Identify the user's goal, starting point, decisions, and observable signs of success. Review existing workflows, components, and constraints before proposing changes. Preserve familiar interactions where they help users complete the task.
- Keep the current context visible. Users should know where they are, what they are working on, and what their actions will affect.
- Group related information in the order users need it. Separate tasks with different goals, scopes, or consequences. Reveal details as needed, but show anything that could influence a decision before the user commits.
- Use consistent names and placement. Distinguish similar items by the information users need to choose between them. Keep navigation as shallow as the task allows and provide a clear way back.

### Establish a visual hierarchy

- Use alignment, spacing, and typography to convey structure. Leave more space between groups than within each group.
- Emphasize the primary action for the current task. Keep secondary actions discoverable without giving them equal visual weight.
- Use a neutral base and a limited set of accents with consistent meanings. Pair meaningful color cues with text or shape. Use borders, backgrounds, and shadows only when they clarify grouping, depth, or state.
- Match information density to the task. Preserve readability, easy comparison, and adequate interaction targets.
- Make selection, hover, keyboard focus, and disabled states distinguishable, including when several states apply at once.

### Use the shared design system

- Derive all colors and dimensions from `Style` across all components and interaction states. Choose properties by their intended purpose. Equal values in one theme do not make properties interchangeable.
- Bind directly to the active theme so open views respond to theme changes. Calculate adaptive dimensions from available space, measured content, and `Style` properties.
- Verify property names and meanings in the source. If a necessary property is missing, propose an addition to the shared style system. Avoid hard-coded local substitutes.
- Reuse shared components and established interactions. Check the impact on other consumers before changing a shared component.

### Make actions and outcomes clear

- Label actions in the user's language so the outcome is predictable. Keep routine, reversible actions quick. Explain the scope, consequences, and reversibility of high-impact actions before execution.
- Distinguish pending edits from operations that take effect immediately. Show what has already changed and what the user can still undo. Give users a chance to resolve unsaved changes before leaving.
- Respect actual permissions and constraints. When an expected action is temporarily unavailable, explain why and how it can become available.
- Show progress and prevent accidental duplicate requests. Report success only after confirmation. On failure, explain what happened, what was retained, and how to continue. Preserve user input whenever permitted.

### Keep data and context understandable

- Arrange data for recognition and comparison. Keep the relationship between each value and the item it describes clear.
- Show active filters and the scope of each operation. Distinguish selected items, matching results, and the complete data set.
- Show totals only when supported by reliable data. Flag incomplete or stale information when it could affect a decision.
- Distinguish loading, empty data, no matches, restricted access, and failure. Offer an appropriate next step for each state.
- Explain dependencies before validation. Place actionable errors near their cause when the user can correct them.
- Restore the user's working context on return if it remains valid and accessible. Prevent stale results from appearing after a context change.

### Adapt to available space and input methods

- Measure available space and actual content. Account for scaling, localization, and changes in data volume.
- Prioritize content and actions before space becomes limited. Condense secondary details first. Keep hidden options reachable and signal their presence.
- Keep the order of elements stable. Avoid layout shifts during small size changes and data updates. Preserve access to full text and meaningful distinctions when shortening labels.
- Provide accessible names, logical focus order, and keyboard access. Restore focus to a meaningful location after navigation.

### Verify the design

- Walk through the primary task using only the keyboard. Check that the context, next action, consequences, and outcome are clear and that users can return without losing work.
- Check readability, contrast, focus, and state distinctions across supported themes and input methods. Verify that color alone is never required to understand a state.
- Check layouts across supported sizes, languages, and data volumes. Verify recovery from delays, failures, permission changes, and interruptions.
- Report the rationale for design decisions, what you verified in the target environment, and any remaining assumptions or limitations.

## 10. QML implementation rules

- Follow the structure, conventions, and visual style of existing QML files and screens in this repository.
- Use only the project's own controls. Do not use Qt Quick Controls.
- Keep property bindings simple. Do not use block bindings of the form `prop: { ... }`. Use at most a simple ternary expression for conditional bindings.
- Always reference another object's properties, signals, and functions through its explicit `id`.
- Avoid complex syntax and advanced QML constructs. Keep the implementation as simple as possible.

## 11. Preferred output from the agent

When completing a task, the agent should provide:

- A short summary of the change
- The files changed
- Tests run or why tests were not run
- Any remaining risks or follow-up work

## 12. Compositions (`.acc` and `.accl`)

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
