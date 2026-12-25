// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtdoc/CCollectionDocumentServiceComp.h>


namespace imtdoc
{


// public methods

CCollectionDocumentServiceComp::CCollectionDocumentServiceComp()
	:m_collectionObserver(*this)
{
}


// protected methods

// reimplemented (icomp::CComponentBase)

void CCollectionDocumentServiceComp::OnComponentCreated()
{
	BaseClass::OnComponentCreated();

	if (IsSingleCopyMode() && m_collectionModelCompPtr.IsValid()){
		m_collectionObserver.RegisterModel(m_collectionModelCompPtr.GetPtr());
	}
}


void CCollectionDocumentServiceComp::OnComponentDestroyed()
{
	m_collectionObserver.UnregisterAllModels();

	BaseClass::OnComponentDestroyed();
}


// reimplemented (imtdoc::TCollectionDocumentServiceWrap)

imtbase::IObjectCollection* CCollectionDocumentServiceComp::GetCollection() const
{
	return m_collectionCompPtr.IsValid() ? m_collectionCompPtr.GetPtr() : nullptr;
}


// public methods of the embedded class CollectionObserver

CCollectionDocumentServiceComp::CollectionObserver::CollectionObserver(CCollectionDocumentServiceComp& parent)
	:m_parent(parent)
{
}


// protected methods of the embedded class CollectionObserver

// reimplemented (imod::CMultiModelDispatcherBase)

void CCollectionDocumentServiceComp::CollectionObserver::OnModelChanged(int /*modelId*/, const istd::IChangeable::ChangeSet& changeSet)
{
	const QByteArray objectId = changeSet.GetChangeInfo(imtbase::IObjectCollection::CN_OBJECT_DATA_CHANGED).toByteArray();
	if (!objectId.isEmpty()){
		m_parent.OnCollectionObjectChanged(objectId);
	}
}


} // namespace imtdoc
