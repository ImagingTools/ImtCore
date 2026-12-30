// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ACF includes
#include <istd/IPolymorphic.h>


namespace imtcol
{


class ICollectionHeadersProvider: virtual public istd::IPolymorphic
{
public:
	enum FieldType
	{
		FT_SCALAR,
		FT_ARRAY
	};
	I_DECLARE_ENUM(FieldType, FT_SCALAR, FT_ARRAY);

	/**
		What the values of a column are, so that a client shows them as such.
	*/
	enum ValueType
	{
		VT_TEXT,
		/// A time in ISO 8601 UTC; a client shows it in its own time zone and locale
		VT_DATE_TIME
	};
	I_DECLARE_ENUM(ValueType, VT_TEXT, VT_DATE_TIME);

	struct HeaderInfo
	{
		QByteArray headerId;
		QString headerName;
		bool sortable = true;
		bool filterable = true;
		QByteArray permissionId;
		FieldType fieldType = FT_SCALAR;
		ValueType valueType = VT_TEXT;

		bool operator == (const HeaderInfo& other) const
		{
			return (headerId == other.headerId) &&
					(fieldType == other.fieldType) &&
					(valueType == other.valueType) &&
					(headerName == other.headerName) &&
					(sortable == other.sortable) &&
					(filterable == other.filterable) &&
					(permissionId == other.permissionId) ;
		}
	};

	typedef QByteArrayList HeaderIds;

	virtual HeaderIds GetHeaderIds() const = 0;
	virtual bool GetHeaderInfo(const QByteArray& headerId, HeaderInfo& headerInfo) const = 0;
};


} // namespace imtcol


