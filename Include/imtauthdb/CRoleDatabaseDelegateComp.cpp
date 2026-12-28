// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauthdb/CRoleDatabaseDelegateComp.h>


// ACF includes
#include <iprm/IIdParam.h>
#include <iprm/TParamsPtr.h>

// ImtCore includes
#include <imtbase/imtbase.h>
#include <imtauth/CRole.h>
#include <imtauth/IPrincipal.h>
#include <imtauth/imtauth.h>
#include <imtauth/RoleTemplates.h>
#include <imtauth/UserIdentifiers.h>
#include <imtauthdb/IdentifierKeyColumn.h>
#include <imtauthdb/imtauthdb.h>
#include <imtdb/imtdb.h>


namespace imtauthdb
{


// public methods

// reimplemented (imtdb::IDatabaseObjectDelegate)

QByteArray CRoleDatabaseDelegateComp::CreateDeleteObjectsQuery(
			const imtbase::IObjectCollection& collection,
			const imtbase::ICollectionInfo::Ids& objectIds,
			const imtbase::IOperationContext* operationContextPtr) const
{
	for (const imtbase::ICollectionInfo::Id& objectId : objectIds){
		imtauth::CRole* roleInfoPtr = nullptr;
		imtbase::IObjectCollection::DataPtr dataPtr;
		if (collection.GetObjectData(objectId, dataPtr)){
			roleInfoPtr = dynamic_cast<imtauth::CRole*>(dataPtr.GetPtr());
		}
		
		if (roleInfoPtr == nullptr){
			return QByteArray();
		}
		
		if (roleInfoPtr->IsDefault() || roleInfoPtr->IsGuest()){
			return QByteArray();
		}
	}

	QByteArray retVal = BaseClass::CreateDeleteObjectsQuery(collection, objectIds, operationContextPtr);
	if (retVal.isEmpty()){
		return retVal;
	}

	// Users, groups and roles must not keep referencing the removed roles.
	const QByteArrayList roleIds(objectIds.cbegin(), objectIds.cend());
	if (!m_useTenantEntityBindingsAttrPtr.IsValid() || *m_useTenantEntityBindingsAttrPtr){
		retVal += CreateTenantBindingDeleteQueryOfType(imtauth::s_defaultRoleEntityType, roleIds);
	}

	iprm::CParamsSet roleFilterParams;
	SetFilterIds(roleFilterParams, s_roleFilterId, roleIds);

	auto removeRoles = [&roleIds](imtauth::IPrincipal& userBaseInfo){
		RemovedReferences removedReferences;
		for (const QByteArray& productId : userBaseInfo.GetProducts()){
			for (const QByteArray& roleId : roleIds){
				if (userBaseInfo.RemoveRole(productId, roleId)){
					removedReferences << RemovedReference{"RemoveRole", "RoleId", QT_TRANSLATE_NOOP("Attribute", "Role"), roleId};
				}
			}
		}
		return removedReferences;
	};

	if (m_userCollectionCompPtr.IsValid() && m_userDatabaseDelegateCompPtr.IsValid()){
		retVal += CreateReferenceRemovalQuery<imtauth::IPrincipal>(
					*m_userCollectionCompPtr, *m_userDatabaseDelegateCompPtr, roleFilterParams, imtbase::ICollectionInfo::Ids(), removeRoles, operationContextPtr);
	}

	if (m_userGroupCollectionCompPtr.IsValid() && m_userGroupDatabaseDelegateCompPtr.IsValid()){
		retVal += CreateReferenceRemovalQuery<imtauth::IPrincipal>(
					*m_userGroupCollectionCompPtr, *m_userGroupDatabaseDelegateCompPtr, roleFilterParams, imtbase::ICollectionInfo::Ids(), removeRoles, operationContextPtr);
	}

	iprm::CParamsSet parentFilterParams;
	SetFilterIds(parentFilterParams, s_parentFilterId, roleIds);

	retVal += CreateReferenceRemovalQuery<imtauth::IRole>(
				collection,
				*this,
				parentFilterParams,
				objectIds,
				[&roleIds](imtauth::IRole& role){
					RemovedReferences removedReferences;
					const QByteArrayList parentRoleIds = role.GetIncludedRoles();
					for (const QByteArray& roleId : roleIds){
						if (parentRoleIds.contains(roleId)){
							role.ExcludeRole(roleId);
							removedReferences << RemovedReference{"RemoveParentRole", "ParentRoleId", QT_TRANSLATE_NOOP("Attribute", "Parent Role"), roleId};
						}
					}
					return removedReferences;
				},
				operationContextPtr);

	return retVal;
}


bool CRoleDatabaseDelegateComp::SetCollectionItemMetaInfoFromRecord(const QSqlRecord& record, idoc::IDocumentMetaInfo& metaInfo) const
{
	BaseClass::SetCollectionItemMetaInfoFromRecord(record, metaInfo);

	if (record.contains("Document")){
		QByteArray json = record.value("Document").toByteArray();
		QJsonDocument jsonDocument = QJsonDocument::fromJson(json);

		if (!jsonDocument.isNull()){
			QString description = jsonDocument["RoleDescription"].toString();
			metaInfo.SetMetaInfo(imtbase::ICollectionInfo::EIT_DESCRIPTION, description);

			QString name = jsonDocument["RoleName"].toString();
			metaInfo.SetMetaInfo(imtbase::ICollectionInfo::EIT_NAME, name);
		}
	}

	return true;
}


bool CRoleDatabaseDelegateComp::CreateCustomFilterConditions(const iprm::IParamsSet& filterParams, QStringList& conditions) const
{
	if (imtbase::HasParameterOfAnotherType<iprm::IIdParam>(filterParams, imtauth::s_roleProductFilterId)
				|| imtbase::HasParameterOfAnotherType<iprm::IIdParam>(filterParams, QByteArrayLiteral("ParentListFilter"))
				|| imtbase::HasParameterOfAnotherType<imtcol::IObjectIdFilter>(filterParams, s_parentFilterId))
	{
		return false;
	}

	const QByteArrayList parentRoleIds = GetFilterIds(filterParams, s_parentFilterId);
	if (!parentRoleIds.isEmpty()){
		conditions << CreateArrayContainsAnyQuery(IsSQLite(), QStringLiteral("ParentsRoles"), parentRoleIds);
	}

	iprm::TParamsPtr<iprm::IIdParam> productParamPtr(&filterParams, imtauth::s_roleProductFilterId, false);
	if (productParamPtr.IsValid()){
		conditions << QStringLiteral("%1 = '%2'").arg(
					CreateJsonExtractSql(QStringLiteral("Document"), QStringLiteral("ProductId"), QMetaType::QString, QStringLiteral("root")),
					imtdb::EscapeSql(QString::fromUtf8(productParamPtr->GetId())));
	}

	iprm::TParamsPtr<iprm::IIdParam> idParamPtr(&filterParams, "ParentListFilter", false);
	if (idParamPtr.IsValid()){
		QByteArray targetId = idParamPtr->GetId();
		conditions << QStringLiteral(R"(
			NOT EXISTS (
				WITH RECURSIVE descendants AS (
					SELECT g."DocumentId"
					FROM "Roles" g
					WHERE g."DocumentId" = '%1'
					AND g."State" = 'Active'
				
					UNION ALL
					SELECT child."DocumentId"
					FROM "Roles" child
					JOIN descendants d
						ON coalesce(child."Document"->'ParentsRoles', '[]'::jsonb)
							? (d."DocumentId")::text
					WHERE child."State" = 'Active'
				)
				SELECT 1
				FROM descendants d
				WHERE d."DocumentId" = root."DocumentId"
			)
					)").arg(imtdb::EscapeSql(QString::fromUtf8(targetId)));
	}

	return true;
}


// protected methods

// reimplemented (imtdb::CSqlDatabaseObjectDelegateCompBase)

bool CRoleDatabaseDelegateComp::CreateTableIfNeeded()
{
	if (!BaseClass::CreateTableIfNeeded()){
		return false;
	}

	if (!m_databaseEngineCompPtr.IsValid() || !TableExists(QString::fromUtf8(GetTableName()))){
		return true;
	}

	const bool useTenantBindings = !m_useTenantEntityBindingsAttrPtr.IsValid() || *m_useTenantEntityBindingsAttrPtr;
	if (useTenantBindings){
		EnsureTenantBindingTableExists();
	}

	if (!m_databaseEngineCompPtr->BeginTransaction()){
		return false;
	}

	QString errorMessage;
	QStringList warnings;
	const QString keyColumn = QString::fromUtf8(imtauth::UserIdentifiers::s_roleIdKeyColumn);
	if (!IdentifierKeyColumn::EnsureKeyColumn(*m_databaseEngineCompPtr, GetTableScheme(), GetTableName(), IsSqliteDriver(), keyColumn, QStringLiteral("RoleId"), errorMessage, warnings,
				useTenantBindings ? CreateTenantBindingTableName() : QString())){
		m_databaseEngineCompPtr->CancelTransaction();
		SendErrorMessage(0, QStringLiteral("Cannot add the role ID keys (%1) to the table '%2': %3").arg(keyColumn, QString::fromUtf8(GetTableName()), errorMessage));

		return false;
	}

	for (const QString& warning : warnings){
		SendWarningMessage(0, warning);
	}

	return m_databaseEngineCompPtr->FinishTransaction();
}


// reimplemented (imtdb::CSqlDatabaseDocumentDelegateCompBase)

bool CRoleDatabaseDelegateComp::InsertTenantBindingBeforeDocument() const
{
	// The uniqueness trigger reads the owner of the new role.
	return true;
}


QVariantMap CRoleDatabaseDelegateComp::GetAdditionalInsertValues(const istd::IChangeable& object) const
{
	QVariantMap retVal = BaseClass::GetAdditionalInsertValues(object);

	// Every revision carries the key of its role ID (IEC 62443-4-2 CR 1.4)
	const imtauth::IRole* rolePtr = dynamic_cast<const imtauth::IRole*>(&object);
	if (rolePtr != nullptr){
		retVal.insert(QString::fromUtf8(imtauth::UserIdentifiers::s_roleIdKeyColumn), imtauth::UserIdentifiers::CreateIdentifierKey(rolePtr->GetRoleId()));
	}

	return retVal;
}


QString CRoleDatabaseDelegateComp::CreateJsonExtractSql(
			const QString& jsonName,
			const QString& key,
			QMetaType::Type metaType,
			const QString& tableAlias) const
{
	// The key is a column of the table, not a field of the document
	if (key == QString::fromUtf8(imtauth::UserIdentifiers::s_roleIdKeyColumn)){
		return IdentifierKeyColumn::GetColumnSql(key, tableAlias);
	}

	return BaseClass::CreateJsonExtractSql(jsonName, key, metaType, tableAlias);
}


} // namespace imtauthdb

