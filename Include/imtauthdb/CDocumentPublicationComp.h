// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ACF includes
#include <ilog/TLoggerCompWrap.h>

// ImtCore includes
#include <imtauth/IDocumentPublication.h>
#include <imtdb/IDatabaseEngine.h>
#include <imtdb/ISqlDatabaseObjectDelegate.h>


namespace imtauthdb
{


/**
	Publishes the documents of an SQL collection in the table "DocumentPublications", which the delegate of the collection
	(imtdb::CSqlDatabaseDocumentDelegateCompBase) creates and reads in its tenant filter.
	The entity type of the publications is the table name of the collection's delegate.
*/
class CDocumentPublicationComp:
			public ilog::CLoggerComponentBase,
			virtual public imtauth::IDocumentPublication
{
public:
	typedef ilog::CLoggerComponentBase BaseClass;

	I_BEGIN_COMPONENT(CDocumentPublicationComp);
		I_REGISTER_INTERFACE(imtauth::IDocumentPublication);
		I_ASSIGN(m_databaseEngineCompPtr, "DatabaseEngine", "Database engine of the collection", true, "DatabaseEngine");
		I_ASSIGN(m_objectDelegateCompPtr, "ObjectDelegate", "Delegate of the collection, its table name is the entity type of the publications", true, "ObjectDelegate");
		I_ASSIGN(m_collectionCompPtr, "Collection", "Collection of the documents, notified when their publication changes", true, "Collection");
		I_ASSIGN(m_tableSchemaAttrPtr, "TableSchema", "Schema of the table DocumentPublications", false, "");
	I_END_COMPONENT;

	// reimplemented (imtauth::IDocumentPublication)
	virtual bool GetPublications(const QByteArrayList& documentIds, Publications& publications) const override;
	virtual bool PublishDocuments(
				const QByteArrayList& documentIds,
				const PublicationInfo& publicationInfo,
				const imtbase::IOperationContext* operationContextPtr = nullptr) override;
	virtual bool WithdrawDocuments(const QByteArrayList& documentIds, const imtbase::IOperationContext* operationContextPtr = nullptr) override;

private:
	/**
		Change the publications of the documents and tell the collection that its lists changed.
	*/
	bool ExecPublicationChange(const QString& query, const QByteArrayList& documentIds, const imtbase::IOperationContext* operationContextPtr);
	QString GetPublicationTableName() const;
	QString GetEntityType() const;

private:
	I_REF(imtdb::IDatabaseEngine, m_databaseEngineCompPtr);
	I_REF(imtdb::ISqlDatabaseObjectDelegate, m_objectDelegateCompPtr);
	I_REF(istd::IChangeable, m_collectionCompPtr);
	I_ATTR(QByteArray, m_tableSchemaAttrPtr);
};


} // namespace imtauthdb


