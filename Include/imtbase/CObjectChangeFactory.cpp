// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtbase/CObjectChangeFactory.h>


// ACF includes
#include <istd/TSingleFactory.h>
#include <iattr/TAttribute.h>

// ImtCore includes
#include <imtbase/CCompositeDifference.h>
#include <imtbase/CRevisionObjectLink.h>


namespace imtbase
{


// public methods

CObjectChangeFactory::CObjectChangeFactory(const IObjectCollection* collectionPtr)
	:m_collectionPtr(collectionPtr)
{
	RegisterFactory<istd::TSingleFactory<iser::IObject, CCompositeDifference>>(CCompositeDifference::GetTypeName());
	RegisterFactory<istd::TSingleFactory<iser::IObject, CRevisionObjectLink>>(CRevisionObjectLink::GetTypeName());
	RegisterFactory<istd::TSingleFactory<iser::IObject, iattr::CStringAttribute>>(iattr::CStringAttribute::GetTypeName());
	RegisterFactory<istd::TSingleFactory<iser::IObject, iattr::CIdAttribute>>(iattr::CIdAttribute::GetTypeName());
	RegisterFactory<istd::TSingleFactory<iser::IObject, iattr::CIntegerAttribute>>(iattr::CIntegerAttribute::GetTypeName());
	RegisterFactory<istd::TSingleFactory<iser::IObject, iattr::CRealAttribute>>(iattr::CRealAttribute::GetTypeName());
	RegisterFactory<istd::TSingleFactory<iser::IObject, iattr::CBooleanAttribute>>(iattr::CBooleanAttribute::GetTypeName());
}


// reimplemented (istd::TIFactory)

iser::IObjectUniquePtr CObjectChangeFactory::CreateInstance(const QByteArray& keyId) const
{
	iser::IObjectUniquePtr objectPtr = BaseClass::CreateInstance(keyId);

	CRevisionObjectLink* linkPtr = objectPtr.GetPtr<CRevisionObjectLink>();
	if (linkPtr != nullptr){
		linkPtr->SetCollectionPtr(m_collectionPtr);
	}

	return objectPtr;
}


} // namespace imtbase


