// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauthdb/CUserDatabaseDelegateComp.h>


// ACF includes
#include <iprm/TParamsPtr.h>

// ImtCore includes
#include <imtbase/imtbase.h>
#include <imtbase/CComplexCollectionFilterHelper.h>
#include <imtauth/IUserInfo.h>
#include <imtauth/IUserGroupFilter.h>
#include <imtauth/PasswordHashUtils.h>
#include <imtauth/UserIdentifiers.h>
#include <imtauthdb/IdentifierKeyColumn.h>
#include <imtauthdb/imtauthdb.h>
#include <imtdb/imtdb.h>


namespace imtauthdb
{


// public methods

// reimplemented (imtdb::ISqlDatabaseObjectDelegate)

imtdb::IDatabaseObjectDelegate::NewObjectQuery CUserDatabaseDelegateComp::CreateNewObjectQuery(
		const QByteArray& typeId,
		const QByteArray& proposedObjectId,
		const QString& objectName,
		const QString& objectDescription,
		const istd::IChangeable* valuePtr,
		const imtbase::IOperationContext* operationContextPtr) const
{
	auto userInfoPtr = dynamic_cast<const imtauth::IUserInfo*>(valuePtr);
	if (userInfoPtr == nullptr){
		return NewObjectQuery();
	}

	// The searchable Name column must follow the user itself, whatever name the caller passed.
	const QString userName = userInfoPtr->GetName().isEmpty() ? objectName : userInfoPtr->GetName();
	NewObjectQuery retVal = BaseClass::CreateNewObjectQuery(typeId, proposedObjectId, userName, objectDescription, valuePtr, operationContextPtr);

	if (m_userGroupCollectionCompPtr.IsValid() && m_userGroupDatabaseDelegateCompPtr.IsValid()){
		QByteArrayList groupIds = userInfoPtr->GetGroups();
		for (const QByteArray& groupId : groupIds){
			imtbase::IObjectCollection::DataPtr dataPtr;
			if (m_userGroupCollectionCompPtr->GetObjectData(groupId, dataPtr)){
				auto userGroupInfoPtr = dynamic_cast<imtauth::IUserGroupInfo*>(dataPtr.GetPtr());
				if (userGroupInfoPtr != nullptr){
					userGroupInfoPtr->AddUser(proposedObjectId);

					imtbase::COperationContext groupOperationContext;
					AddReferenceOperation(groupOperationContext, operationContextPtr, "AddUser", "UserId", QT_TRANSLATE_NOOP("Attribute", "User"), QByteArray(), proposedObjectId);
					retVal.query += m_userGroupDatabaseDelegateCompPtr->CreateUpdateObjectQuery(
						*m_userGroupCollectionCompPtr,
						groupId,
						*userGroupInfoPtr,
						&groupOperationContext,
						false);
				}
			}
		}
	}

	return retVal;
}


QByteArray CUserDatabaseDelegateComp::CreateUpdateObjectQuery(
		const imtbase::IObjectCollection& collection,
		const QByteArray& objectId,
		const istd::IChangeable& object,
		const imtbase::IOperationContext* operationContextPtr,
		bool useExternDelegate) const
{
	const imtauth::IUserInfo* oldObjectPtr = nullptr;
	imtbase::IObjectCollection::DataPtr objectPtr;
	if (collection.GetObjectData(objectId, objectPtr)){
		oldObjectPtr = dynamic_cast<const imtauth::IUserInfo*>(objectPtr.GetPtr());
	}

	if (oldObjectPtr == nullptr){
		return QByteArray();
	}

	auto userInfoPtr = dynamic_cast<imtauth::IUserInfo*>(&const_cast<istd::IChangeable&>(object));
	Q_ASSERT(userInfoPtr != nullptr);
	if (userInfoPtr == nullptr){
		return QByteArray();
	}

	// A copy loaded before a password change or a renewal of the hash at sign-in must not write the older credential
	// back. Applied to the saved object itself, so the caller's copy has the stored credential afterwards too.
	imtauth::KeepNewerStoredCredential(*userInfoPtr, *oldObjectPtr);

	QByteArray retVal = BaseClass::CreateUpdateObjectQuery(collection, objectId, object, operationContextPtr, useExternDelegate);

	const QString newName = userInfoPtr->GetName();
	if (!newName.isEmpty() && newName != oldObjectPtr->GetName()){
		retVal += CreateRenameObjectQuery(collection, objectId, newName, operationContextPtr);
	}

	if (useExternDelegate){
		QByteArrayList oldGroupIds = oldObjectPtr->GetGroups();
		QByteArrayList newGroupIds = userInfoPtr->GetGroups();

		QByteArrayList addedGroups;
		QByteArrayList removedGroups;

		for (const QByteArray& groupId : newGroupIds){
			if (!oldGroupIds.contains(groupId)){
				addedGroups.append(groupId);
			}
		}

		for (const QByteArray& groupId : oldGroupIds){
			if (!newGroupIds.contains(groupId)){
				removedGroups.append(groupId);
			}
		}

		if (m_userGroupCollectionCompPtr.IsValid() && m_userGroupDatabaseDelegateCompPtr.IsValid()){
			for (const QByteArray& groupId : addedGroups){
				imtbase::IObjectCollection::DataPtr dataPtr;
				if (m_userGroupCollectionCompPtr->GetObjectData(groupId, dataPtr)){
					imtauth::IUserGroupInfo* userGroupInfoPtr = dynamic_cast<imtauth::IUserGroupInfo*>(dataPtr.GetPtr());
					if (userGroupInfoPtr != nullptr){
						if (!userGroupInfoPtr->GetUsers().contains(objectId)){
							userGroupInfoPtr->AddUser(objectId);

							imtbase::COperationContext groupOperationContext;
							AddReferenceOperation(groupOperationContext, operationContextPtr, "AddUser", "UserId", QT_TRANSLATE_NOOP("Attribute", "User"), QByteArray(), objectId);
							retVal += m_userGroupDatabaseDelegateCompPtr->CreateUpdateObjectQuery(
										*m_userGroupCollectionCompPtr,
										groupId,
										*userGroupInfoPtr,
										&groupOperationContext,
										false);
						}
					}
				}
			}

			for (const QByteArray& groupId : removedGroups){
				imtbase::IObjectCollection::DataPtr dataPtr;
				if (m_userGroupCollectionCompPtr->GetObjectData(groupId, dataPtr)){
					auto userGroupInfoPtr = dynamic_cast<imtauth::IUserGroupInfo*>(dataPtr.GetPtr());
					if (userGroupInfoPtr != nullptr){
						bool result = userGroupInfoPtr->RemoveUser(objectId);
						if (result){
							imtbase::COperationContext groupOperationContext;
							AddReferenceOperation(groupOperationContext, operationContextPtr, "RemoveUser", "UserId", QT_TRANSLATE_NOOP("Attribute", "User"), objectId, QByteArray());
							retVal += m_userGroupDatabaseDelegateCompPtr->CreateUpdateObjectQuery(
										*m_userGroupCollectionCompPtr,
										groupId,
										*userGroupInfoPtr,
										&groupOperationContext,
										false);
						}
					}
				}
			}
		}
	}

	return retVal;
}


QByteArray CUserDatabaseDelegateComp::CreateDeleteObjectsQuery(
		const imtbase::IObjectCollection& collection,
		const imtbase::ICollectionInfo::Ids& objectIds,
		const imtbase::IOperationContext* operationContextPtr) const
{
	for (const imtbase::ICollectionInfo::Id& objectId : objectIds){
		const imtauth::IUserInfo* userInfoPtr = nullptr;
		imtbase::IObjectCollection::DataPtr objectPtr;
		if (collection.GetObjectData(objectId, objectPtr)){
			userInfoPtr = dynamic_cast<const imtauth::IUserInfo*>(objectPtr.GetPtr());
		}
		
		if (userInfoPtr == nullptr){
			return QByteArray();
		}
		
		if (userInfoPtr->IsAdmin()){
			return QByteArray();
		}
	}

	return BaseClass::CreateDeleteObjectsQuery(collection, objectIds, operationContextPtr);
}


bool CUserDatabaseDelegateComp::CreateCustomFilterConditions(const iprm::IParamsSet& filterParams, QStringList& conditions) const
{
	if (imtbase::HasParameterOfAnotherType<imtauth::IUserGroupFilter>(filterParams, QByteArrayLiteral("GroupFilter"))
				|| imtbase::HasParameterOfAnotherType<imtcol::IObjectIdFilter>(filterParams, s_roleFilterId))
	{
		return false;
	}

	const bool isSqlite = IsSQLite();

	iprm::TParamsPtr<imtauth::IUserGroupFilter> groupFilterParamPtr(&filterParams, QByteArrayLiteral("GroupFilter"), false);
	if (groupFilterParamPtr.IsValid()){
		QByteArrayList groupIds = groupFilterParamPtr->GetGroupIds();
		if (groupIds.isEmpty()){
			// An empty group list must not widen the selection to the whole collection, so it falls
			// back to the filter's own user, like CUserActionDatabaseDelegateComp does. An empty user
			// id then matches nothing.
			const QString userId = SqlEncode(QString::fromUtf8(groupFilterParamPtr->GetUserId()));

			conditions << (isSqlite
						? QStringLiteral(R"(json_extract(root."Document", '$.Id') = '%1')").arg(userId)
						: QStringLiteral(R"(root."Document"->>'Id' = '%1')").arg(userId));
		}
		else{
			conditions << CreateArrayContainsAnyQuery(isSqlite, QStringLiteral("Groups"), groupIds);
		}
	}

	const QByteArrayList roleIds = GetFilterIds(filterParams, s_roleFilterId);
	if (!roleIds.isEmpty()){
		conditions << CreateProductRolesContainAnyQuery(isSqlite, roleIds);
	}

	return true;
}


bool CUserDatabaseDelegateComp::CreateSortQuery(const imtbase::IComplexCollectionFilter& collectionFilter, QString& sortQuery) const
{
	QByteArrayList infoIds = imtbase::CComplexCollectionFilterHelper::GetSortingFieldIds(collectionFilter).values();
	imtbase::IComplexCollectionFilter::SortingOrder sortingOrder = imtbase::CComplexCollectionFilterHelper::GetSortingOrder(collectionFilter, infoIds);
	if (infoIds.contains("LastConnection")){
		sortQuery = QStringLiteral(R"(ORDER BY "LastConnection" %1)").arg(sortingOrder == imtbase::IComplexCollectionFilter::SO_ASC ? "ASC" : "DESC");
	}
	else{
		return BaseClass::CreateSortQuery(collectionFilter, sortQuery);
	}

	return true;
}


QByteArray CUserDatabaseDelegateComp::CreateJoinTablesQuery() const
{
	if (IsSQLite()){
		return QByteArray();
	}

	// One row per user (primary key), so the join cannot repeat a user
	return QByteArray(R"(
			LEFT JOIN "UserLastConnections" AS conn
				ON conn."UserId" = root."DocumentId"::text
	)");
}


QByteArray CUserDatabaseDelegateComp::GetCustomColumnsQuery() const
{
	if (IsSQLite()){
		return QByteArray();
	}

	return QByteArray(R"(
			conn."LastConnection" as "LastConnection"
	)");
}


// reimplemented (imtauth::IPasswordHashStore)

bool CUserDatabaseDelegateComp::ReplacePasswordHash(const QByteArray& userObjectId, const QByteArray& oldHash, const QByteArray& newHash) const
{
	if (!m_databaseEngineCompPtr.IsValid() || userObjectId.isEmpty() || oldHash.isEmpty() || newHash.isEmpty() || oldHash == newHash){
		return false;
	}

	const QString schemaPrefix = GetSchemaPrefix();

	// One statement over the current state and all retained revisions of the user, without a new revision. Only whole
	// JSON string values equal to the old hash are replaced: the stored hash and its remembered copies, which all verify
	// the same password. Nothing else of the user is written, so a concurrent change is kept.
	const QString newDocumentExpression = (IsSqliteDriver() || IsDuckDbDriver())
				? QStringLiteral(R"(REPLACE("%1", :OldValue, :NewValue))").arg(s_documentColumn)
				: QStringLiteral(R"(CAST(REPLACE(CAST("%1" AS TEXT), :OldValue, :NewValue) AS jsonb))").arg(s_documentColumn);

	const QString query = QStringLiteral(R"(UPDATE %1 "%2" SET "%3" = %4 WHERE "%5" = :ObjectId;)")
				.arg(
							/*1*/ schemaPrefix,
							/*2*/ *m_tableNameAttrPtr,
							/*3*/ s_documentColumn,
							/*4*/ newDocumentExpression,
							/*5*/ s_documentIdColumn);

	QVariantMap bindValues;
	bindValues.insert(QStringLiteral(":OldValue"), QString::fromUtf8('"' + oldHash + '"'));
	bindValues.insert(QStringLiteral(":NewValue"), QString::fromUtf8('"' + newHash + '"'));
	bindValues.insert(QStringLiteral(":ObjectId"), QString::fromUtf8(userObjectId));

	QSqlError sqlError;
	m_databaseEngineCompPtr->ExecSqlQuery(query.toUtf8(), bindValues, &sqlError);
	if (sqlError.type() != QSqlError::NoError){
		SendErrorMessage(0, QStringLiteral("The password hash of the user '%1' could not be renewed").arg(QString::fromUtf8(userObjectId)), "CUserDatabaseDelegateComp");

		return false;
	}

	return true;
}


// protected methods

// reimplemented (imtdb::CSqlDatabaseObjectDelegateCompBase)

bool CUserDatabaseDelegateComp::CreateTableIfNeeded()
{
	if (!BaseClass::CreateTableIfNeeded()){
		return false;
	}

	if (!m_databaseEngineCompPtr.IsValid() || !TableExists(QString::fromUtf8(GetTableName()))){
		return true;
	}

	if (!m_databaseEngineCompPtr->BeginTransaction()){
		return false;
	}

	QString errorMessage;
	QStringList warnings;
	const QString keyColumn = QString::fromUtf8(imtauth::UserIdentifiers::s_loginKeyColumn);
	if (!IdentifierKeyColumn::EnsureKeyColumn(*m_databaseEngineCompPtr, GetTableScheme(), GetTableName(), IsSqliteDriver(), keyColumn, QStringLiteral("Id"), errorMessage, warnings)){
		m_databaseEngineCompPtr->CancelTransaction();
		SendErrorMessage(0, QStringLiteral("Cannot add the login keys (%1) to the table '%2': %3").arg(keyColumn, QString::fromUtf8(GetTableName()), errorMessage));

		return false;
	}

	// Unique e-mails are checked by the application: the e-mails of several users given before stay writable
	const QString mailKeyColumn = QString::fromUtf8(imtauth::UserIdentifiers::s_mailKeyColumn);
	if (!IdentifierKeyColumn::EnsureKeyColumn(*m_databaseEngineCompPtr, GetTableScheme(), GetTableName(), IsSqliteDriver(), mailKeyColumn, QStringLiteral("Mail"), errorMessage, warnings, QString(), false)){
		m_databaseEngineCompPtr->CancelTransaction();
		SendErrorMessage(0, QStringLiteral("Cannot add the e-mail keys (%1) to the table '%2': %3").arg(mailKeyColumn, QString::fromUtf8(GetTableName()), errorMessage));

		return false;
	}

	for (const QString& warning : warnings){
		SendWarningMessage(0, warning);
	}

	if (!m_databaseEngineCompPtr->FinishTransaction()){
		return false;
	}

	// A sign-in also asks for the exact login (UserIdentifiers::FindUsersByLogin), an LDAP sign-in for the SID as well
	EnsureDocumentFieldIndex(QStringLiteral("Id"), QStringLiteral("_DocumentLogin"));
	EnsureDocumentFieldIndex(QStringLiteral("Sid"), QStringLiteral("_DocumentSid"));
	EnsureNameIndex();

	// The creator lookup of the organization filter reads the bindings table
	EnsureTenantBindingTableExists();

	return true;
}


// reimplemented (imtdb::CSqlDatabaseDocumentDelegateCompBase)

QString CUserDatabaseDelegateComp::CreateTenantBindingFilterQuery(const QByteArray& tenantId, imtauth::TenantFilterMode filterMode) const
{
	// Users belong to no organization; in an organization its active members, the creator of the organization and the users it created are visible
	if (tenantId.isEmpty()){
		return QString();
	}

	const bool hasSchema = m_tableSchemaAttrPtr.IsValid() && !(*m_tableSchemaAttrPtr).isEmpty();
	const QString membershipsTableName = hasSchema
				? QStringLiteral(R"(%1."TenantMemberships")").arg(QString::fromUtf8(*m_tableSchemaAttrPtr))
				: QStringLiteral(R"("TenantMemberships")");
	const QString tenantsTableName = hasSchema
				? QStringLiteral(R"(%1."Tenants")").arg(QString::fromUtf8(*m_tableSchemaAttrPtr))
				: QStringLiteral(R"("Tenants")");

	/**
		The ids of the visible users are selected as sets, so that the database reads each of them once and joins it with the
		users. A UNION ALL inside of EXISTS is executed again for every user, and the list of a large installation does not
		finish in time.
	*/
	const QString encodedTenantId = SqlEncode(QString::fromUtf8(tenantId));
	const QString memberSelection = IsSQLite()
				? QStringLiteral(R"(SELECT memberships."UserId" AS "VisibleId" FROM %1 memberships WHERE memberships."TenantId" = '%2' AND memberships."IsActive" = 1)")
				: QStringLiteral(R"(SELECT memberships."UserId"::text AS "VisibleId" FROM %1 memberships WHERE memberships."TenantId"::text = '%2' AND memberships."IsActive")");
	const QString creatorSelection = IsSQLite()
				? QStringLiteral(R"(SELECT tenants."CreatorId" AS "VisibleId" FROM %1 tenants WHERE tenants."Id" = '%2')")
				: QStringLiteral(R"(SELECT tenants."CreatorId"::text AS "VisibleId" FROM %1 tenants WHERE tenants."Id"::text = '%2')");

	QStringList visibleIdSelections;
	visibleIdSelections << memberSelection.arg(membershipsTableName, encodedTenantId);
	visibleIdSelections << creatorSelection.arg(tenantsTableName, encodedTenantId);

	const QByteArray creatorEntityType = GetCreatorBindingEntityType();
	if (!creatorEntityType.isEmpty()){
		visibleIdSelections << QStringLiteral(R"(SELECT created."EntityId" AS "VisibleId" FROM %1 created WHERE created."EntityType" = '%2' AND created."TenantId" = '%3')")
					.arg(
								CreateTenantBindingTableName(),
								SqlEncode(QString::fromUtf8(creatorEntityType)),
								encodedTenantId);
	}

	if (filterMode != imtauth::TFM_EXCLUDE){
		return QStringLiteral("%1 IN (%2)").arg(GetDocumentIdTextExpression(), visibleIdSelections.join(QStringLiteral(" UNION ALL ")));
	}

	// NOT IN is no join: a set that does not fit into the memory of the query is searched through for every user
	QStringList hiddenConditions;
	for (const QString& visibleIdSelection : std::as_const(visibleIdSelections)){
		hiddenConditions << QStringLiteral(R"(NOT EXISTS (SELECT 1 FROM (%1) visible WHERE visible."VisibleId" = %2))").arg(visibleIdSelection, GetDocumentIdTextExpression());
	}

	return hiddenConditions.join(QStringLiteral(" AND "));
}


QByteArray CUserDatabaseDelegateComp::CreateTenantBindingInsertQuery(
			const QByteArray& tenantId,
			const QByteArray& entityId,
			const imtbase::IOperationContext* operationContextPtr) const
{
	// Only an organization creates users; a user registering himself or created in a personal space has no creator
	if (operationContextPtr == nullptr || operationContextPtr->GetTenantType() != imtbase::TT_ORGANIZATION){
		return QByteArray();
	}

	return CreateTenantBindingInsertQueryOfType(GetCreatorBindingEntityType(), tenantId, entityId, operationContextPtr);
}


QByteArray CUserDatabaseDelegateComp::CreateTenantBindingDeleteQuery(const QByteArrayList& entityIds) const
{
	return CreateTenantBindingDeleteQueryOfType(GetCreatorBindingEntityType(), entityIds);
}


QVariantMap CUserDatabaseDelegateComp::GetAdditionalInsertValues(const istd::IChangeable& object) const
{
	QVariantMap retVal = BaseClass::GetAdditionalInsertValues(object);

	// Every revision carries the keys of its login (IEC 62443-4-2 CR 1.4) and e-mail
	const imtauth::IUserInfo* userInfoPtr = dynamic_cast<const imtauth::IUserInfo*>(&object);
	if (userInfoPtr != nullptr){
		retVal.insert(QString::fromUtf8(imtauth::UserIdentifiers::s_loginKeyColumn), imtauth::UserIdentifiers::CreateIdentifierKey(userInfoPtr->GetId()));
		retVal.insert(QString::fromUtf8(imtauth::UserIdentifiers::s_mailKeyColumn), imtauth::UserIdentifiers::CreateMailKey(userInfoPtr->GetMail()));
	}

	return retVal;
}


QString CUserDatabaseDelegateComp::CreateJsonExtractSql(
			const QString& jsonName,
			const QString& key,
			QMetaType::Type metaType,
			const QString& tableAlias) const
{
	// The keys are columns of the table, not fields of the document
	if (key == QString::fromUtf8(imtauth::UserIdentifiers::s_loginKeyColumn) || key == QString::fromUtf8(imtauth::UserIdentifiers::s_mailKeyColumn)){
		return IdentifierKeyColumn::GetColumnSql(key, tableAlias);
	}

	return BaseClass::CreateJsonExtractSql(jsonName, key, metaType, tableAlias);
}


// private methods

QByteArray CUserDatabaseDelegateComp::GetCreatorBindingEntityType() const
{
	return m_creatorBindingEntityTypeAttrPtr.IsValid() ? *m_creatorBindingEntityTypeAttrPtr : QByteArray();
}


QString CUserDatabaseDelegateComp::OnOwnTable(const QString& statement) const
{
	// A product server reads the users of the authorization server through a foreign table of PostgreSQL, which takes no index
	if (IsSqliteDriver() || IsDuckDbDriver()){
		return statement;
	}

	const QString schemaPrefix = GetTableScheme().isEmpty() ? QString() : imtdb::QuoteIdentifier(QString::fromUtf8(GetTableScheme())) + ".";
	const QString tableLiteral = (schemaPrefix + imtdb::QuoteIdentifier(QString::fromUtf8(GetTableName()))).replace(QLatin1Char('\''), QStringLiteral("''"));

	return QStringLiteral("DO $$BEGIN IF EXISTS (SELECT 1 FROM pg_class WHERE oid = to_regclass('%1') AND relkind IN ('r', 'p')) THEN %2; END IF; END$$")
				.arg(tableLiteral, statement);
}


void CUserDatabaseDelegateComp::EnsureDocumentFieldIndex(const QString& fieldName, const QString& indexSuffix) const
{
	const QString fieldExpression = CreateJsonExtractSql(QStringLiteral("Document"), fieldName);
	if (fieldExpression.isEmpty()){
		return;
	}

	// SQLite names an index with the schema and its table without it; PostgreSQL creates the index in the table's schema
	const QString tableName = QString::fromUtf8(GetTableName());
	const QString schemaPrefix = GetTableScheme().isEmpty() ? QString() : imtdb::QuoteIdentifier(QString::fromUtf8(GetTableScheme())) + ".";
	const QString indexName = imtdb::QuoteIdentifier(tableName + indexSuffix);
	const QString statement = IsSqliteDriver()
				? QStringLiteral("CREATE INDEX IF NOT EXISTS %1%2 ON %3 ((%4))").arg(schemaPrefix, indexName, imtdb::QuoteIdentifier(tableName), fieldExpression)
				: OnOwnTable(QStringLiteral("CREATE INDEX IF NOT EXISTS %1 ON %2%3 ((%4))").arg(indexName, schemaPrefix, imtdb::QuoteIdentifier(tableName), fieldExpression));

	// Without it the selections are slower, not wrong: the table is still usable
	QSqlError error;
	m_databaseEngineCompPtr->ExecSqlQuery(statement.toUtf8(), &error);
	if (error.type() != QSqlError::NoError){
		SendWarningMessage(0, QStringLiteral("Cannot index the field '%1' of the table '%2': %3").arg(fieldName, tableName, error.text()));
	}
}


void CUserDatabaseDelegateComp::EnsureNameIndex() const
{
	// The lists of users of an organization or a contract read their portion along it (imtauthdb::UserNameKey)
	if (IsDuckDbDriver()){
		return;
	}

	const bool isPostgres = !IsSqliteDriver();
	const QString tableName = QString::fromUtf8(GetTableName());
	const QString schemaPrefix = GetTableScheme().isEmpty() ? QString() : imtdb::QuoteIdentifier(QString::fromUtf8(GetTableScheme())) + ".";
	const QString indexName = imtdb::QuoteIdentifier(tableName + QStringLiteral("_ActiveNameKey"));
	const QString columns = QStringLiteral("(%1), (%2)").arg(
				imtauthdb::UserNameKey(QString(), isPostgres),
				imtdb::UuidAsText(QStringLiteral(R"("DocumentId")"), isPostgres));
	const QString statement = isPostgres
				? OnOwnTable(QStringLiteral(R"(CREATE INDEX IF NOT EXISTS %1 ON %2%3 (%4) WHERE "State" <> 'InActive')").arg(indexName, schemaPrefix, imtdb::QuoteIdentifier(tableName), columns))
				: QStringLiteral(R"(CREATE INDEX IF NOT EXISTS %1%2 ON %3 (%4) WHERE "State" <> 'InActive')").arg(schemaPrefix, indexName, imtdb::QuoteIdentifier(tableName), columns);

	// Without it the lists are slower, not wrong
	QSqlError error;
	m_databaseEngineCompPtr->ExecSqlQuery(statement.toUtf8(), &error);
	if (error.type() != QSqlError::NoError){
		SendWarningMessage(0, QStringLiteral("Cannot index the names of the table '%1': %2").arg(tableName, error.text()));
	}
}


} // namespace imtauthdb

