// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtbase/CUnknownObject.h>


namespace imtbase
{


// public methods

CUnknownObject::CUnknownObject(const QByteArray& typeId, const QByteArray& data)
	:m_typeId(typeId),
	m_data(data)
{
}


const QByteArray& CUnknownObject::GetStoredData() const
{
	return m_data;
}


// reimplemented (iser::IObject)

QByteArray CUnknownObject::GetFactoryId() const
{
	return m_typeId;
}


// reimplemented (iser::ISerializable)

bool CUnknownObject::Serialize(iser::IArchive& /*archive*/)
{
	return false;
}


} // namespace imtbase


