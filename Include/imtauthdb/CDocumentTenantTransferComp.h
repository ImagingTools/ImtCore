// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ACF includes
#include <ilog/TLoggerCompWrap.h>

// ImtCore includes
#include <imtauth/IDocumentTenantTransfer.h>
#include <imtdb/IDatabaseEngine.h>
#include <imtdb/ISqlDatabaseObjectDelegate.h>


namespace imtauthdb
{


/**
	Moves the documents of an SQL collection between spaces by changing their rows in the table "TenantEntityBindings".
	The entity type of the bindings is the table name of the collection's delegate.
*/
class CDocumentTenantTransferComp:
			public ilog::CLoggerComponentBase,
			virtual public imtauth::IDocumentTenantTransfer
{
public:
	typedef ilog::CLoggerComponentBase BaseClass;

	I_BEGIN_COMPONENT(CDocumentTenantTransferComp);
		I_REGISTER_INTERFACE(imtauth::IDocumentTenantTransfer);
		I_ASSIGN(m_databaseEngineCompPtr, "DatabaseEngine", "Database engine of the collection", true, "DatabaseEngine");
		I_ASSIGN(m_objectDelegateCompPtr, "ObjectDelegate", "Delegate of the collection, its table name is the entity type of the bindings", true, "ObjectDelegate");
		I_ASSIGN(m_collectionCompPtr, "Collection", "Collection of the documents, notified when they move", true, "Collection");
		I_ASSIGN(m_tableSchemaAttrPtr, "TableSchema", "Schema of the table TenantEntityBindings", false, "");
	I_END_COMPONENT;

	// reimplemented (imtauth::IDocumentTenantTransfer)
	virtual bool GetDocumentOwners(const QByteArrayList& documentIds, DocumentOwners& owners) const override;
	virtual bool GetUnboundDocuments(const QByteArrayList& documentIds, QByteArrayList& unboundIds) const override;
	virtual bool TransferDocuments(
				const QByteArrayList& documentIds,
				const QByteArray& sourceTenantId,
				imtbase::TenantType sourceTenantType,
				const QByteArray& targetTenantId,
				imtbase::TenantType targetTenantType,
				const imtbase::IOperationContext* operationContextPtr = nullptr) override;
	virtual bool BindDocuments(
				const QByteArrayList& documentIds,
				const QByteArray& targetTenantId,
				imtbase::TenantType targetTenantType,
				const imtbase::IOperationContext* operationContextPtr = nullptr) override;

private:
	/**
		Change the bindings of the documents and tell the collection that its lists changed.
		\param isSystemSpaceChanged The documents come to the space of the system documents or leave it.
	*/
	bool ExecBindingChange(
				const QString& query,
				const QByteArrayList& documentIds,
				bool isSystemSpaceChanged,
				const imtbase::IOperationContext* operationContextPtr);
	QString GetBindingTableName() const;
	QString GetEntityType() const;

private:
	I_REF(imtdb::IDatabaseEngine, m_databaseEngineCompPtr);
	I_REF(imtdb::ISqlDatabaseObjectDelegate, m_objectDelegateCompPtr);
	I_REF(istd::IChangeable, m_collectionCompPtr);
	I_ATTR(QByteArray, m_tableSchemaAttrPtr);
};


} // namespace imtauthdb


