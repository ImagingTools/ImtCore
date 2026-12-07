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
