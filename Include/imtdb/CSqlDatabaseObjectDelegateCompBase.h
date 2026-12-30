// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// STL includes
#include <functional>

// Qt includes
#include <QtCore/QStringList>

// ACF includes
#include <ilog/TLoggerCompWrap.h>
#include <iprm/IOptionsList.h>

// ImtCore includes
#include <imtbase/ICollectionFilter.h>
#include <imtbase/IComplexCollectionFilter.h>
#include <imtbase/ITimeFilterParam.h>
#include <imtcol/IObjectIdFilter.h>
#include <imtdb/ISqlDatabaseObjectDelegate.h>
#include <imtdb/IDatabaseEngine.h>


namespace imtdb
{


class CSqlDatabaseObjectDelegateCompBase:
			public ilog::CLoggerComponentBase,
			virtual public imtdb::ISqlDatabaseObjectDelegate
{
public:
	typedef ilog::CLoggerComponentBase BaseClass;

	I_BEGIN_BASE_COMPONENT(CSqlDatabaseObjectDelegateCompBase)
		I_REGISTER_INTERFACE(imtdb::ISqlDatabaseObjectDelegate);
		I_ASSIGN(m_typesCompPtr, "ObjectTypes", "List of object types supported by the related database collection", false, "ObjectTypes");
		I_ASSIGN(m_databaseEngineCompPtr, "DatabaseEngine", "Database engine for SQL queries", true, "DatabaseEngine");
		I_ASSIGN(m_tableSchemaAttrPtr, "TableSchema", "Name of the schema containing the object table", false, "");
		I_ASSIGN(m_tableNameAttrPtr, "TableName", "Name of the object table", true, "");
		I_ASSIGN(m_objectIdColumnAttrPtr, "ObjectIdColumn", "Name of the column containing ID of the object", true, "Id");
		I_ASSIGN(m_objectTypeIdColumnAttrPtr, "ObjectTypeIdColumn", "Name of the column containing type-ID of the object", true, "TypeId");
		I_ASSIGN(m_versionInfoCompPtr, "VersionInfo", "Version info", false, "VersionInfo");
		I_ASSIGN(m_autoCreateTableAttrPtr, "AutoCreateTable", "Auto create collection table if it does not exist", false, false);
		I_ASSIGN(m_createTableScriptPathAttrPtr, "CreateTableScriptPath", "QRC path or file name of SQL script used to create collection table", false, "");
		I_ASSIGN(m_prerequisiteTableScriptPathAttrPtr, "PrerequisiteTableScriptPath", "QRC path or file name of SQL script creating tables the collection table references (executed before CreateTableScriptPath)", false, "");
		I_ASSIGN(m_taggableEntityTypeAttrPtr, "TaggableEntityType", "Entity type (collection ID) under which tags are assigned to the objects; enables the 'Tags' filter field", false, "");
		I_ASSIGN(m_tagAssignmentsTableNameAttrPtr, "TagAssignmentsTableName", "Name of the tag assignments table", false, "TagAssignments");
		I_ASSIGN(m_tagsTableNameAttrPtr, "TagsTableName", "Name of the tag catalog table", false, "Tags");
	I_END_COMPONENT

	virtual QString SqlEncode(const QString& sqlQuery) const;
	
	// reimplemented (icomp::CComponentBase)
	virtual void OnComponentCreated() override;

	// reimplemented (imtdb::ISqlDatabaseObjectDelegate)
	virtual const iprm::IOptionsList* GetObjectTypeInfos() const override;
	virtual QByteArray GetObjectTypeId(const QByteArray& objectId) const override;
	virtual QByteArray GetCountQuery(const iprm::IParamsSet* paramsPtr = nullptr) const override;
	virtual NewObjectQuery CreateUpdateObjectQueryWithParameters(
				const imtbase::IObjectCollection& collection,
				const QByteArray& objectId,
				const istd::IChangeable& object,
				const imtbase::IOperationContext* operationContextPtr,
				bool useExternDelegate = true) const override;
	virtual QByteArray GetSelectionQuery(
				const QByteArray& objectId = QByteArray(),
				int offset = 0,
				int count = -1,
				const iprm::IParamsSet* paramsPtr = nullptr) const override;
	virtual QByteArray GetObjectIdFromRecord(const QSqlRecord& record) const override;
	virtual QByteArray GetObjectTypeIdFromRecord(const QSqlRecord& record) const override;
	virtual bool CreateObjectInfoFromRecord(
				const QSqlRecord& record,
				idoc::MetaInfoPtr& objectMetaInfoPtr,
				idoc::MetaInfoPtr& collectionItemMetaInfoPtr) const override;
	virtual QVariant GetElementInfoFromRecord(const QSqlRecord& sqlRecord, const QByteArray& infoId) const override;
	virtual QByteArray CreateResetQuery(const imtbase::IObjectCollection& collection) const override;
	virtual QByteArray CreateDataMetaInfoQuery(
				const imtbase::IObjectCollection& collection,
				const QByteArray& objectId,
				const idoc::IDocumentMetaInfo* dataMetaInfoPtr) const override;
	virtual QByteArray CreateCollectionItemMetaInfoQuery(
				const imtbase::IObjectCollection& collection,
				const QByteArray& objectId,
				const idoc::IDocumentMetaInfo* collectionItemMetaInfoPtr) const override;
	virtual QByteArray GetSelectionByMetaInfoQuery(const QByteArray& metaInfoId, const QVariant& metaInfoValue) const override;
	virtual QByteArray CreateUpdateMetaInfoQuery(const QSqlRecord& record) const override;
	virtual QByteArray GetTableName() const override;
	virtual QByteArray GetTableScheme() const override;
	/**
		A table of this kind has no revisions: the state is not valid.
	*/
	virtual bool GetRevisionState(const QByteArray& objectId, imtbase::IUpdateRevisionBase::RevisionState& state) const override;
	virtual QByteArray CreateRestoreObjectsQuery(
				const imtbase::IObjectCollection& collection,
				const imtbase::ICollectionInfo::Ids& objectIds,
				const imtbase::IOperationContext* operationContextPtr = nullptr) const override;
	virtual QByteArray CreateRestoreObjectSetQuery(
				const imtbase::IObjectCollection& collection,
				const iprm::IParamsSet* paramsPtr = nullptr,
				const imtbase::IOperationContext* operationContextPtr = nullptr) const override;
	/**
		Deletes the rows of the objects, found by the column ObjectIdColumn. A delegate of a table that does not delete its
		rows, such as the document table, overrides it.
	*/
	virtual QByteArray CreateDeleteObjectsQuery(
				const imtbase::IObjectCollection& collection,
				const imtbase::ICollectionInfo::Ids& objectIds,
				const imtbase::IOperationContext* operationContextPtr) const override;
	/**
		A table of this kind takes no sets: the query is empty, so the collection neither removes a set nor selects one with
		the parameter IDocumentCollectionFilter::SET_OPERATION_PARAM_ID.
	*/
	virtual QByteArray CreateDeleteObjectSetQuery(
				const imtbase::IObjectCollection& collection,
				const iprm::IParamsSet* paramsPtr = nullptr,
				const imtbase::IOperationContext* operationContextPtr = nullptr) const override;
	/**
		The update, the rename and the change of the description are not made by default: the query is empty, and a delegate
		whose objects can be changed overrides them.
	*/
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

protected:
	virtual bool IsSqliteDriver() const;
	virtual bool IsDuckDbDriver() const;
	/**
		The schema of the table followed by a dot, or an empty string if no schema is set: to be put in front of the quoted table name.
	*/
	QString GetSchemaPrefix() const;
	virtual QString GetBaseSelectionQuery() const;
	/**
		The select that GetSelectionQuery filters, sorts and pages: GetBaseSelectionQuery() by default. A delegate whose
		selection depends on the parameters overrides it, for instance to ask for distinct rows with CreateDistinctSelectionQuery().
		An empty select fails the selection, for parameters the select cannot be made from.
	*/
	virtual QString CreateBaseSelectionQuery(const iprm::IParamsSet& selectionParams) const;
	/**
		\a selectQuery with one row kept for each value of the fields that the complex filter in \a selectionParams marks
		as distinct (DISTINCT ON). The sort of the selection belongs to the same select, so the row kept is the first by it.
		The query is returned as it is when no field is distinct, and on SQLite, which has no DISTINCT ON.
		Not applied by default, because the delegates that read documents have their own way of distinct: a delegate asks for it
		by returning this from CreateBaseSelectionQuery().
	*/
	QString CreateDistinctSelectionQuery(const QString& selectQuery, const iprm::IParamsSet& selectionParams) const;
	virtual idoc::IDocumentMetaInfo* CreateCollectionItemMetaInfo(const QByteArray& typeId) const;
	/**
		Reads the meta-information of a collection item from the columns of its record: "Name", "Description", the creation
		time from "Added" or else "CreatedAt", the modification time from "LastModified" or else "TimeStamp",
		"RevisionNumber" and "Checksum".
	*/
	virtual bool SetCollectionItemMetaInfoFromRecord(const QSqlRecord& record, idoc::IDocumentMetaInfo& metaInfo) const;
	/**
		The meta-information of an object: a standard document meta-information by default.
	*/
	virtual idoc::MetaInfoPtr CreateObjectMetaInfo(const QByteArray& typeId) const;
	/**
		Reads the meta-information of an object from its record: by default as that of a collection item.
	*/
	virtual bool SetObjectMetaInfoFromRecord(const QSqlRecord& record, idoc::IDocumentMetaInfo& metaInfo) const;
	virtual bool CreatePaginationQuery(int offset, int count, QByteArray& paginationQuery) const;
	/**
		The WHERE clause of a selection: the conditions of CreateTableFilterConditions(), of the object ID filter, of the
		complex filter and of CreateCustomFilterConditions(), joined with AND. Fails when one of them cannot be made, so
		that a selection is never wider than asked for. A delegate adds its conditions in CreateCustomFilterConditions()
		instead of overriding this method; only a delegate of another kind of table overrides it.
	*/
	virtual bool CreateFilterQuery(const iprm::IParamsSet& filterParams, QString& filterQuery) const;
	/**
		Creates the selection of \a idColumn of the objects that the collection selects for a list with
		\a selectionParams, for the removal or the restore of a set.
		\return False if no selection is made.
	*/
	bool CreateObjectSetSelection(
				const iprm::IParamsSet& selectionParams,
				const QString& idColumn,
				QString& idSelectionQuery) const;
	/**
		The conditions that the kind of table defines. A plain table has none, and fails the parameter of a set operation
		IDocumentCollectionFilter::SET_OPERATION_PARAM_ID; the document table adds the conditions of the documents (state,
		organization, ...).
		Only a delegate of another kind of table overrides it: a delegate of a single table uses CreateCustomFilterConditions().
	*/
	virtual bool CreateTableFilterConditions(const iprm::IParamsSet& filterParams, QStringList& conditions) const;
	/**
		The condition of \a objectIdFilter on \a objectIdExpression, the SQL expression of the object ID, or on the
		column ObjectIdColumn of the table when it is empty. The condition is empty when the filter does not restrict the
		selection. Fails for an empty list with CT_IN: there is nothing to select, so the selection is not made.
	*/
	virtual bool CreateObjectIdFilterQuery(
				const imtcol::IObjectIdFilter& objectIdFilter,
				QString& objectIdFilterQuery,
				const QString& objectIdExpression = QString()) const;
	virtual bool CreateObjectFilterQuery(const imtbase::IComplexCollectionFilter& collectionFilter, QString& filterQuery) const;
	virtual bool CreateTextFilterQuery(const imtbase::IComplexCollectionFilter& collectionFilter, QString& textFilterQuery) const;
	virtual bool CreateTimeFilterQuery(const imtbase::ITimeFilterParam& timeFilter, QString& timeFilterQuery, const QString& timeFieldId = QStringLiteral(R"(root1."TimeStamp")")) const;
	/**
		The conditions that a delegate adds for the parameters it reads. Fails when one of them cannot be made, such as for
		a parameter of another type, so that the selection is not made. By default the condition of
		CreateAdditionalFiltersQuery().
	*/
	virtual bool CreateCustomFilterConditions(const iprm::IParamsSet& filterParams, QStringList& conditions) const;
	/**
		The condition that a delegate adds for the parameters it reads. It cannot refuse a parameter.
	*/
	[[deprecated("Use CreateCustomFilterConditions(), which can refuse a parameter")]]
	virtual QString CreateAdditionalFiltersQuery(const iprm::IParamsSet& filterParams) const;

	/**
		The column of the creation time the time filter of a collection selects by; empty: the collection has none and
		the time filter selects every object.
	*/
	virtual QString GetCreationTimeColumn() const;
	virtual bool CreateSortQuery(const imtbase::IComplexCollectionFilter& collectionFilter, QString& sortQuery) const;
	virtual QString EncodeTextArgument(const QString& argument) const;
	virtual bool CreateTableIfNeeded();
	virtual bool TableExists(const QString& tableName) const;
	bool ExecuteTableScript(const QByteArray& scriptPath, const QString& tableName);

	/**
		Check whether the TaggableEntityType attribute is set.
	*/
	bool IsTaggable() const;

	/**
		Convert a complex filter to SQL; for taggable objects the 'Tags' field becomes tag assignment conditions.
		\param entityIdExpression	SQL expression of the object ID in the outer query, as text.
		\param postProcessor	Applied to the converted query before the tag conditions are inserted.
	*/
	QString CreateComplexFilterQuery(
				const imtbase::IComplexCollectionFilter& collectionFilter,
				const QString& entityIdExpression,
				const std::function<void(QString&)>& postProcessor = nullptr) const;

	QByteArray GetTagAssignmentsTableName() const;
	QByteArray GetTagsTableName() const;

	/**
		Schema-qualified, quoted name of a table in the schema of this delegate.
	*/
	QString CreateTagTableReference(const QByteArray& tableName) const;

	/**
		For taggable objects: a selection column "Tags" with the object's active tags as a JSON array
		of {id, name, color, isSystem}; empty otherwise. Read it with IObjectCollectionIterator::GetElementInfo("Tags").
		\param entityIdExpression	SQL expression of the object ID in the outer query, as text.
	*/
	QString CreateTagsColumnQuery(const QString& entityIdExpression) const;

protected:
	I_REF(imtdb::IDatabaseEngine, m_databaseEngineCompPtr);
	I_REF(iprm::IOptionsList, m_typesCompPtr);
	I_REF(iser::IVersionInfo, m_versionInfoCompPtr);
	I_ATTR(QByteArray, m_tableSchemaAttrPtr);
	I_ATTR(QByteArray, m_tableNameAttrPtr);
	I_ATTR(QByteArray, m_objectIdColumnAttrPtr);
	I_ATTR(QByteArray, m_objectTypeIdColumnAttrPtr);
	I_ATTR(bool, m_autoCreateTableAttrPtr);
	I_ATTR(QByteArray, m_createTableScriptPathAttrPtr);
	I_ATTR(QByteArray, m_prerequisiteTableScriptPathAttrPtr);
	I_ATTR(QByteArray, m_taggableEntityTypeAttrPtr);
	I_ATTR(QByteArray, m_tagAssignmentsTableNameAttrPtr);
	I_ATTR(QByteArray, m_tagsTableNameAttrPtr);
};


} // namespace imtdb


