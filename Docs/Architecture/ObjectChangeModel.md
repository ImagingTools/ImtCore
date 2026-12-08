# Object change model

Status: proposal. The interfaces exist; nothing implements or uses them yet.

## Why

`IOperationDescription` describes a change with the old and the new value as text (`QByteArray`). The text is
only one way to show a value, not the value itself:

- two values cannot be compared again, and a change cannot be shown in another way than the one the generator
  chose when it wrote the entry;
- a value that is not text (a bitmap, a region, a whole parameter set) cannot be described at all;
- only the generator that wrote the entry knows how to read its values.

## Model

A change has three parts. All of them are model objects (`iser::IObject`):

| Part | Interface | Meaning |
|---|---|---|
| Old value | `IObjectChange::GetOldValue` | the value before the change; `nullptr` if there was none |
| New value | `IObjectChange::GetNewValue` | the value after the change; `nullptr` if there is none any more |
| Difference | `IObjectChange::GetDifference` | what differs between the two values; `nullptr` if not stored |

The difference is a model of its own. Its type is not the type of the values. For two `IBitmap` values it can
be a mask of the changed areas and how much they changed; for two texts, a list of insertions and deletions. All
differences share the base `IObjectDifference` (`HasDifferences`).

The text a user reads is created from these objects when the change is shown. It is no longer stored as the
change.

### A changelog is a difference

`ICompositeDifference` is the difference of a value made of parts: one `IObjectChange` for each changed part.
Each part can have a composite difference of its own, so the difference of a document is a tree. Today's flat
changelog with paths such as `Product/Regions/region/Threshold` is this tree folded into a list.

The changelog of a revision is therefore the composite difference between the document of the previous revision
and the document of this revision. Comparing two arbitrary revisions gives the same kind of object.

### Values: the object or a link to it

A value is stored either

- as the object itself, so the entry is self-contained (an export that must not depend on the database); or
- as a link to the value in a revision of an object in a collection (`IRevisionObjectLink`: collection, object ID,
  revision, path of the value in the object). A large value is then not stored again with every change, because
  the revision already holds it.

Both are `iser::IObject`, so the interface does not change. An export replaces every link with the object it
points to. The factory ID of a link is the ID of the link class; the type of the linked value is
`GetLinkedTypeId`. `CObjectLink` cannot be used for this, because it returns the type of the linked object as its
factory ID: a reader would create the linked object instead of the link.

### Comparators

`IObjectComparator` creates the difference of two values (`CompareObjects`) for the types it knows
(`IsComparisonSupported`). The comparator of a document walks its parts, uses the comparators of the parts and
returns an `ICompositeDifference`. Today `IDocumentChangeGenerator::CompareDocuments` does all of this in one
place, for one document type, and produces text.

Whether a difference is stored or created again when it is shown is a decision per type:

- created again: the values or links are enough;
- stored: the comparison is expensive, or the result must stay as it was when the change was made, even if the
  comparison changes later.

## Persistence

An entry is read by later versions of the software. A reader creates the objects again by their factory IDs. An
entry whose value or difference has an unknown factory ID must stay readable: it keeps the type and the stored
data, it only cannot be interpreted.

Changelogs stored today (text values, no difference) are read as entries whose values are text objects and
that have no difference, so old revisions still open.

## Open questions

- Factory registry: where the factories for values, differences and links are registered, and how a reader
  that has no factory for a type keeps the data.
- Resolving `IRevisionObjectLink::GetValuePath`: this needs, per document type, a way to get a part of the
  document by the path of keys.
- Rendering: one view per difference type (text "old → new", an overlay mask for a bitmap, ...), and how the
  text description of today becomes one of them.
- Content of `IObjectDifference` beyond `HasDifferences`, for example a measure of how much the values differ.
- Migration of `IOperationDescription`, `COperationDescription`, the generators in ImtCore, and the stored
  changelog format.
