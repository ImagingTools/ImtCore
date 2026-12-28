// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauth/CTenantEntityBindingManagerComp.h>


// Qt includes
#include <QtCore/QDateTime>

// ACF includes
#include <istd/CChangeNotifier.h>
#include <iprm/CParamsSet.h>
#include <ilog/CMessageContainer.h>

// ImtCore includes
#include <imtauth/CollectionSelection.h>
#include <imtbase/CComplexCollectionFilter.h>
#include <imtbase/imtbase.h>


namespace imtauth
{


// reimplemented (imtauth::ITenantEntityBindingManager)

bool CTenantEntityBindingManagerComp::AddBinding(const QByteArray& tenantId, const QByteArray& entityType, const QByteArray& entityId)
{
	if (!m_bindingsCollectionCompPtr.IsValid() || !m_bindingFactoryCompPtr.IsValid()){
		SendErrorMessage(0, "Bindings collection or factory not configured", "CTenantEntityBindingManagerComp");
		return false;
	}

	if (tenantId.isEmpty() || entityType.isEmpty() || entityId.isEmpty()){
		SendErrorMessage(0, "AddBinding: tenantId, entityType, and entityId must not be empty", "CTenantEntityBindingManagerComp");
		return false;
	}

	ITenantEntityBindingUniquePtr bindingPtr = m_bindingFactoryCompPtr.CreateInstance();
	if (!bindingPtr.IsValid()){
		SendErrorMessage(0, "Failed to create binding object", "CTenantEntityBindingManagerComp");
		return false;
	}

	bindingPtr->SetTenantId(tenantId);
	bindingPtr->SetEntityType(entityType);
	bindingPtr->SetEntityId(entityId);
	bindingPtr->SetCreatedAt(QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs));

	QByteArray retVal = m_bindingsCollectionCompPtr->InsertNewObject("TenantEntityBinding", QString(), QString(), bindingPtr.GetPtr());
	if (retVal.isEmpty()){
		// ON CONFLICT DO NOTHING means the insert succeeds silently for duplicates,
		// but if this collection doesn't support that, log and return true (idempotent)
		SendInfoMessage(0, QStringLiteral("Binding may already exist for tenant '%1', entity '%2'/'%3'")
			.arg(tenantId, entityType, entityId), QStringLiteral("CTenantEntityBindingManagerComp"));
		return true;
	}

	return true;
}


bool CTenantEntityBindingManagerComp::RemoveBinding(const QByteArray& tenantId, const QByteArray& entityType, const QByteArray& entityId)
{
	if (!m_bindingsCollectionCompPtr.IsValid()){
		SendErrorMessage(0, "Bindings collection not configured", "CTenantEntityBindingManagerComp");
		return false;
	}

	QByteArrayList idsToRemove = FindBindingIds(tenantId, entityType, entityId);
	if (idsToRemove.isEmpty()){
		return true;
	}

	if (!m_bindingsCollectionCompPtr->RemoveElements(idsToRemove)){
		SendErrorMessage(0, QStringLiteral("Failed to remove binding for tenant '%1', entity '%2'/'%3'")
			.arg(tenantId, entityType, entityId), QStringLiteral("CTenantEntityBindingManagerComp"));
		return false;
	}

	return true;
}


bool CTenantEntityBindingManagerComp::RemoveAllBindingsForEntity(const QByteArray& entityType, const QByteArray& entityId)
{
	if (!m_bindingsCollectionCompPtr.IsValid()){
		SendErrorMessage(0, "Bindings collection not configured", "CTenantEntityBindingManagerComp");
		return false;
	}

	imtbase::IComplexCollectionFilter::FilterExpression filterExpr;
	filterExpr.fieldFilters << imtbase::IComplexCollectionFilter::FieldFilter("EntityType", QString::fromUtf8(entityType));
	filterExpr.fieldFilters << imtbase::IComplexCollectionFilter::FieldFilter("EntityId", QString::fromUtf8(entityId));

	imtbase::CComplexCollectionFilter complexFilter;
	complexFilter.SetFilterExpression(filterExpr);

	iprm::CParamsSet filterParams;
	filterParams.SetEditableParameter("ComplexFilter", &complexFilter);

	if (!m_bindingsCollectionCompPtr->RemoveElementSet(&filterParams)){
		SendErrorMessage(0, QStringLiteral("Failed to remove all bindings for entity '%1'/'%2'")
			.arg(entityType, entityId), QStringLiteral("CTenantEntityBindingManagerComp"));
		return false;
	}

	return true;
}


