// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtbase/CUnknownObjectDifference.h>


namespace imtbase
{


// public methods

CUnknownObjectDifference::CUnknownObjectDifference(const QByteArray& typeId, const QByteArray& data)
	:CUnknownObject(typeId, data)
{
}


// reimplemented (imtbase::IObjectDifference)

bool CUnknownObjectDifference::HasDifferences() const
{
	return true;
}


} // namespace imtbase


