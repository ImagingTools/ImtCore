# Changelog of document revisions

Each revision of a document can carry its changelog: the list of changes of the operation that created the revision.
The changelog is stored in the database with the revision, in the same transaction, and every client reads it with
`imtbase::IRevisionController::GetRevisionInfoList`.

## Format

A change is an `imtbase::IOperationDescription`: operation type, key, key name, old value, new value. The changes of
an operation are `imtbase::COperationDescription` objects (type `OperationInfo`) in the changes collection of the
operation context (`imtbase::IOperationContext::GetChangesCollection`).

`imtbase::COperationChanges` converts the changes collection to JSON and back:

```cpp
// Write
QByteArray json = imtbase::COperationChanges::ToJson(operationContextPtr, versionInfoPtr);

// Read
imtbase::CObjectCollection changes;
if (imtbase::COperationChanges::FromJson(revisionInfo.changes, changes)){
	for (const QByteArray& id : changes.GetElementIds()){
		imtbase::IObjectCollection::DataPtr dataPtr;
		if (changes.GetObjectData(id, dataPtr)){
			auto changePtr = dynamic_cast<const imtbase::IOperationDescription*>(dataPtr.GetPtr());
			...
		}
	}
}
```

`IRevisionController::RevisionInfo::changes` holds this JSON, empty if the revision has no changelog.

## Generating the changes

The changes come from an `imtbase::IDocumentChangeGenerator`, usually derived from
`imtbase::CDocumentChangeGeneratorCompBase`. That base reads the stored version of the document from its collection
and calls `CompareDocuments(old, new)`.

There are two places where the generator runs:

- **In the collection** (`CSqlDatabaseObjectCollectionComp`, reference `DocumentChangeGenerator`). Before an object is
  created (`Create`) or changed (`Update`), the collection generates the changes if the operation context has none. The
  new context takes over owner, tenant and description of the given one. This covers every way of writing: GraphQL,
  desktop applications that write directly, imports.
- **In the caller**, as before: `COperationContextControllerComp` and `CCollectionDocumentServiceControllerComp`
  generate the changes into the operation context. The collection keeps changes that are already there.

## Storing the changes

| Delegate | Storage |
| --- | --- |
| `CSqlDatabaseDocumentDelegateCompBase` and derived | `OperationDescription` in the revision info JSON (as before); returned in `changes` and, for compatibility, in `comment` |
| `CSqlDatabaseDocumentDelegateLegacyComp` | column of the revisions table named by the attribute `RevisionChangesColumnId` |

For the legacy delegate the column is optional. If `RevisionChangesColumnId` is empty (the default), nothing is stored
and nothing changes for existing databases. If it is set, the column must exist: add it with a migration of the
product, for example

```sql
ALTER TABLE "ProductRevisions" ADD COLUMN "Changes" TEXT;
```

## Limitations

- Only revisions written after the change have a changelog.
- Operations that do not write a revision have no changelog: renaming an object or changing its description, and
  restoring a revision with the legacy delegate, which only switches the current revision.

## Comparing revisions

`IDocumentChangeGenerator::CompareDocumentVersions(oldDocument, newDocument, changes, errorMessage)` generates the
changes between any two versions of a document, for example two revisions loaded with
`IRevisionController::GetRevisionData`. The result has the same format as the changelog. If the documents do not
differ, it contains a `NoChanges` entry. `CDocumentChangeGeneratorCompBase` implements it with `CompareDocuments`, so
derived generators support it without changes.

The comparison does not add up the changelogs of the revisions in between: it compares the two versions directly.
So it also works for revisions without a changelog, it shows the result of changes that cancel each other out
correctly, and it uses the fields that the generator logs today.

### Revision dialog (widgets)

`imtgui::CObjectCollectionRevisionDialog` uses the generator if the view delegate has one
(`CObjectCollectionViewDelegate::SetDocumentChangeGenerator`; reference `DocumentChangeGenerator` of
`CStandardCollectionViewDelegateComp`). `CDocumentCollectionViewDelegateComp` has no such reference: one more
attribute exceeds the limit of MSVC for static objects in `InitStaticInfo` (error C2603), so a derived component
sets the generator in `OnComponentCreated`.

- Several revisions can be selected. **Compare** (button and context menu) shows the changes between the two selected
  revisions, from the lower to the higher revision number.
- Context menu of one revision: **Changes of this revision** shows its stored changelog, **Compare with current
  revision** compares it with the current revision.
- The changes are shown in a separate, resizable window (`imtgui::CRevisionChangesDialog`).
- **Restore** is enabled when exactly one revision is selected.

Without a generator the dialog works as before.
