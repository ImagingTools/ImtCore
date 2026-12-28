// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// STL includes
#include <memory>
#include <vector>

// ImtCore includes
#include <imtdb/IStoredParamType.h>


namespace imtdb
{


typedef std::shared_ptr<const IStoredParamType> StoredParamTypePtr;
typedef std::vector<StoredParamTypePtr> StoredParamTypes;


/**
	Create the types of the parameters of ACF and ImtCore.
	A parameter is supported by one of them at most, except a parameter with several of the interfaces: the first type is used for it.

	\c DatabaseAccess, \c ServerConnection, \c Schedule, \c TracingLevel, \c Url, \c FileName, \c Number, \c Selection, \c Enableable,
	\c Text, \c Name, \c Id
*/
StoredParamTypes CreateStandardParamTypes();


} // namespace imtdb


