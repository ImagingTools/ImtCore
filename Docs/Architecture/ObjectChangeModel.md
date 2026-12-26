# Object change model

Status: the interfaces, their standard implementation and the storage format exist in `imtbase`. Nothing uses them
yet: `IOperationDescription`, the generators and the stored changelogs are unchanged.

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

`GetRevisionObject` loads the linked object as it was in the revision, with the `IRevisionController` of the
collection. `GetLinkedObject` of the base interface does not know the revision and returns the object as it is now.

### Comparators

`IObjectComparator` creates the difference of two values (`CompareObjects`) for the types it knows
(`IsComparisonSupported`). The comparator of a document walks its parts, uses the comparators of the parts and
returns an `ICompositeDifference`. Today `IDocumentChangeGenerator::CompareDocuments` does all of this in one
place, for one document type, and produces text.

Whether a difference is stored or created again when it is shown is a decision per type:

- created again: the values or links are enough;
- stored: the comparison is expensive, or the result must stay as it was when the change was made, even if the
  comparison changes later.

## Implementation

| Class | Role |
|---|---|
| `CObjectChange` | standard `IObjectChange`; stores the values and the difference with their types |
| `CCompositeDifference` | standard `ICompositeDifference`: a list of `CObjectChange` |
| `CRevisionObjectLink` | standard `IRevisionObjectLink` |
| `CObjectChangeFactory` | creates the values and differences when an entry is read |
| `CUnknownObject`, `CUnknownObjectDifference` | placeholders of stored objects that cannot be created again |

```cpp
// Write
imtbase::CObjectChange change;
change.SetChangeTypeId("Change");
change.SetKey("Threshold");
change.SetOldValue(iser::IObjectUniquePtr(new iattr::CRealAttribute(10)));
change.SetNewValue(iser::IObjectUniquePtr(new iattr::CRealAttribute(12.5)));

imtbase::CCompositeDifference changelog;
changelog.AddChange(change);
changelog.Serialize(writeArchive);

// Read
imtbase::CObjectChangeFactory factory(collectionPtr);
factory.RegisterFactory<istd::TSingleFactory<iser::IObject, CMaskDifference>>(CMaskDifference::GetTypeName());

imtbase::CCompositeDifference storedChangelog(&factory);
storedChangelog.Serialize(readArchive);
```

### Factory

The reader passes an `iser::IObjectFactory` to the entry; there is no global registry. `CObjectChangeFactory` knows
the composite difference, the link and the simple values of `iattr` (text, ID, integer, real, boolean). A product
registers its own types in it. Nested composite differences use the factory of the entry that holds them.

The link does not store its collection. `CObjectChangeFactory` sets the collection of the reader, normally the one
whose revisions hold the entries. Links into other collections are therefore not supported yet.

## Persistence

An entry is read by later versions of the software. Each value and each difference is stored as

- `TypeId`: its factory ID, empty if there is no object; and
- `DataSize`, `Data`: its data, a binary ACF archive with its own version information.

`Data` is written as it is to a binary archive and Base64 encoded to a text archive (JSON, XML). Only the outermost
block is encoded, so nested differences are not encoded again at every level.

Because the data is a block of its own, an object that cannot be created again does not make the entry unreadable.
This is the case if the factory does not know its type or the object cannot read its data. The entry then holds a
placeholder that returns the stored type as its factory ID, keeps the data and writes it back unchanged. The
difference placeholder always reports differences, so the values are not taken for equal.

An object without factory ID could never be read again, so storing an entry with such a value fails.

## Open questions

These need a decision or belong to the migration.

- Comparators for concrete types: `IObjectComparator` has no implementation yet.
- Resolving `IRevisionObjectLink::GetValuePath`: this needs, per document type, a way to get a part of the
  document by the path of keys. `GetRevisionObject` returns the whole object until then.
- Rendering: one view per difference type (text "old → new", an overlay mask for a bitmap, ...), and how the
  text description of today becomes one of them.
- Content of `IObjectDifference` beyond `HasDifferences`, for example a measure of how much the values differ.
- Migration of `IOperationDescription`, `COperationDescription`, the generators in ImtCore, and the stored
  changelog format. The plan is to read the changelogs stored today (text values, no difference) as entries whose
  values are text objects and that have no difference, so old revisions still open.
