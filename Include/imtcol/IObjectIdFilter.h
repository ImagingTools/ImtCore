// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ACF includes
#include <iser/ISerializable.h>


namespace imtcol
{


/**
	Selection of the objects of a collection by their IDs, the parameter PARAM_ID of a selection.
	CT_IN selects the objects of the list only. With an empty list there is nothing to select: a database collection does
	not make such a selection and reports an error, and a remote collection does not send it, so a caller that has no IDs
	does not select. CT_NOT_IN selects all objects except those of the list, an empty list selects all.
*/
class IObjectIdFilter: virtual public iser::ISerializable
{
public:
	enum ConditionType
	{
		CT_IN,
		CT_NOT_IN
	};
	I_DECLARE_ENUM(ConditionType, CT_IN, CT_NOT_IN);

	/**
		ID of the filter in the parameters of a selection.
	*/
	static inline const QByteArray PARAM_ID = QByteArrayLiteral("ObjectIdFilter");

	virtual QByteArrayList GetObjectIds() const = 0;
	virtual void SetObjectIds(const QByteArrayList& objectIds) = 0;
	virtual ConditionType GetConditionType() const = 0;
	virtual void SetConditionType(ConditionType type) = 0;
};


} // namespace imtcol

