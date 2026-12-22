// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ACF includes
#include <istd/TComposedFactory.h>
#include <iser/IObject.h>


namespace imtbase
{


class IObjectCollection;


/**
	Factory of the values and differences of object changes.

	It knows the standard types: \ref CCompositeDifference, \ref CRevisionObjectLink and the simple values
	\c iattr::CStringAttribute, \c CIdAttribute, \c CIntegerAttribute, \c CRealAttribute and \c CBooleanAttribute.
	A product registers the types of its own values and differences with \c RegisterFactory, under the factory ID that
	the objects return.

	\sa CObjectChange
	\ingroup Collection
*/
class CObjectChangeFactory: public istd::TComposedFactory<iser::IObject>
{
public:
	typedef istd::TComposedFactory<iser::IObject> BaseClass;

	/**
		\param collectionPtr	Collection that the created links refer to. It is not owned and must exist as long as
							the created links are used.
	*/
	explicit CObjectChangeFactory(const IObjectCollection* collectionPtr = nullptr);

	// reimplemented (istd::TIFactory)
	virtual iser::IObjectUniquePtr CreateInstance(const QByteArray& keyId = "") const override;

private:
	const IObjectCollection* m_collectionPtr;
};


} // namespace imtbase


