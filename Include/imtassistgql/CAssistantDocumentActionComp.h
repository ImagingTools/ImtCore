// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ImtCore includes
#include <imtdb/IDocumentActionJournal.h>
#include <imtbase/IObjectCollection.h>
#include <imtbase/ITransactionManager.h>
#include <imtdb/ISqlDatabaseObjectDelegate.h>
#include <imtassistgql/CGqlAssistantActionCompBase.h>


namespace imtassistgql
{


/**
	Assistant actions on the document actions of the confirmed changes (attribute \c Kind):
	- \c list: \c changes.list, the latest document actions of the user in the organization and whether they can be rolled back;
	- \c rollback: \c changes.rollback, rolls a document action back as a whole after the user confirmed the preview.

	A rollback writes the former revisions of the documents again as new revisions and removes the documents the
	document action created; it is itself a document action (origin "rollback"). Only documents of the configured collections
	are rolled back: the collections with revisions whose delegate records the documents in the journal.
	Document actions that removed or restored documents are not rolled back: removing a document also changed references
	in other documents and its bindings, which restoring the document does not bring back.

	The checks before a rollback:
	- the document action belongs to the organization of the request and to the user (or the user holds RollbackAnyPermission);
	- every document is in the state the document action left it in (else it was changed later and the rollback is refused);
	  the write of each document checks its revision again in its transaction (optimistic check), so a document changed
	  between the check and the write is not overwritten: the rollback stops at the first document it cannot write;
	- the user holds the configured edit permission (restore a revision) or remove permission (remove a created document)
	  of the collection of every document; the collections are written directly, not through the GraphQL handlers.

	Without a TransactionManager the documents written before a failure stay rolled back (the rollback is then a partial
	document action); with one, the whole rollback is cancelled.

	Writes of the domain logic of a delegate to other documents (for example the members of a group in the user
	documents) are not recorded; rolling back the document lets the same domain logic adjust them again.

	\ingroup imtassistgql
*/
class CAssistantDocumentActionComp: public CGqlAssistantActionCompBase
{
public:
	typedef CGqlAssistantActionCompBase BaseClass;

	enum
	{
		MAX_CHANGE_SETS = 20,
		MAX_DOCUMENTS = 200
	};

	I_BEGIN_COMPONENT(CAssistantDocumentActionComp);
		I_ASSIGN(m_kindAttrPtr, "Kind", "list or rollback", true, "list");
		I_ASSIGN_MULTI_0(m_collectionsCompPtr, "Collections", "Collections whose documents can be rolled back, in the order of Delegates", false);
		I_ASSIGN_MULTI_0(m_delegatesCompPtr, "Delegates", "Document delegates of the collections: table and revisions", false);
		I_ASSIGN_MULTI_0(m_editPermissionsAttrPtr, "EditPermissions", "Permission per collection needed to restore a former revision", false);
		I_ASSIGN_MULTI_0(m_removePermissionsAttrPtr, "RemovePermissions", "Permission per collection needed to remove a document the document action created", false);
		I_ASSIGN(m_transactionManagerCompPtr, "TransactionManager", "Optional: transaction over the database of the collections, so a rollback is written as a whole or not at all; it must disable the internal transactions of all Collections", false, "TransactionManager");
		I_ASSIGN(m_rollbackAnyPermissionAttrPtr, "RollbackAnyPermission", "Permission needed to list and roll back the document actions of other users", true, "/Administration/Assistant/RollbackAny");
	I_END_COMPONENT;

	CAssistantDocumentActionComp();

	// reimplemented (imtassist::IAssistantAction)
	virtual QByteArray GetActionId() const override;
	virtual QString GetDescription() const override;
	virtual ActionKind GetActionKind() const override;
	virtual const imtassist::CParameterSchema& GetParameterSchema() const override;
	virtual const imtassist::CParameterSchema& GetResultSchema() const override;
	virtual bool CheckAccess(const imtassist::CAssistantRequestContext& context, const QJsonObject& parameters) const override;
	virtual ExecutionStatus Execute(
				const imtassist::CAssistantRequestContext& context,
				const QJsonObject& parameters,
				Result& result,
				QString& userError) override;
	virtual ExecutionStatus PrepareChange(
				const imtassist::CAssistantRequestContext& context,
				const QJsonObject& parameters,
				ChangePreview& preview,
				QString& userError) override;
	virtual ExecutionStatus ApplyChange(
				const imtassist::CAssistantRequestContext& context,
				const QJsonObject& parameters,
				const QByteArray& stateToken,
				Result& result,
				QString& userError) override;

protected:
	/**
		What a rollback does with one document: the state before the first and after the last entry of the document action.
	*/
	struct DocumentPlan
	{
		int collectionIndex = -1;
		QByteArray documentId;
		imtdb::IDocumentActionJournal::EntryOperation firstOperation = imtdb::IDocumentActionJournal::EO_UNRECORDED;
		qlonglong revisionBefore = -1;
		qlonglong revisionAfter = -1;
		imtdb::IDocumentActionJournal::DocumentState currentState;
		QString name;
	};

	/**
		Group the entries by document and check that the document action can be rolled back at all.
		\param reason	Why not, for the user.
	*/
	bool CreatePlan(const QList<imtdb::IDocumentActionJournal::Entry>& entries, QList<DocumentPlan>& plan, QString& reason) const;

	/**
		Everything checked before a rollback: document action, owner, state, entries, current documents and permissions.
	*/
	ExecutionStatus PrepareRollback(
				const imtassist::CAssistantRequestContext& context,
				const QByteArray& documentActionId,
				imtdb::IDocumentActionJournal::DocumentActionInfo& info,
				QList<DocumentPlan>& plan,
				QString& userError) const;

	/**
		Roll one document back with the operation context of the rollback.
	*/
	bool RollbackDocument(const DocumentPlan& documentPlan, const imtbase::IOperationContext& operationContext, QString& error) const;

	static bool IsChanged(const DocumentPlan& documentPlan);
	static QByteArray CreateStateToken(const QByteArray& documentActionId, const QList<DocumentPlan>& plan);
	static QString GetStateName(imtdb::IDocumentActionJournal::DocumentActionState state);

private:
	enum Kind
	{
		K_LIST,
		K_ROLLBACK
	};

	Kind GetKind() const;
	int FindCollection(const QByteArray& tableSchema, const QByteArray& tableName) const;
	QByteArray GetEditPermission(int collectionIndex) const;
	QByteArray GetRemovePermission(int collectionIndex) const;

private:
	I_ATTR(QByteArray, m_kindAttrPtr);
	I_MULTIREF(imtbase::IObjectCollection, m_collectionsCompPtr);
	I_REF(imtbase::ITransactionManager, m_transactionManagerCompPtr);
	I_MULTIREF(imtdb::ISqlDatabaseObjectDelegate, m_delegatesCompPtr);
	I_MULTIATTR(QByteArray, m_editPermissionsAttrPtr);
	I_MULTIATTR(QByteArray, m_removePermissionsAttrPtr);
	I_ATTR(QByteArray, m_rollbackAnyPermissionAttrPtr);

	imtassist::CParameterSchema m_listParameterSchema;
	imtassist::CParameterSchema m_listResultSchema;
	imtassist::CParameterSchema m_rollbackParameterSchema;
	imtassist::CParameterSchema m_rollbackResultSchema;
};


} // namespace imtassistgql


