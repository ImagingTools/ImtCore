// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ImtCore includes
#include <imtauth/IPasswordHashStore.h>
#include <imtdb/CSqlDatabaseDocumentDelegateComp.h>


namespace imtauthdb
{


/** Stores a case-folded login key for every user revision. */
class CUserDatabaseDelegateComp:
			public imtdb::CSqlDatabaseDocumentDelegateComp,
			virtual public imtauth::IPasswordHashStore
{
public:
	typedef imtdb::CSqlDatabaseDocumentDelegateComp BaseClass;

	I_BEGIN_COMPONENT(CUserDatabaseDelegateComp)
		I_REGISTER_INTERFACE(imtauth::IPasswordHashStore);
		I_ASSIGN(m_userGroupDatabaseDelegateCompPtr, "UserGroupDatabaseSqlDelegate", "User group database sql delegate", false, "UserGroupDatabaseSqlDelegate");
		I_ASSIGN(m_userGroupCollectionCompPtr, "UserGroupCollection", "User group collection", false, "UserGroupCollection");
		I_ASSIGN(m_creatorBindingEntityTypeAttrPtr, "CreatorBindingEntityType", "Entity type of the binding that records forever the organization that created a user", true, "CreatedUsers");
	I_END_COMPONENT

	// reimplemented (imtdb::ISqlDatabaseObjectDelegate)
	virtual NewObjectQuery CreateNewObjectQuery(
				const QByteArray& typeId,
				const QByteArray& proposedObjectId,
				const QString& objectName,
				const QString& objectDescription,
				const istd::IChangeable* valuePtr,
				const imtbase::IOperationContext* operationContextPtr) const override;
	virtual QByteArray CreateUpdateObjectQuery(
				const imtbase::IObjectCollection& collection,
				const QByteArray& objectId,
				const istd::IChangeable& object,
				const imtbase::IOperationContext* operationContextPtr,
				bool useExternDelegate = true) const override;
	virtual QByteArray CreateDeleteObjectsQuery(
				const imtbase::IObjectCollection& collection,
				const imtbase::ICollectionInfo::Ids& objectIds,
				const imtbase::IOperationContext* operationContextPtr) const override;
	virtual bool CreateCustomFilterConditions(const iprm::IParamsSet& filterParams, QStringList& conditions) const override;
	virtual bool CreateSortQuery(const imtbase::IComplexCollectionFilter& collectionFilter, QString& sortQuery) const override;
	virtual QByteArray CreateJoinTablesQuery() const override;
	virtual QByteArray GetCustomColumnsQuery() const override;

	// reimplemented (imtauth::IPasswordHashStore)
	virtual bool ReplacePasswordHash(const QByteArray& userObjectId, const QByteArray& oldHash, const QByteArray& newHash) const override;

protected:
	// reimplemented (imtdb::CSqlDatabaseObjectDelegateCompBase)
	virtual bool CreateTableIfNeeded() override;

	// reimplemented (imtdb::CSqlDatabaseDocumentDelegateCompBase)
	virtual QString CreateTenantBindingFilterQuery(const QByteArray& tenantId, imtauth::TenantFilterMode filterMode = imtauth::TFM_INCLUDE) const override;
	/**
		A user created in an organization records that organization as its creator, forever: the binding is written once, on creation.
	*/
	virtual QByteArray CreateTenantBindingInsertQuery(const QByteArray& tenantId, const QByteArray& entityId, const imtbase::IOperationContext* operationContextPtr) const override;
	virtual QByteArray CreateTenantBindingDeleteQuery(const QByteArrayList& entityIds) const override;
	virtual QVariantMap GetAdditionalInsertValues(const istd::IChangeable& object) const override;
	virtual QString CreateJsonExtractSql(
				const QString& jsonName,
				const QString& key,
				QMetaType::Type metaType = QMetaType::QString,
				const QString& tableAlias = QString()) const override;

private:
	QByteArray GetCreatorBindingEntityType() const;
	/**
		The statement run only on a table of its own, not on a foreign table.
	*/
	QString OnOwnTable(const QString& statement) const;
	/**
		Index a text field of the user document, so a selection by it does not read every user.
	*/
	void EnsureDocumentFieldIndex(const QString& fieldName, const QString& indexSuffix) const;
	void EnsureNameIndex() const;

private:
	I_REF(imtdb::ISqlDatabaseObjectDelegate, m_userGroupDatabaseDelegateCompPtr);
	I_REF(imtbase::IObjectCollection, m_userGroupCollectionCompPtr);
	I_ATTR(QByteArray, m_creatorBindingEntityTypeAttrPtr);
};


} // namespace imtauthdb

