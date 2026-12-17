// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtbase/COperationContext.h>


// ACF includes
#include <istd/CChangeNotifier.h>

// ImtCore includes
#include <imtbase/COperationChanges.h>


namespace imtbase
{


// public methods

COperationContext::COperationContext()
	:m_tenantType(TT_ORGANIZATION)
{
	COperationChanges::PrepareCollection(m_changesCollection);
}


void COperationContext::SetOperationOwnerId(const imtbase::IOperationContext::IdentifableObjectInfo& operationOwnerId)
{
	if (m_operationOwnerId != operationOwnerId){
		istd::CChangeNotifier changeNotifier(this);

		m_operationOwnerId = operationOwnerId;
	}
}


void COperationContext::SetTenantId(const QByteArray& tenantId, TenantType tenantType)
{
	if (m_tenantId != tenantId || m_tenantType != tenantType){
		istd::CChangeNotifier changeNotifier(this);

		m_tenantId = tenantId;
		m_tenantType = tenantType;
	}
}


void COperationContext::SetOperationDescription(const QString& operationDescription)
{
	if (m_operationDescription != operationDescription){
		istd::CChangeNotifier changeNotifier(this);

		m_operationDescription = operationDescription;
	}
}


void COperationContext::SetUpdateRevisionBase(const RevisionState& revisionBase)
{
	if (m_updateRevisionBase != revisionBase){
		istd::CChangeNotifier changeNotifier(this);

		m_updateRevisionBase = revisionBase;
	}
}


// reimplemented (imtbase::IOperationContext)

imtbase::IOperationContext::IdentifableObjectInfo COperationContext::GetOperationOwnerId() const
{
	return m_operationOwnerId;
}


QByteArray COperationContext::GetTenantId() const
{
	return m_tenantId;
}


TenantType COperationContext::GetTenantType() const
{
	return m_tenantType;
}


QString COperationContext::GetOperationDescription() const
{
	return m_operationDescription;
}


imtbase::IObjectCollection* COperationContext::GetChangesCollection()
{
	return &m_changesCollection;
}


// reimplemented (imtbase::IUpdateRevisionBase)

IUpdateRevisionBase::RevisionState COperationContext::GetUpdateRevisionBase() const
{
	return m_updateRevisionBase;
}


} // namespace imtbase


