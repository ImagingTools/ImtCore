// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ACF includes
#include <ifile/IFilePersistence.h>

// ImtCore includes
#include <imtauth/IContractDocumentFilter.h>
#include <imtauth/ITenantFilterParam.h>
#include <imtbase/IComplexCollectionFilter.h>
#include <imtdb/IDocumentActionJournal.h>
#include <imtbase/IRevisionController.h>
#include <imtdb/CSqlDatabaseObjectDelegateCompBase.h>
#include <imtdb/IJsonBasedMetaInfoDelegate.h>
#include <imtdb/IDependentMetaInfoController.h>
#include <imtdb/ISqlJsonXPathExtractor.h>
#include <imtcol/CDocumentCollectionFilter.h>
#include <imtcol/CDocumentIdFilter.h>


namespace imtdb
{


struct RawSqlExpression
{
	QString sql;
};


class CSqlDatabaseDocumentDelegateCompBase:
			public imtdb::CSqlDatabaseObjectDelegateCompBase,
			virtual public imtbase::IRevisionController,
			virtual public imtdb::IDependentMetaInfoController
{
public:
	typedef imtdb::CSqlDatabaseObjectDelegateCompBase BaseClass;
	
	static const QByteArray s_idColumn;
	static const QByteArray s_typeIdColumn;
	static const QByteArray s_documentIdColumn;
	static const QByteArray s_nameColumn;
	static const QByteArray s_descriptionColumn;
	static const QByteArray s_documentColumn;
	static const QByteArray s_dataMetaInfoColumn;
	static const QByteArray s_addedColumn;
	static const QByteArray s_lastModifiedColumn;
	static const QByteArray s_stateColumn;
	static const QByteArray s_revisionInfoColumn;
	static const QByteArray s_ownerIdKey;
	static const QByteArray s_ownerNameKey;
	static const QByteArray s_operationDescriptionKey;
	static const QByteArray s_revisionNumberKey;
	static const QByteArray s_checksumKey;
	static QSet<QString> s_filterableColumns;

	I_BEGIN_BASE_COMPONENT(CSqlDatabaseDocumentDelegateCompBase)
		I_REGISTER_INTERFACE(imtbase::IRevisionController);
		I_REGISTER_INTERFACE(imtdb::IDependentMetaInfoController);
		I_ASSIGN(m_useDataMetaInfoAttrPtr, "UseDataMetaInfo", "If true - documents will be searched and sorted by the 'DataMetaInfo' column,\n else - otherwise according to the contents of the 'Document' column", true, false);
		I_ASSIGN(m_useTenantEntityBindingsAttrPtr, "UseTenantEntityBindings", "If true - the documents are isolated by tenant: a new document is bound to the organization of the session, outside of organizations to the user, and the lists show only the documents of that tenant. Set false (e.g. for Users) for a collection without isolation.", true, true);
		I_ASSIGN_MULTI_0(m_documentFactoriesCompPtr, "DocumentFactories", "Factory list used for creation of the new document instance according to the given type-ID", true);
		I_ASSIGN(m_metaInfoCreatorCompPtr, "MetaInfoCreator", "Creator of metainformation of object data", false, "MetaInfoCreator");
		I_ASSIGN(m_jsonBasedMetaInfoDelegateCompPtr, "JsonBasedMetaInfoDelegate", "Delegate for converting document metainfo to JSON representation", false, "JsonBasedMetaInfoDelegate");
		I_ASSIGN(m_sqlJsonXPathExtractorCompPtr, "SqlJsonXPathExtractor", "SQL json X-Path extractor", false, "SqlJsonXPathExtractor");
	I_END_COMPONENT

	// reimplemented (icomp::CComponentBase)
	virtual void OnComponentCreated() override;

	// reimplemented (imtdb::ISqlDatabaseObjectDelegate)
	virtual QByteArray GetCountQuery(const iprm::IParamsSet* paramsPtr = nullptr) const override;
	virtual QByteArray GetObjectIdFromRecord(const QSqlRecord& record) const override;
	virtual QByteArray GetSelectionQuery(
				const QByteArray& objectId = QByteArray(),
				int offset = 0,
				int count = -1,
				const iprm::IParamsSet* paramsPtr = nullptr) const override;
	virtual istd::IChangeableUniquePtr CreateObjectFromRecord(
				const QSqlRecord& record,
				const iprm::IParamsSet* paramsPtr = nullptr) const override;
	virtual NewObjectQuery CreateNewObjectQuery(
				const QByteArray& typeId,
				const QByteArray& proposedObjectId,
				const QString& objectName,
				const QString& objectDescription,
				const istd::IChangeable* valuePtr,
				const imtbase::IOperationContext* operationContextPtr) const override;
	virtual QByteArray CreateDeleteObjectsQuery(
				const imtbase::IObjectCollection& collection,
				const imtbase::ICollectionInfo::Ids& objectIds,
				const imtbase::IOperationContext* operationContextPtr) const override;
	virtual QByteArray CreateDeleteObjectSetQuery(
				const imtbase::IObjectCollection& collection,
				const iprm::IParamsSet* paramsPtr = nullptr,
				const imtbase::IOperationContext* operationContextPtr = nullptr) const override;
	virtual QByteArray CreateRestoreObjectsQuery(
				const imtbase::IObjectCollection& collection,
				const imtbase::ICollectionInfo::Ids& objectIds,
				const imtbase::IOperationContext* operationContextPtr = nullptr) const override;
	virtual QByteArray CreateRestoreObjectSetQuery(
				const imtbase::IObjectCollection& collection,
				const iprm::IParamsSet* paramsPtr = nullptr,
				const imtbase::IOperationContext* operationContextPtr = nullptr) const override;
	virtual QByteArray CreateUpdateObjectQuery(
				const imtbase::IObjectCollection& collection,
				const QByteArray& objectId,
				const istd::IChangeable& object,
				const imtbase::IOperationContext* operationContextPtr,
				bool useExternDelegate = true) const override;
	virtual QByteArray CreateRenameObjectQuery(
				const imtbase::IObjectCollection& collection,
				const QByteArray& objectId,
				const QString& newObjectName,
				const imtbase::IOperationContext* operationContextPtr) const override;
	virtual QByteArray CreateDescriptionObjectQuery(
				const imtbase::IObjectCollection& collection,
				const QByteArray& objectId,
				const QString& description,
				const imtbase::IOperationContext* operationContextPtr) const override;
	virtual QByteArray GetSelectionByMetaInfoQuery(const QByteArray& metaInfoId, const QVariant& metaInfoValue) const override;
	virtual QByteArray CreateUpdateMetaInfoQuery(const QSqlRecord& record) const override;
	/**
		Revision number and state of the current row (Active or Disabled) and the highest revision number of the document.
	*/
	virtual bool GetRevisionState(const QByteArray& objectId, imtbase::IUpdateRevisionBase::RevisionState& state) const override;

	// reimplemented (imtbase::IRevisionController)
	virtual RevisionInfoList GetRevisionInfoList(
				const imtbase::IObjectCollection& collection,
				const QByteArray& objectId) const override;
	virtual int BackupRevision(
				const imtbase::IObjectCollection& collection,
				const imtbase::ICollectionInfo::Id& objectId,
				const QString& userComment = QString()) const override;
	virtual bool RestoreRevision(
				imtbase::IObjectCollection& collection,
				const imtbase::ICollectionInfo::Id& objectId,
				int revision) const override;
	virtual bool ExportRevision(
				const imtbase::IObjectCollection& collection,
				const imtbase::ICollectionInfo::Id& objectId,
				int revision,
				const QString& filePath) const override;
	virtual bool GetRevisionData(
				const imtbase::IObjectCollection& collection,
				const imtbase::ICollectionInfo::Id& objectId,
				int revision,
				istd::IChangeableSharedPtr& dataPtr,
				idoc::MetaInfoPtr& dataMetaInfoPtr) const override;
	virtual bool DeleteRevision(
				imtbase::IObjectCollection& collection,
				const imtbase::ICollectionInfo::Id& objectId,
				int revision) const override;
	
	// reimplemented (imtdb::IDependentMetaInfoController)
	virtual bool UpdateDependentMetaInfo(const DependentMetaInfo& metaInfo) const override;
	virtual bool ClearDependentMetaInfo(const MetaFieldCleanupPlan& metaInfo) const override;

protected:
	virtual bool InsertTenantBindingBeforeDocument() const;
	virtual QVariantMap GetAdditionalInsertValues(const istd::IChangeable& object) const;
	/**
		Query that deactivates the current row of the document and inserts \a object as its new current row.
		If \a operationContextPtr implements imtbase::IUpdateRevisionBase with a valid state, the new row gets the revision number
		lastRevision + 1 instead of \a revisionArgument, only the current row of the revision currentRevision in the expected
		state (Active or Disabled) is deactivated, and the new row takes its document ID from that row. So the unique indexes
		of the table, or its NOT NULL column DocumentId, refuse the write if the document changed in the meantime.
	*/
	virtual QByteArray PrepareInsertNewObjectQuery(
				const QByteArray& typeId,
				const QByteArray& objectId,
				const QString& objectName,
				const QString& objectDescription,
				const istd::IChangeable& object,
				const imtbase::IOperationContext* operationContextPtr,
				const QVariant& revisionArgument) const;
	virtual istd::IChangeableUniquePtr CreateObject(const QByteArray& typeId) const;
	virtual bool WriteDataToMemory(const QByteArray& typeId, const istd::IChangeable& object, QByteArray& data) const = 0;
	virtual bool ReadDataFromMemory(const QByteArray& typeId, const QByteArray& data, istd::IChangeable& object) const = 0;
	virtual QByteArray CreateRevisionInfoQuery(const imtbase::IOperationContext* operationContextPtr, const QVariant& revisionArgument, quint32 checksum) const;
	virtual QByteArray CreateJsonBuildObjectQuery(const QVariantMap& paramMap) const;
	virtual QString CreateJsonExtractSql(const QString& jsonName, const QString& key, QMetaType::Type metaType = QMetaType::QString, const QString& tableAlias = QString()) const;
	virtual QString CreateTenantBindingTableName() const;
	virtual QByteArray CreateTenantBindingTableInitializationQuery() const;
	virtual void EnsureTenantBindingTableExists() const;
	/**
		Gives the existing table the unique indexes of DocumentTableIndexes that it does not have yet.
	*/
	void EnsureDocumentIndexes();
	virtual QString CreateTenantBindingFilterQuery(const QByteArray& tenantId, imtauth::TenantFilterMode filterMode = imtauth::TFM_INCLUDE) const;
	/**
		Condition matching every document not bound to an organization: the own, the personal ones of all users and the unbound ones.
	*/
	QString CreatePersonalSpacesFilterQuery() const;
	virtual QByteArray CreateTenantBindingInsertQuery(const QByteArray& tenantId, const QByteArray& entityId, const imtbase::IOperationContext* operationContextPtr) const;
	virtual QByteArray CreateTenantBindingDeleteQuery(const QByteArrayList& entityIds) const;
	/**
		Inserts the binding of the entity to the tenant under \a entityType, whether the collection uses the bindings for its isolation
		or not; the tenant type and the creating user come from the operation context. A binding that exists already stays.
	*/
	QByteArray CreateTenantBindingInsertQueryOfType(
				const QByteArray& entityType,
				const QByteArray& tenantId,
				const QByteArray& entityId,
				const imtbase::IOperationContext* operationContextPtr) const;
	/**
		Deletes every binding of the entities under \a entityType.
	*/
	QByteArray CreateTenantBindingDeleteQueryOfType(const QByteArray& entityType, const QByteArrayList& entityIds) const;
	virtual QString CreateDocumentShareTableName() const;
	virtual bool EnsureDocumentShareTableExists() const;
	virtual QString CreateDocumentPublicationTableName() const;
	virtual bool EnsureDocumentPublicationTableExists() const;
	/**
		Condition of the tenant filter: the documents of the space (see CreateSpaceFilterQuery()), and for the sharing scopes
		SS_ALL and SS_ACCESSIBLE also the documents published to everyone (see CreatePublicationFilterQuery()).
	*/
	virtual QString CreateTenantFilterQuery(const imtauth::ITenantFilterParam& tenantFilter) const;
	/**
		Condition matching the documents of the space of the tenant filter: its own ones and the ones shared with it.
	*/
	QString CreateSpaceFilterQuery(const imtauth::ITenantFilterParam& tenantFilter) const;
	/**
		Condition matching the documents published to everyone that give the minimum access level of the tenant filter:
		DAL_EDIT needs a publication that is not read-only, DAL_OWNER (the removal) a removable one. Empty if the filter does not
		take publications: other sharing scopes than SS_ALL and SS_ACCESSIBLE, an excluding filter, no isolation by the bindings.
	*/
	QString CreatePublicationFilterQuery(const imtauth::ITenantFilterParam& tenantFilter) const;
	virtual QString CreateIncomingShareFilterQuery(const imtauth::ITenantFilterParam& tenantFilter) const;
	/**
		Condition on one row "documentShares" of the document shares: a share received by the organization of the tenant filter
		that gives its user access now (active, not expired, its contract in force, distributed to the user).
	*/
	QString CreateIncomingShareConditions(const imtauth::ITenantFilterParam& tenantFilter) const;
	/**
		Condition matching the documents other organizations shared with the organization of the tenant filter in \c filterParams,
		empty if the request cannot see such documents. Visibility filters of a product limit the own documents only:
		"(visibility) OR (received)".
	*/
	QString CreateReceivedDocumentFilterQuery(const iprm::IParamsSet& filterParams) const;
	virtual QString CreateOutgoingShareFilterQuery(const QByteArray& tenantId) const;
	/**
		Condition selecting the documents by the contracts they are shared under, as the organization of \a tenantFilterPtr sees them:
		its own documents it shared under a contract (also under a contract that ended), and the documents shared with it whose share
		under the contract gives its user access now. Without a tenant filter the shares are not restricted.
	*/
	virtual QString CreateContractFilterQuery(const imtauth::IContractDocumentFilter& contractFilter, const imtauth::ITenantFilterParam* tenantFilterPtr) const;
	virtual QByteArray CreateDocumentShareDeleteQuery(const QString& entityIdSelection) const;
	/**
		Deletes the publications of the documents selected by \a entityIdSelection: a removed document is no longer public.
	*/
	QByteArray CreateDocumentPublicationDeleteQuery(const QString& entityIdSelection) const;

	// reimplemented (imtdb::CSqlDatabaseObjectDelegateCompBase)
	virtual QString GetBaseSelectionQuery() const override;
	virtual idoc::MetaInfoPtr CreateObjectMetaInfo(const QByteArray& typeId) const override;
	virtual bool SetObjectMetaInfoFromRecord(const QSqlRecord& record, idoc::IDocumentMetaInfo& metaInfo) const override;
	virtual bool CreatePaginationQuery(int offset, int count, QByteArray& paginationQuery) const override;
	virtual bool CreateSortQuery(const imtbase::IComplexCollectionFilter& collectionFilter, QString& sortQuery) const override;
	virtual bool CreateTableFilterConditions(const iprm::IParamsSet& filterParams, QStringList& conditions) const override;
	virtual bool CreateFilterQuery(const iprm::IParamsSet& filterParams, QString& filterQuery) const override;
	virtual bool CreateObjectIdFilterQuery(
				const imtcol::IObjectIdFilter& objectIdFilter,
				QString& objectIdFilterQuery,
				const QString& objectIdExpression = QString()) const override;
	virtual bool CreateTimeFilterQuery(const imtbase::ITimeFilterParam& timeFilter, QString& timeFilterQuery, const QString& timeFieldId = QStringLiteral("root1.\"TimeStamp\"")) const override;
	
protected:
	virtual bool CreateObjectFilterQuery(const imtbase::IComplexCollectionFilter& collectionFilter, QString& filterQuery) const override;
	virtual bool CreateTextFilterQuery(const imtbase::IComplexCollectionFilter& collectionFilter, QString& textFilterQuery) const override;
	virtual void SubstituteFieldIds(QString& query, bool castToStr = true) const;
	virtual QByteArray GetObjectSelectionQuery(const QByteArray& objectId, const iprm::IParamsSet* paramsPtr = nullptr) const;
	virtual QByteArray CreateJoinTablesQuery() const;
	virtual QByteArray GetCustomColumnsQuery() const;
	virtual bool CreateDocumentCollectionFilterQuery(const imtcol::IDocumentCollectionFilter& documentCollectionFilter, QString& documentFilterQuery) const;
	virtual bool CreateDocumentIdFilterQuery(const imtcol::IDocumentIdFilter& documentIdFilter, QString& documentIdFilterQuery) const;
	/**
		Creates the selection of the IDs of the documents of \a documentState that the removal or the restore of a set
		takes with \a selectionParams, see CreateObjectSetSelection(): the selection of a list with the parameter of the
		set operation IDocumentCollectionFilter::SET_OPERATION_PARAM_ID, which gives the state and refuses parameters
		without conditions. Empty parameters make no selection.
		\return False if no selection is made.
	*/
	bool CreateDocumentSetSelection(
				const iprm::IParamsSet& selectionParams,
				imtcol::IDocumentCollectionFilter::DocumentState documentState,
				QString& idSelectionQuery) const;
	bool IsArrayOperation(const QString& query, const QString& field) const;
	bool IsSQLite() const;
	QString GetDocumentIdTextExpression() const;
	QByteArray LoadTenantTableScript(const QString& fileName) const;
	/**
		Executes the table script \a fileName of LoadTenantTableScript(), statement by statement for SQLite.
	*/
	bool ExecuteTenantTableScript(const QString& fileName) const;
	/**
		Entry of the document action journal for a document written by an operation with a document action (see imtbase::IDocumentActionContext),
		written before the statements that change the document; empty without a document action.
	*/
	QString CreateDocumentActionEntryQuery(
				const imtbase::IOperationContext* operationContextPtr,
				const QByteArray& documentId,
				imtdb::IDocumentActionJournal::EntryOperation operation) const;
	/**
		Entry marking a write of a selection of documents, which the journal cannot roll back; empty without a document action.
	*/
	QString CreateUnrecordedDocumentActionEntryQuery(const imtbase::IOperationContext* operationContextPtr) const;

protected:
	I_ATTR(bool, m_useDataMetaInfoAttrPtr);
	I_ATTR(bool, m_useTenantEntityBindingsAttrPtr);
	I_MULTIFACT(istd::IChangeable, m_documentFactoriesCompPtr);
	I_REF(imtbase::IMetaInfoCreator, m_metaInfoCreatorCompPtr);
	I_REF(imtdb::IJsonBasedMetaInfoDelegate, m_jsonBasedMetaInfoDelegateCompPtr);
	I_REF(imtdb::ISqlJsonXPathExtractor, m_sqlJsonXPathExtractorCompPtr);
	mutable bool m_tenantBindingTableInitialized = false;
	mutable bool m_documentShareTableInitialized = false;
	mutable bool m_documentPublicationTableInitialized = false;
};


} // namespace imtdb


Q_DECLARE_METATYPE(imtdb::RawSqlExpression);
