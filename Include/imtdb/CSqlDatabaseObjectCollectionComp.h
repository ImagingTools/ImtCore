// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// STL includes
#include <functional>

// Qt includes
#include <QtCore/QReadWriteLock>
#include <QtSql/QtSql>

// ACF includes
#include <ilog/TLoggerCompWrap.h>
#include <iprm/COptionsManager.h>
#include <iprm/IEnableableParam.h>

// ImtCore includes
#include <imtdb/ISqlDatabaseObjectCollection.h>
#include <imtbase/IObjectCollectionIterator.h>
#include <imtbase/ICollectionDataController.h>
#include <imtbase/IMetaInfoCreator.h>
#include <imtbase/IDocumentChangeGenerator.h>
#include <imtbase/COperationContext.h>
#include <imtbase/IRevisionStateProvider.h>
#include <imtbase/TModelUpdateBinder.h>
#include <imtdb/IDatabaseEngine.h>
#include <imtdb/ISqlDatabaseObjectDelegate.h>
#include <imtdb/IDatabaseLoginSettings.h>


namespace imtdb
{


/**
	Component implementation of a SQL-database collection.
*/
class CSqlDatabaseObjectCollectionComp:
			public QObject,
			public ilog::CLoggerComponentBase,
			virtual public imtdb::ISqlDatabaseObjectCollection,
			virtual public imtbase::IRevisionStateProvider
{
	Q_OBJECT
public:
	typedef ilog::CLoggerComponentBase BaseClass;

	I_BEGIN_COMPONENT(CSqlDatabaseObjectCollectionComp);
		I_REGISTER_INTERFACE(imtdb::ISqlDatabaseObjectCollection);
		I_REGISTER_INTERFACE(imtbase::IObjectCollection);
		I_REGISTER_INTERFACE(imtbase::IObjectCollectionInfo);
		I_REGISTER_INTERFACE(imtbase::ICollectionInfo);
		I_REGISTER_INTERFACE(imtbase::IRevisionStateProvider);
		I_ASSIGN(m_objectCollectionFactoryCompPtr, "ObjectCollectionFactory", "Factory used for object collection creation", false, "ObjectCollectionFactory");
		I_ASSIGN(m_dbEngineCompPtr, "DatabaseEngine", "Database engine used for low level SQL quering", true, "DatabaseEngine");
		I_ASSIGN(m_objectDelegateCompPtr, "ObjectDelegate", "Database object delegate used for creation of C++ objects from the SQL record", true, "ObjectDelegate");
		I_ASSIGN(m_metaInfoCreatorCompPtr, "MetaInfoCreator", "Meta-info creator", false, "MetaInfoCreator");
		I_ASSIGN(m_databaseAccessSettingsCompPtr, "DatabaseAccessSettings", "Database access settings", false, "DatabaseAccessSettings");
		I_ASSIGN(m_collectionDataControllerCompPtr, "CollectionDataController", "Data export/import controller for the collection", false, "DataController");
		I_ASSIGN(m_maxLengthCommentAttrPtr, "MaxLengthComment", "Maximum length of the document comment", true, 1000);
		I_ASSIGN(m_documentChangeGeneratorCompPtr, "DocumentChangeGenerator", "Generates the changes of an object when it is created or changed and the operation context has none; the object delegate stores them with the revision", false, "DocumentChangeGenerator");
	I_END_COMPONENT;

	CSqlDatabaseObjectCollectionComp();

	// reimplemented (ISqlDatabaseObjectCollection)
	virtual QByteArray GetDatabaseId() const override;
	virtual bool AreInternalTransactionsEnabled() const override;
	virtual bool SetInternalTransactionsEnabled(bool isEnabled) override;

	// reimplemented (imtbase::IObjectCollection)
	virtual const imtbase::IRevisionController* GetRevisionController() const override;
	virtual const imtbase::ICollectionDataController* GetDataController() const override;
	virtual OperationStatus GetLastOperationStatus() const override;
	virtual int GetOperationFlags(const QByteArray& objectId = QByteArray()) const override;
	virtual QByteArray InsertNewObject(
				const QByteArray& typeId,
				const QString& name,
				const QString& description,
				const istd::IChangeable* defaultValuePtr = nullptr,
				const QByteArray& proposedObjectId = QByteArray(),
				const idoc::IDocumentMetaInfo* dataMetaInfoPtr = nullptr,
				const idoc::IDocumentMetaInfo* elementMetaInfoPtr = nullptr,
				const imtbase::IOperationContext* operationContextPtr = nullptr) override;
	virtual bool RemoveElements(const Ids& elementIds, const imtbase::IOperationContext* operationContextPtr = nullptr) override;
	virtual bool RemoveElementSet(
				const iprm::IParamsSet* selectionParamsPtr = nullptr,
				const imtbase::IOperationContext* operationContextPtr = nullptr) override;
	virtual bool RestoreObjects(
				const Ids& objectIds,
				const imtbase::IOperationContext* operationContextPtr = nullptr) override;
	virtual bool RestoreObjectSet(
				const iprm::IParamsSet* selectionParamsPtr = nullptr,
				const imtbase::IOperationContext* operationContextPtr = nullptr) override;
	virtual const istd::IChangeable* GetObjectPtr(const QByteArray& objectId) const override;
	virtual bool GetObjectData(const QByteArray& objectId, DataPtr& dataPtr, const iprm::IParamsSet* dataConfigurationPtr = nullptr) const override;
	virtual bool SetObjectData(
				const Id& objectId,
				const istd::IChangeable& object,
				CompatibilityMode mode = CM_WITHOUT_REFS,
				const imtbase::IOperationContext* operationContextPtr = nullptr) override;
	virtual imtbase::IObjectCollectionUniquePtr CreateSubCollection(
				int offset = 0,
				int count = -1,
				const iprm::IParamsSet* selectionParamsPtr = nullptr) const override;
	virtual imtbase::IObjectCollectionIterator* CreateObjectCollectionIterator(
				const QByteArray& objectId = QByteArray(),
				int offset = 0,
				int count = -1,
				const iprm::IParamsSet* selectionParamsPtr = nullptr) const override;

	// reimplemented (imtbase::IRevisionStateProvider)
	/**
		Revisions of the object as the object delegate reads them (ISqlDatabaseObjectDelegate::GetRevisionState()).
	*/
	virtual bool GetRevisionState(const QByteArray& objectId, imtbase::IUpdateRevisionBase::RevisionState& state) const override;

	// reimplemented (IObjectCollectionInfo)
	virtual const iprm::IOptionsList* GetObjectTypesInfo() const override;
	virtual Id GetObjectTypeId(const QByteArray& objectId) const override;
	virtual idoc::MetaInfoPtr GetDataMetaInfo(const Id& objectId) const override;

	// reimplemented (ICollectionInfo)
	virtual int GetElementsCount(
				const iprm::IParamsSet* selectionParamPtr = nullptr,
				ilog::IMessageConsumer* logPtr = nullptr) const override;
	virtual Ids GetElementIds(
				int offset = 0,
				int count = -1,
				const iprm::IParamsSet* selectionParamsPtr = nullptr,
				ilog::IMessageConsumer* logPtr = nullptr) const override;
	virtual bool GetSubsetInfo(
				imtbase::ICollectionInfo& subsetInfo,
				int offset = 0,
				int count = -1,
				const iprm::IParamsSet* selectionParamsPtr = nullptr,
				ilog::IMessageConsumer* logPtr = nullptr) const override;
	virtual QVariant GetElementInfo(const QByteArray& elementId, int infoType, ilog::IMessageConsumer* logPtr = nullptr) const override;
	virtual idoc::MetaInfoPtr GetElementMetaInfo(const Id& elementId, ilog::IMessageConsumer* logPtr = nullptr) const override;
	virtual bool SetElementName(const Id& elementId, const QString& name, ilog::IMessageConsumer* logPtr = nullptr) override;
	virtual bool SetElementDescription(const Id& elementId, const QString& description, ilog::IMessageConsumer* logPtr = nullptr) override;
	virtual bool SetElementEnabled(const Id& elementId, bool isEnabled = true, ilog::IMessageConsumer* logPtr = nullptr) override;

	// reimplemented (istd::IChangeable)
	virtual bool ResetData(CompatibilityMode mode = CM_WITHOUT_REFS) override;

protected:
	virtual bool IsObjectTypeSupported(const QByteArray& typeId) const;
	virtual bool ExecuteTransaction(const QByteArray& sqlQuery) const;
	virtual bool ExecuteTransaction(const QByteArray& sqlQuery, const QVariantMap& bindValues) const;
	QSqlRecord GetObjectRecord(const QByteArray& objectId) const;
	void OnDatabaseAccessChanged(
				const istd::IChangeable::ChangeSet& changeSet,
				const imtdb::IDatabaseLoginSettings* databaseAccessSettingsPtr);

	// reimplemented (icomp::CComponentBase)
	virtual void OnComponentCreated() override;
	virtual void OnComponentDestroyed() override;
	
private:
	void AddOperationContextToChangeSet(const imtbase::IOperationContext& operationContext, istd::IChangeable::ChangeSet& changeSet) const;
	void SetLastOperationStatus(OperationStatus status) const;
	/**
		Executes \c query, a removal or restoration of several elements created by the delegate, and notifies the observers
		with \c changeFlag and \c changeInfoId about the elements \c elementIdsGetter gives; it is called only if there is
		a query.
	*/
	bool ExecuteElementsChange(
				QByteArray query,
				int changeFlag,
				const QByteArray& changeInfoId,
				const std::function<Ids()>& elementIdsGetter,
				const imtbase::IOperationContext* operationContextPtr);
	/**
		Logs a failed statement; a refusal by a unique index of the document revisions is a conflict, see GetLastOperationStatus().
	*/
	void ReportExecutionError(const QSqlError& error, const QByteArray& sqlQuery) const;
	/**
		A write of an operation with a document action whose statements (\c query, created by the delegate) add no entry to
		the document action journal, e.g. of a table without revisions: an entry of the kind EO_UNRECORDED is put in front of
		the statements, so the document action is not rolled back incompletely. The entry is written in the transaction of
		the write: if it cannot be written, the write fails as well.
		\return Statement of the entry, to be executed before \c query in its transaction; empty if none is needed.
	*/
	QByteArray CreateUnrecordedWriteMarker(const imtbase::IOperationContext* operationContextPtr, const QByteArray& query) const;

	/**
		Executes \c leadingQuery (statements without bound values) and then \c sqlQuery with \c bindValues in one transaction.
	*/
	bool ExecuteBoundTransaction(const QByteArray& leadingQuery, const QByteArray& sqlQuery, const QVariantMap& bindValues) const;

	/**
		Tells whether a selection with \a selectionParamsPtr is made. A selection with the parameter of a set operation
		IDocumentCollectionFilter::SET_OPERATION_PARAM_ID takes the objects that the operation takes, so it is made only if the
		delegate makes the operation of the state that the parameter gives. A delegate that selects without the parameter
		would otherwise give objects that the operation does not take.
	*/
	bool IsSelectionMade(const iprm::IParamsSet* selectionParamsPtr) const;

	/**
		Sets the status OS_CONFLICT after a failed write of the object if \a operationContextPtr gave the revisions the write
		was prepared against (imtbase::IUpdateRevisionBase) and the object no longer has them.
	*/
	void ReportRevisionConflict(const QByteArray& objectId, const imtbase::IOperationContext* operationContextPtr) const;

	/**
		Tells whether PrepareOperationContext() generates the changes for \a operationContextPtr.
	*/
	bool IsChangeGenerationNeeded(const imtbase::IOperationContext* operationContextPtr) const;

	/**
		Operation context with the changes of an object, used when the object is written.

		If a change generator is set and \a operationContextPtr contains no changes, the changes are generated into
		\a generatedContext, which takes over owner, tenant and description of \a operationContextPtr; the function
		returns \a generatedContext then. Otherwise it returns \a operationContextPtr.
		Must be called before the object is written, the generator reads the stored version of the object. For an update,
		the caller sets the revision base of \a generatedContext before, see SetObjectData().
	*/
	const imtbase::IOperationContext* PrepareOperationContext(
				const QByteArray& operationTypeId,
				const QByteArray& objectId,
				const istd::IChangeable* objectPtr,
				const imtbase::IOperationContext* operationContextPtr,
				imtbase::COperationContext& generatedContext) const;

protected:
	I_REF(IDatabaseEngine, m_dbEngineCompPtr);

private:
	I_FACT(imtbase::IObjectCollection, m_objectCollectionFactoryCompPtr);
	I_REF(ISqlDatabaseObjectDelegate, m_objectDelegateCompPtr);
	I_REF(imtbase::IMetaInfoCreator, m_metaInfoCreatorCompPtr);
	I_REF(imtdb::IDatabaseLoginSettings, m_databaseAccessSettingsCompPtr);
	I_REF(imtbase::ICollectionDataController, m_collectionDataControllerCompPtr);
	I_ATTR(int, m_maxLengthCommentAttrPtr);
	I_REF(imtbase::IDocumentChangeGenerator, m_documentChangeGeneratorCompPtr);

	imtbase::TModelUpdateBinder<imtdb::IDatabaseLoginSettings, CSqlDatabaseObjectCollectionComp> m_databaseAccessObserver;

	bool m_isInitialized;

	mutable QRecursiveMutex m_transactionDisableCountersMutex;
	QMap<Qt::HANDLE, int> m_transactionDisableCounters;

	// The collection is shared by the request threads, each one gets the result of its own operation
	mutable QMutex m_operationStatusesMutex;
	mutable QMap<Qt::HANDLE, OperationStatus> m_operationStatuses;
};


} // namespace imtdb