bool CTenantEntityBindingManagerComp::RemoveAllBindingsForTenant(const QByteArray& tenantId, const QByteArray& entityType)
{
	if (!m_bindingsCollectionCompPtr.IsValid()){
		SendErrorMessage(0, "Bindings collection not configured", "CTenantEntityBindingManagerComp");
		return false;
	}

	imtbase::IComplexCollectionFilter::FilterExpression filterExpr;
	filterExpr.fieldFilters << imtbase::IComplexCollectionFilter::FieldFilter("TenantId", QString::fromUtf8(tenantId));
	filterExpr.fieldFilters << imtbase::IComplexCollectionFilter::FieldFilter("EntityType", QString::fromUtf8(entityType));

	imtbase::CComplexCollectionFilter complexFilter;
	complexFilter.SetFilterExpression(filterExpr);

	iprm::CParamsSet filterParams;
	filterParams.SetEditableParameter("ComplexFilter", &complexFilter);

	if (!m_bindingsCollectionCompPtr->RemoveElementSet(&filterParams)){
		SendErrorMessage(0, QStringLiteral("Failed to remove all bindings for tenant '%1', type '%2'")
			.arg(tenantId, entityType), QStringLiteral("CTenantEntityBindingManagerComp"));
		return false;
	}

	return true;
}


bool CTenantEntityBindingManagerComp::HasBinding(const QByteArray& tenantId, const QByteArray& entityType, const QByteArray& entityId, bool* isReadPtr) const
{
	return !FindBindingIds(tenantId, entityType, entityId, isReadPtr).isEmpty();
}


bool CTenantEntityBindingManagerComp::FindBoundEntityIds(
			const QByteArray& tenantId,
			const QByteArray& entityType,
			const QByteArrayList& entityIds,
			QSet<QByteArray>& boundIds) const
{
	boundIds.clear();
	if (!m_bindingsCollectionCompPtr.IsValid()){
		return false;
	}

	typedef imtbase::IComplexCollectionFilter::FieldFilter FieldFilter;

	QByteArrayList uniqueIds = imtbase::UniqueIds(entityIds);
	uniqueIds.removeAll(QByteArray());

	constexpr qsizetype s_portionSize = 500;
	bool isRead = true;
	for (qsizetype offset = 0; offset < uniqueIds.size(); offset += s_portionSize){
		const QByteArrayList portionIds = uniqueIds.mid(offset, s_portionSize);
		const QSet<QByteArray> portion(portionIds.cbegin(), portionIds.cend());

		imtbase::IComplexCollectionFilter::FilterExpression idExpression;
		idExpression.logicalOperation = imtbase::IComplexCollectionFilter::LO_OR;
		for (const QByteArray& entityId : portionIds){
			idExpression.fieldFilters << FieldFilter("EntityId", QString::fromUtf8(entityId));
		}

		imtbase::IComplexCollectionFilter::FilterExpression expression;
		expression.fieldFilters << FieldFilter("EntityType", QString::fromUtf8(entityType));
		expression.fieldFilters << (tenantId.isEmpty()
					? FieldFilter("TenantType", static_cast<int>(imtbase::TT_ORGANIZATION))
					: FieldFilter("TenantId", QString::fromUtf8(tenantId)));
		expression.filterExpressions << idExpression;

		isRead = CollectionSelection::ReadObjects(
					*m_bindingsCollectionCompPtr,
					expression,
					[&](const QByteArray& /*bindingId*/, imtbase::IObjectCollection::DataPtr& dataPtr){
						const ITenantEntityBinding* bindingPtr = dynamic_cast<const ITenantEntityBinding*>(dataPtr.GetPtr());
						if (bindingPtr == nullptr){
							return false;
						}

						if (bindingPtr->GetEntityType() == entityType && portion.contains(bindingPtr->GetEntityId())
									&& (tenantId.isEmpty() || bindingPtr->GetTenantId() == tenantId)){
							boundIds.insert(bindingPtr->GetEntityId());
						}

						return true;
					},
					{"TenantId", "TenantType", "EntityType", "EntityId"}) && isRead;
	}

	return isRead;
}


QByteArrayList CTenantEntityBindingManagerComp::GetEntityIds(const QByteArray& tenantId, const QByteArray& entityType) const
{
	if (!m_bindingsCollectionCompPtr.IsValid()){
		return QByteArrayList();
	}

	imtbase::IComplexCollectionFilter::FilterExpression filterExpr;
	filterExpr.fieldFilters << imtbase::IComplexCollectionFilter::FieldFilter("TenantId", QString::fromUtf8(tenantId));
	filterExpr.fieldFilters << imtbase::IComplexCollectionFilter::FieldFilter("EntityType", QString::fromUtf8(entityType));

	imtbase::CComplexCollectionFilter complexFilter;
	complexFilter.SetFilterExpression(filterExpr);

	iprm::CParamsSet filterParams;
	filterParams.SetEditableParameter("ComplexFilter", &complexFilter);

	QByteArrayList bindingIds = m_bindingsCollectionCompPtr->GetElementIds(0, -1, &filterParams);

	QByteArrayList entityIds;
	for (const QByteArray& bindingId : bindingIds){
		imtbase::IObjectCollection::DataPtr dataPtr;
		if (m_bindingsCollectionCompPtr->GetObjectData(bindingId, dataPtr)){
			const ITenantEntityBinding* bindingPtr = dynamic_cast<const ITenantEntityBinding*>(dataPtr.GetPtr());
			if (bindingPtr != nullptr){
				entityIds.append(bindingPtr->GetEntityId());
			}
		}
	}

	return entityIds;
}


