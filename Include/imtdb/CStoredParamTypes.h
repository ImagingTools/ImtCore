// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// STL includes
#include <memory>
#include <vector>

// ImtCore includes
#include <imtdb/IStoredParamType.h>


namespace imtdb
{


/**
	The types of parameters that a program knows. The type that was added first goes first.
*/
class CStoredParamTypes
{
public:
	typedef std::shared_ptr<const IStoredParamType> TypePtr;
	typedef std::vector<TypePtr> Types;

	void AddType(const TypePtr& typePtr);
	void AddTypes(const CStoredParamTypes& types);

	const Types& GetTypes() const;

	/**
		Find the first type that supports a parameter.
		\return	The type or \c nullptr. It exists as long as this object.
	*/
	const IStoredParamType* FindType(const iser::ISerializable& param) const;

	/**
		Find a type by its ID.
		\return	The type or \c nullptr. It exists as long as this object.
	*/
	const IStoredParamType* FindType(const QByteArray& typeId) const;

private:
	Types m_types;
};


} // namespace imtdb


