// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ImtCore includes
#include <imtbase/CUnknownObject.h>
#include <imtbase/IObjectDifference.h>


namespace imtbase
{


/**
	Placeholder of a stored difference that cannot be created again, see \ref CUnknownObject.

	\ingroup Collection
*/
class CUnknownObjectDifference: public CUnknownObject, virtual public IObjectDifference
{
public:
	CUnknownObjectDifference(const QByteArray& typeId, const QByteArray& data);

	// reimplemented (imtbase::IObjectDifference)
	/**
		Always \c true: the difference cannot be interpreted, so the values must not be taken for equal.
	*/
	virtual bool HasDifferences() const override;
};


} // namespace imtbase


