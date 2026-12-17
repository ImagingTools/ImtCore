// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauthdb/CDocumentShareDbDelegateComp.h>


// Qt includes
#include <QtCore/QDateTime>
#include <QtCore/QTimeZone>
#include <QtSql/QSqlRecord>

// ACF includes
#include <idoc/CStandardDocumentMetaInfo.h>
#include <iprm/ITextParam.h>
#include <iprm/TParamsPtr.h>

// ImtCore includes
#include <imtbase/IComplexCollectionFilter.h>
#include <imtbase/imtbase.h>
#include <imtdb/imtdb.h>


namespace imtauthdb
{


namespace
{


QVariant NullableText(const QString& value)
{
	return value.isEmpty() ? QVariant(QMetaType(QMetaType::QString)) : QVariant(value);
}


QVariant NullableTime(const QDateTime& value)
{
	return value.isValid() ? QVariant(value.toUTC()) : QVariant(QMetaType(QMetaType::QDateTime));
}


QDateTime RecordDateTime(const QSqlRecord& record, const char* field)
{
	const QVariant value = record.value(field);
	if (value.isNull()){
		return QDateTime();
	}

	QDateTime dateTime = value.toDateTime();
	if (!dateTime.isValid()){
		dateTime = QDateTime::fromString(value.toString(), Qt::ISODateWithMs);
	}

	// The columns hold UTC times without a time zone
	if (dateTime.isValid() && dateTime.timeSpec() == Qt::LocalTime){
		dateTime.setTimeZone(QTimeZone::UTC);
	}

	return dateTime;
}


} // anonymous namespace


// reimplemented (icomp::CComponentBase)

void CDocumentShareDbDelegateComp::OnComponentCreated()
{
	BaseClass::OnComponentCreated();

	// A table of the shares made before the contracts lacks the column of the contract
	if (m_databaseEngineCompPtr.IsValid() && TableExists(*m_tableNameAttrPtr)
				&& !imtdb::AddColumnIfMissing(*m_databaseEngineCompPtr, GetQualifiedTableName(), QStringLiteral("ContractId"), QStringLiteral("TEXT"))){
		SendErrorMessage(0, QStringLiteral("The column of the contract could not be added to the table of the document shares"), "CDocumentShareDbDelegateComp");
	}
}


// reimplemented (imtdb::ISqlDatabaseObjectDelegate)

istd::IChangeableUniquePtr CDocumentShareDbDelegateComp::CreateObjectFromRecord(
			const QSqlRecord& record,
			const iprm::IParamsSet* /*dataConfigurationPtr*/) const
{
	imtauth::IDocumentShareInfoUniquePtr sharePtr = m_shareFactCompPtr.CreateInstance();
	if (!sharePtr.IsValid()){
		return nullptr;
	}

	QByteArrayList targetGroupIds = imtdb::VariantToByteArray(record.value("TargetGroupIds")).split(',');
	targetGroupIds.removeAll(QByteArray());

	sharePtr->SetShareId(imtdb::VariantToByteArray(record.value("Id")));
	sharePtr->SetCollectionId(imtdb::VariantToByteArray(record.value("CollectionId")));
	sharePtr->SetEntityId(imtdb::VariantToByteArray(record.value("EntityId")));
	sharePtr->SetEntityName(record.value("EntityName").toString());
	sharePtr->SetOwnerTenantId(imtdb::VariantToByteArray(record.value("OwnerTenantId")));
	sharePtr->SetOwnerTenantName(record.value("OwnerTenantName").toString());
	sharePtr->SetTargetTenantId(imtdb::VariantToByteArray(record.value("TargetTenantId")));
	sharePtr->SetTargetTenantName(record.value("TargetTenantName").toString());
	sharePtr->SetTargetGroupIds(targetGroupIds);
	if (record.contains("DistributionMode")){
		sharePtr->SetDistributionMode(static_cast<imtauth::IDocumentShareInfo::DistributionMode>(record.value("DistributionMode").toInt()));
	}
	sharePtr->SetContractId(imtdb::VariantToByteArray(record.value("ContractId")));
	sharePtr->SetAccessLevel(static_cast<imtauth::IDocumentShareInfo::AccessLevel>(record.value("AccessLevel").toInt()));
	sharePtr->SetStatus(static_cast<imtauth::IDocumentShareInfo::ShareStatus>(record.value("Status").toInt()));
	sharePtr->SetValidUntil(RecordDateTime(record, "ValidUntil"));
	sharePtr->SetMessage(record.value("Message").toString());
	sharePtr->SetCreatedByUserId(imtdb::VariantToByteArray(record.value("CreatedByUserId")));
	sharePtr->SetCreatedAt(RecordDateTime(record, "CreatedAt"));
	sharePtr->SetUpdatedAt(RecordDateTime(record, "UpdatedAt"));

	return sharePtr;
}


CDocumentShareDbDelegateComp::NewObjectQuery CDocumentShareDbDelegateComp::CreateNewObjectQuery(
			const QByteArray& /*typeId*/,
			const QByteArray& proposedObjectId,
			const QString& /*objectName*/,
			const QString& /*objectDescription*/,
			const istd::IChangeable* valuePtr,
			const imtbase::IOperationContext* /*operationContextPtr*/) const
{
	NewObjectQuery result;

	const imtauth::IDocumentShareInfo* sharePtr = dynamic_cast<const imtauth::IDocumentShareInfo*>(valuePtr);
	if (sharePtr == nullptr){
		return result;
	}

	const QByteArray shareId = proposedObjectId.isEmpty() ? sharePtr->GetShareId() : proposedObjectId;
	if (shareId.isEmpty()){
		return result;
	}

	result.objectName = sharePtr->GetEntityName();
	result.query = QStringLiteral(
				R"(INSERT INTO %1 ("Id", "CollectionId", "EntityId", "EntityName", "OwnerTenantId", "OwnerTenantName", )"
				R"("TargetTenantId", "TargetTenantName", "TargetGroupIds", "DistributionMode", "ContractId", "AccessLevel", "Status", "ValidUntil", "Message", )"
				R"("CreatedByUserId", "CreatedAt", "UpdatedAt") VALUES (:Id, :CollectionId, :EntityId, :EntityName, :OwnerTenantId, )"
				R"(:OwnerTenantName, :TargetTenantId, :TargetTenantName, :TargetGroupIds, :DistributionMode, :ContractId, :AccessLevel, :Status, :ValidUntil, :Message, )"
				R"(:CreatedByUserId, :CreatedAt, :UpdatedAt))").arg(GetQualifiedTableName()).toUtf8();
	result.bindValues = CreateBindValues(*sharePtr, shareId);

	return result;
}


QByteArray CDocumentShareDbDelegateComp::CreateUpdateObjectQuery(
			const imtbase::IObjectCollection& /*collection*/,
			const QByteArray& /*objectId*/,
			const istd::IChangeable& /*object*/,
			const imtbase::IOperationContext* /*operationContextPtr*/,
			bool /*useExternDelegate*/) const
{
	// Updates need bind values, see CreateUpdateObjectQueryWithParameters
	return QByteArray();
}


CDocumentShareDbDelegateComp::NewObjectQuery CDocumentShareDbDelegateComp::CreateUpdateObjectQueryWithParameters(
			const imtbase::IObjectCollection& /*collection*/,
			const QByteArray& objectId,
			const istd::IChangeable& object,
			const imtbase::IOperationContext* /*operationContextPtr*/,
			bool /*useExternDelegate*/) const
{
	NewObjectQuery result;

	const imtauth::IDocumentShareInfo* sharePtr = dynamic_cast<const imtauth::IDocumentShareInfo*>(&object);
	if (sharePtr == nullptr || objectId.isEmpty()){
		return result;
	}

	result.query = QStringLiteral(
				R"(UPDATE %1 SET "CollectionId" = :CollectionId, "EntityName" = :EntityName, "OwnerTenantName" = :OwnerTenantName, )"
				R"("TargetTenantName" = :TargetTenantName, "TargetGroupIds" = :TargetGroupIds, "DistributionMode" = :DistributionMode, "ContractId" = :ContractId, "AccessLevel" = :AccessLevel, )"
				R"("Status" = :Status, "ValidUntil" = :ValidUntil, "Message" = :Message, "UpdatedAt" = :UpdatedAt WHERE "Id" = :Id)")
				.arg(GetQualifiedTableName()).toUtf8();

	const QVariantMap allValues = CreateBindValues(*sharePtr, objectId);
	static const QStringList updatedFields = {
				":Id", ":CollectionId", ":EntityName", ":OwnerTenantName", ":TargetTenantName", ":TargetGroupIds", ":DistributionMode", ":ContractId",
				":AccessLevel", ":Status", ":ValidUntil", ":Message", ":UpdatedAt"};
	for (const QString& field : updatedFields){
		result.bindValues.insert(field, allValues.value(field));
	}

	return result;
}


QByteArray CDocumentShareDbDelegateComp::CreateDeleteObjectSetQuery(
			const imtbase::IObjectCollection& /*collection*/,
			const iprm::IParamsSet* paramsPtr,
			const imtbase::IOperationContext* /*operationContextPtr*/) const
{
	if (paramsPtr == nullptr){
		return QByteArray();
	}

	iprm::TParamsPtr<imtbase::IComplexCollectionFilter> complexFilterParamPtr(paramsPtr, "ComplexFilter");
	if (!complexFilterParamPtr.IsValid()){
		return QByteArray();
	}

	QString filterQuery;
	CreateObjectFilterQuery(*complexFilterParamPtr, filterQuery);
	if (filterQuery.isEmpty()){
		return QByteArray();
	}

	return QStringLiteral(R"(DELETE FROM %1 WHERE %2;)").arg(GetQualifiedTableName(), filterQuery).toUtf8();
}


bool CDocumentShareDbDelegateComp::SetCollectionItemMetaInfoFromRecord(
			const QSqlRecord& record,
			idoc::IDocumentMetaInfo& metaInfo) const
{
	if (record.contains("CreatedAt")){
		metaInfo.SetMetaInfo(idoc::IDocumentMetaInfo::MIT_CREATION_TIME, record.value("CreatedAt").toDateTime());
	}

	if (record.contains("UpdatedAt")){
		metaInfo.SetMetaInfo(idoc::IDocumentMetaInfo::MIT_MODIFICATION_TIME, record.value("UpdatedAt").toDateTime());
	}

	return true;
}


// protected methods

idoc::MetaInfoPtr CDocumentShareDbDelegateComp::CreateObjectMetaInfo(const QByteArray& /*typeId*/) const
{
	return idoc::MetaInfoPtr(new idoc::CStandardDocumentMetaInfo);
}


bool CDocumentShareDbDelegateComp::SetObjectMetaInfoFromRecord(const QSqlRecord& record, idoc::IDocumentMetaInfo& metaInfo) const
{
	return SetCollectionItemMetaInfoFromRecord(record, metaInfo);
}


bool CDocumentShareDbDelegateComp::CreateCustomFilterConditions(const iprm::IParamsSet& filterParams, QStringList& conditions) const
{
	static const QByteArrayList listParamIds = {
		QByteArrayLiteral("ShareListTenantId"),
		QByteArrayLiteral("ShareListDirection"),
		QByteArrayLiteral("ShareListContractId"),
		QByteArrayLiteral("ShareListText")};
	for (const QByteArray& paramId : listParamIds){
		if (imtbase::HasParameterOfAnotherType<iprm::ITextParam>(filterParams, paramId)){
			return false;
		}
	}

	iprm::TParamsPtr<iprm::ITextParam> tenantParamPtr(&filterParams, "ShareListTenantId", false);
	if (tenantParamPtr.IsValid()){
		iprm::TParamsPtr<iprm::ITextParam> directionParamPtr(&filterParams, "ShareListDirection", false);
		const QString direction = directionParamPtr.IsValid() ? directionParamPtr->GetText() : QString();
		const bool isIncoming = direction == QStringLiteral("Incoming");
		if (!isIncoming && direction != QStringLiteral("Outgoing")){
			return false;
		}

		// No tenant has nothing, never the shares of all
		const QString tenantId = tenantParamPtr->GetText();
		conditions.append(tenantId.isEmpty()
					? QStringLiteral("1 = 0")
					: QStringLiteral(R"("%1" = %2)").arg(isIncoming ? QStringLiteral("TargetTenantId") : QStringLiteral("OwnerTenantId"), imtdb::SqlLiteral(tenantId)));

		iprm::TParamsPtr<iprm::ITextParam> contractParamPtr(&filterParams, "ShareListContractId", false);
		if (contractParamPtr.IsValid() && !contractParamPtr->GetText().isEmpty()){
			conditions.append(QStringLiteral(R"("ContractId" = %1)").arg(imtdb::SqlLiteral(contractParamPtr->GetText())));
		}

		// The document, or the organization on the other side
		iprm::TParamsPtr<iprm::ITextParam> textParamPtr(&filterParams, "ShareListText", false);
		const QString text = textParamPtr.IsValid() ? textParamPtr->GetText().trimmed() : QString();
		if (!text.isEmpty()){
			conditions.append(QStringLiteral("(%1 OR %2)").arg(
						imtdb::CreateContainsIgnoringCaseCondition(QStringLiteral(R"("EntityName")"), text),
						imtdb::CreateContainsIgnoringCaseCondition(isIncoming ? QStringLiteral(R"("OwnerTenantName")") : QStringLiteral(R"("TargetTenantName")"), text)));
		}
	}

	return BaseClass::CreateCustomFilterConditions(filterParams, conditions);
}


// private methods

QVariantMap CDocumentShareDbDelegateComp::CreateBindValues(const imtauth::IDocumentShareInfo& shareInfo, const QByteArray& shareId) const
{
	QVariantMap retVal;

	const QByteArrayList targetGroupIds = shareInfo.GetTargetGroupIds();
	const QDateTime createdAt = shareInfo.GetCreatedAt();

	retVal.insert(":Id", QString::fromUtf8(shareId));
	retVal.insert(":CollectionId", QString::fromUtf8(shareInfo.GetCollectionId()));
	retVal.insert(":EntityId", QString::fromUtf8(shareInfo.GetEntityId()));
	retVal.insert(":EntityName", NullableText(shareInfo.GetEntityName()));
	retVal.insert(":OwnerTenantId", QString::fromUtf8(shareInfo.GetOwnerTenantId()));
	retVal.insert(":OwnerTenantName", NullableText(shareInfo.GetOwnerTenantName()));
	retVal.insert(":TargetTenantId", QString::fromUtf8(shareInfo.GetTargetTenantId()));
	retVal.insert(":TargetTenantName", NullableText(shareInfo.GetTargetTenantName()));

	// Stored as ",id1,id2," so that a single LIKE '%,id,%' finds a group
	retVal.insert(":TargetGroupIds", targetGroupIds.isEmpty() ? QStringLiteral("") : QStringLiteral(",%1,").arg(QString::fromUtf8(targetGroupIds.join(','))));
	retVal.insert(":DistributionMode", static_cast<int>(shareInfo.GetDistributionMode()));
	retVal.insert(":ContractId", NullableText(QString::fromUtf8(shareInfo.GetContractId())));
	retVal.insert(":AccessLevel", static_cast<int>(shareInfo.GetAccessLevel()));
	retVal.insert(":Status", static_cast<int>(shareInfo.GetStatus()));
	retVal.insert(":ValidUntil", NullableTime(shareInfo.GetValidUntil()));
	retVal.insert(":Message", NullableText(shareInfo.GetMessage()));
	retVal.insert(":CreatedByUserId", NullableText(QString::fromUtf8(shareInfo.GetCreatedByUserId())));
	retVal.insert(":CreatedAt", createdAt.isValid() ? createdAt.toUTC() : QDateTime::currentDateTimeUtc());
	retVal.insert(":UpdatedAt", NullableTime(shareInfo.GetUpdatedAt()));

	return retVal;
}


QString CDocumentShareDbDelegateComp::GetQualifiedTableName() const
{
	const QByteArray tableScheme = GetTableScheme();
	if (!tableScheme.isEmpty()){
		return QStringLiteral(R"("%1"."%2")").arg(QString::fromUtf8(tableScheme), *m_tableNameAttrPtr);
	}

	return QStringLiteral(R"("%1")").arg(*m_tableNameAttrPtr);
}


} // namespace imtauthdb