QByteArrayList CTenantEntityBindingManagerComp::GetTenantIds(const QByteArray& entityType, const QByteArray& entityId) const
{
	QByteArrayList retVal;
	if (entityType.isEmpty() || entityId.isEmpty()){
		return retVal;
	}

	imtbase::IComplexCollectionFilter::FilterExpression filterExpr;
	filterExpr.fieldFilters << imtbase::IComplexCollectionFilter::FieldFilter("EntityType", QString::fromUtf8(entityType));
	filterExpr.fieldFilters << imtbase::IComplexCollectionFilter::FieldFilter("EntityId", QString::fromUtf8(entityId));

	for (const QByteArray& bindingId : SelectBindingIds(filterExpr, nullptr)){
		imtbase::IObjectCollection::DataPtr dataPtr;
		const ITenantEntityBinding* bindingPtr = m_bindingsCollectionCompPtr->GetObjectData(bindingId, dataPtr) ? dynamic_cast<const ITenantEntityBinding*>(dataPtr.GetPtr()) : nullptr;
		if (bindingPtr != nullptr && !bindingPtr->GetTenantId().isEmpty() && !retVal.contains(bindingPtr->GetTenantId())){
			retVal.append(bindingPtr->GetTenantId());
		}
	}

	return retVal;
}


bool CTenantEntityBindingManagerComp::HasOrganizationBinding(const QByteArray& entityType, const QByteArray& entityId, bool* isReadPtr) const
{
	if (entityType.isEmpty() || entityId.isEmpty()){
		if (isReadPtr != nullptr){
			*isReadPtr = true;
		}

		return false;
	}

	imtbase::IComplexCollectionFilter::FilterExpression filterExpr;
	filterExpr.fieldFilters << imtbase::IComplexCollectionFilter::FieldFilter("EntityType", QString::fromUtf8(entityType));
	filterExpr.fieldFilters << imtbase::IComplexCollectionFilter::FieldFilter("EntityId", QString::fromUtf8(entityId));
	filterExpr.fieldFilters << imtbase::IComplexCollectionFilter::FieldFilter("TenantType", static_cast<int>(imtbase::TT_ORGANIZATION));

	return !SelectBindingIds(filterExpr, isReadPtr).isEmpty();
}


// private methods

QByteArrayList CTenantEntityBindingManagerComp::FindBindingIds(const QByteArray& tenantId, const QByteArray& entityType, const QByteArray& entityId, bool* isReadPtr) const
{
	imtbase::IComplexCollectionFilter::FilterExpression filterExpr;
	filterExpr.fieldFilters << imtbase::IComplexCollectionFilter::FieldFilter("TenantId", QString::fromUtf8(tenantId));
	filterExpr.fieldFilters << imtbase::IComplexCollectionFilter::FieldFilter("EntityType", QString::fromUtf8(entityType));
	filterExpr.fieldFilters << imtbase::IComplexCollectionFilter::FieldFilter("EntityId", QString::fromUtf8(entityId));

	return SelectBindingIds(filterExpr, isReadPtr);
}


QByteArrayList CTenantEntityBindingManagerComp::SelectBindingIds(const imtbase::IComplexCollectionFilter::FilterExpression& filterExpression, bool* isReadPtr) const
{
	if (isReadPtr != nullptr){
		*isReadPtr = m_bindingsCollectionCompPtr.IsValid();
	}

	if (!m_bindingsCollectionCompPtr.IsValid()){
		return QByteArrayList();
	}

	imtbase::CComplexCollectionFilter complexFilter;
	complexFilter.SetFilterExpression(filterExpression);

	iprm::CParamsSet filterParams;
	filterParams.SetEditableParameter("ComplexFilter", &complexFilter);

	ilog::CMessageContainer readErrors;
	const QByteArrayList retVal = m_bindingsCollectionCompPtr->GetElementIds(0, -1, &filterParams, &readErrors);
	if (isReadPtr != nullptr && readErrors.GetWorstCategory() >= istd::IInformationProvider::IC_ERROR){
		*isReadPtr = false;
	}

	return retVal;
}


} // namespace imtauth
