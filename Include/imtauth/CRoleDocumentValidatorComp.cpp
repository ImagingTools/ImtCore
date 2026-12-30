// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauth/CRoleDocumentValidatorComp.h>


// Qt includes
#include <QtCore/QSet>

// ACF includes
#include <ilog/CMessageContainer.h>
#include <iprm/CParamsSet.h>
#include <iqt/iqt.h>

// ImtCore includes
#include <imtauth/CTenantFilterParam.h>
#include <imtauth/IRole.h>
#include <imtauth/UserIdentifiers.h>
#include <imtbase/CComplexCollectionFilter.h>
#include <imtbase/IOperationContext.h>
#include <imtdoc/imtdoc.h>


namespace imtauth
{


static QString Translate(const iqt::ITranslationManager* translationManagerPtr, const char* text, const QByteArray& languageId)
{
	// Without a language of the caller the text stays English, not the language of the server
	if (languageId.isEmpty()){
		return QString::fromUtf8(text);
	}

	return QString::fromUtf8(iqt::GetTranslation(translationManagerPtr, text, languageId, "CRoleDocumentValidatorComp"));
}


bool CRoleDocumentValidatorComp::ValidateDocumentData(
			const istd::IChangeable& document,
			QString& errorMessage,
			const iprm::IParamsSet* validationParams,
			const imtbase::IOperationContext* operationContextPtr) const
{
	const QByteArray objectId = imtdoc::GetObjectIdFromParams(validationParams);
	const QByteArray languageId = imtdoc::GetLanguageIdFromParams(validationParams);
	const iqt::ITranslationManager* translationManagerPtr = m_translationManagerCompPtr.GetPtr();

	const imtauth::IRole* roleInfoPtr = dynamic_cast<const imtauth::IRole*>(&document);
	if (roleInfoPtr == nullptr){
		errorMessage = QStringLiteral("Invalid document type for role validation");
		return false;
	}

	const QByteArray roleId = roleInfoPtr->GetRoleId();
	if (roleId.isEmpty()){
		errorMessage = Translate(translationManagerPtr, QT_TRANSLATE_NOOP("CRoleDocumentValidatorComp", "Role-ID can't be empty!"), languageId);
		return false;
	}

	const QByteArray productId = roleInfoPtr->GetProductId();

	if (!m_roleCollectionCompPtr.IsValid()){
		errorMessage = QStringLiteral("Role collection is not configured");
		return false;
	}

	QByteArray tenantId;
	imtbase::TenantType tenantType = imtbase::TT_ORGANIZATION;
	if (operationContextPtr != nullptr){
		tenantId = operationContextPtr->GetTenantId().trimmed();
		tenantType = operationContextPtr->GetTenantType();
	}

	if (!CheckRoleIdUnique(*m_roleCollectionCompPtr, objectId, roleId, productId, tenantId, tenantType, errorMessage, translationManagerPtr, languageId)){
		return false;
	}

	if (!CheckParentRolesInTenant(*m_roleCollectionCompPtr, roleInfoPtr->GetIncludedRoles(), tenantId, tenantType, errorMessage, translationManagerPtr, languageId)){
		return false;
	}

	if (!CheckParentRolesInProduct(*m_roleCollectionCompPtr, roleInfoPtr->GetIncludedRoles(), productId, errorMessage, translationManagerPtr, languageId)){
		return false;
	}

	// A personal space has no permission scope
	if (!tenantId.isEmpty() && tenantType == imtbase::TT_ORGANIZATION){
		if (!m_tenantManagerCompPtr.IsValid()){
			errorMessage = QStringLiteral("Tenant manager is not configured for tenant-scoped role permissions validation");
			return false;
		}

		QSet<QByteArray> tenantPermissionsSet;
		const QByteArrayList tenantPermissions = m_tenantManagerCompPtr->GetTenantPermissions(tenantId);
		for (const QByteArray& permissionId : tenantPermissions){
			const QByteArray normalizedPermissionId = permissionId.trimmed();
			if (!normalizedPermissionId.isEmpty()){
				tenantPermissionsSet.insert(normalizedPermissionId);
			}
		}

		const imtauth::IRole::FeatureIds rolePermissions = roleInfoPtr->GetLocalPermissions();
		for (const QByteArray& permissionId : rolePermissions){
			const QByteArray normalizedPermissionId = permissionId.trimmed();
			if (normalizedPermissionId.isEmpty()){
				continue;
			}

			if (!tenantPermissionsSet.contains(normalizedPermissionId)){
				errorMessage = Translate(translationManagerPtr, QT_TRANSLATE_NOOP("CRoleDocumentValidatorComp", "Permission '%1' is not allowed for tenant '%2'"), languageId)
						.arg(QString::fromUtf8(normalizedPermissionId), QString::fromUtf8(tenantId));
				return false;
			}
		}
	}

	return true;
}


bool CRoleDocumentValidatorComp::CheckRoleIdUnique(
			const imtbase::IObjectCollection& roleCollection,
			const QByteArray& objectId,
			const QByteArray& roleId,
			const QByteArray& productId,
			const QByteArray& tenantId,
			imtbase::TenantType tenantType,
			QString& errorMessage,
			const iqt::ITranslationManager* translationManagerPtr,
			const QByteArray& languageId)
{
	imtauth::CTenantFilterParam tenantFilter;
	tenantFilter.SetTenantId(tenantId);
	tenantFilter.SetTenantType(tenantType);

	// The role ID is unique in its product without regard to case (IEC 62443-4-2 CR 1.4). The roles are selected by the
	// key of the role ID, an exact comparison that involves no rule of the database about case or escapes, or by exactly
	// this role ID (a collection without the key column). Each candidate is checked after loading.
	const QString roleIdKey = UserIdentifiers::CreateIdentifierKey(roleId);

	imtbase::CComplexCollectionFilter::FilterExpression roleIdExpr;
	roleIdExpr.logicalOperation = imtbase::IComplexCollectionFilter::LO_OR;
	roleIdExpr.fieldFilters << imtbase::IComplexCollectionFilter::FieldFilter(UserIdentifiers::s_roleIdKeyColumn, roleIdKey);
	roleIdExpr.fieldFilters << imtbase::IComplexCollectionFilter::FieldFilter("RoleId", QString::fromUtf8(roleId));

	imtbase::CComplexCollectionFilter::FilterExpression filterExpr;
	filterExpr.logicalOperation = imtbase::IComplexCollectionFilter::LO_AND;
	filterExpr.filterExpressions << roleIdExpr;
	filterExpr.fieldFilters << imtbase::IComplexCollectionFilter::FieldFilter("ProductId", QString::fromUtf8(productId));
	if (!objectId.isEmpty()){
		filterExpr.fieldFilters << imtbase::IComplexCollectionFilter::FieldFilter(
					"DocumentId", QString::fromUtf8(objectId), imtbase::IComplexCollectionFilter::FO_NOT_EQUAL);
	}

	imtbase::CComplexCollectionFilter complexFilter;
	complexFilter.SetFilterExpression(filterExpr);

	iprm::CParamsSet filterParams;
	filterParams.SetEditableParameter("TenantFilter", &tenantFilter);
	filterParams.SetEditableParameter("ComplexFilter", &complexFilter);

	ilog::CMessageContainer readErrors;
	const imtbase::IObjectCollection::Ids candidateIds = roleCollection.GetElementIds(0, -1, &filterParams, &readErrors);
	if (readErrors.GetWorstCategory() >= istd::IInformationProvider::IC_ERROR){
		errorMessage = Translate(translationManagerPtr, QT_TRANSLATE_NOOP("CRoleDocumentValidatorComp", "The roles cannot be read to check the role ID"), languageId);
		return false;
	}

	for (const QByteArray& candidateId : candidateIds){
		if (!objectId.isEmpty() && candidateId == objectId){
			continue;
		}

		imtbase::IObjectCollection::DataPtr dataPtr;
		const IRole* rolePtr = nullptr;
		if (roleCollection.GetObjectData(candidateId, dataPtr)){
			rolePtr = dynamic_cast<const IRole*>(dataPtr.GetPtr());
		}

		// A role that cannot be read may hold the ID
		if (rolePtr == nullptr){
			errorMessage = Translate(translationManagerPtr, QT_TRANSLATE_NOOP("CRoleDocumentValidatorComp", "The roles cannot be read to check the role ID"), languageId);
			return false;
		}

		// The collection may ignore the filter: only roles of the product count
		if (rolePtr->GetProductId() == productId && UserIdentifiers::CreateIdentifierKey(rolePtr->GetRoleId()) == roleIdKey){
			errorMessage = Translate(translationManagerPtr, QT_TRANSLATE_NOOP("CRoleDocumentValidatorComp", "A role with the ID '%1' already exists. Please choose another role name."), languageId).arg(QString::fromUtf8(rolePtr->GetRoleId()));
			return false;
		}
	}

	return true;
}


bool CRoleDocumentValidatorComp::CheckParentRolesInTenant(
			const imtbase::IObjectCollection& roleCollection,
			const QByteArrayList& parentRoleIds,
			const QByteArray& tenantId,
			imtbase::TenantType tenantType,
			QString& errorMessage,
			const iqt::ITranslationManager* translationManagerPtr,
			const QByteArray& languageId)
{
	if (parentRoleIds.isEmpty()){
		return true;
	}

	imtauth::CTenantFilterParam tenantFilter;
	tenantFilter.SetTenantId(tenantId);
	tenantFilter.SetTenantType(tenantType);

	imtbase::CComplexCollectionFilter::FilterExpression filterExpr;
	filterExpr.logicalOperation = imtbase::IComplexCollectionFilter::LO_OR;
	for (const QByteArray& parentRoleId : parentRoleIds){
		filterExpr.fieldFilters << imtbase::IComplexCollectionFilter::FieldFilter("DocumentId", QString::fromUtf8(parentRoleId));
	}

	imtbase::CComplexCollectionFilter complexFilter;
	complexFilter.SetFilterExpression(filterExpr);

	iprm::CParamsSet filterParams;
	filterParams.SetEditableParameter("TenantFilter", &tenantFilter);
	filterParams.SetEditableParameter("ComplexFilter", &complexFilter);

	const imtbase::ICollectionInfo::Ids tenantRoleIds = roleCollection.GetElementIds(0, -1, &filterParams);
	for (const QByteArray& parentRoleId : parentRoleIds){
		if (!tenantRoleIds.contains(parentRoleId)){
			errorMessage = Translate(translationManagerPtr, QT_TRANSLATE_NOOP("CRoleDocumentValidatorComp", "The parent role '%1' belongs to another organization"), languageId).arg(QString::fromUtf8(parentRoleId));
			return false;
		}
	}

	return true;
}


bool CRoleDocumentValidatorComp::CheckParentRolesInProduct(
			const imtbase::IObjectCollection& roleCollection,
			const QByteArrayList& parentRoleIds,
			const QByteArray& productId,
			QString& errorMessage,
			const iqt::ITranslationManager* translationManagerPtr,
			const QByteArray& languageId)
{
	for (const QByteArray& parentRoleId : parentRoleIds){
		imtbase::IObjectCollection::DataPtr dataPtr;
		const imtauth::IRole* parentRolePtr = roleCollection.GetObjectData(parentRoleId, dataPtr) ? dynamic_cast<const imtauth::IRole*>(dataPtr.GetPtr()) : nullptr;
		if (parentRolePtr == nullptr || parentRolePtr->GetProductId() != productId){
			errorMessage = Translate(translationManagerPtr, QT_TRANSLATE_NOOP("CRoleDocumentValidatorComp", "The parent role '%1' belongs to another product"), languageId).arg(QString::fromUtf8(parentRoleId));
			return false;
		}
	}

	return true;
}


} // namespace imtauth
