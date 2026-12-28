// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtdb/CStoredParamTypes.h>


namespace imtdb
{


// public methods

void CStoredParamTypes::AddType(const TypePtr& typePtr)
{
	m_types.push_back(typePtr);
}


void CStoredParamTypes::AddTypes(const CStoredParamTypes& types)
{
	m_types.insert(m_types.end(), types.m_types.begin(), types.m_types.end());
}


const CStoredParamTypes::Types& CStoredParamTypes::GetTypes() const
{
	return m_types;
}


const IStoredParamType* CStoredParamTypes::FindType(const iser::ISerializable& param) const
{
	for (const TypePtr& typePtr : m_types){
		if (typePtr->IsParamSupported(param)){
			return typePtr.get();
		}
	}

	return nullptr;
}


const IStoredParamType* CStoredParamTypes::FindType(const QByteArray& typeId) const
{
	for (const TypePtr& typePtr : m_types){
		if (typePtr->GetTypeId() == typeId){
			return typePtr.get();
		}
	}

	return nullptr;
}


} // namespace imtdb


