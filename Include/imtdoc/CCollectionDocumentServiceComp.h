// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ACF includes
#include <imod/CMultiModelDispatcherBase.h>

// ImtCore includes
#include <imtdoc/TCollectionDocumentServiceWrap.h>
#include <imtdoc/CDocumentServiceComp.h>


namespace imtdoc
{


/**
	\ingroup imtdoc
	\brief Concrete ACF component that implements \c IDocumentService on top of an \c IObjectCollection.

	\c CCollectionDocumentServiceComp is the standard ready-to-use document
	service component for server-side multi-user scenarios.  It inherits
	the full implementation from
	\c TCollectionDocumentServiceWrap<CDocumentServiceComp> and adds only
	the \c "Collection" reference to the \c IObjectCollection that provides
	persistent storage (required).

	In single-copy mode the opened document, shared by all users, is updated
	when its object is changed in the collection past the document, unless it
	has unsaved changes. The own copies of the users are never updated.

	Single-copy mode (\c "IsSingleCopyMode") and state persistence of the opened
	documents (\c "StateFilePath", \c "StatePersistenceEnabler") are inherited
	from \c CDocumentServiceCompBase;
	the data of a restored document is loaded from the collection object
	(or its revision) addressed by the document source reference.

	Register it in the component descriptor with the interface
	\c imtdoc::IDocumentService so that clients can obtain it via the ACF
	service locator.
*/
class CCollectionDocumentServiceComp: public TCollectionDocumentServiceWrap<CDocumentServiceComp>
{
public:
	typedef TCollectionDocumentServiceWrap<CDocumentServiceComp> BaseClass;

	I_BEGIN_COMPONENT(CCollectionDocumentServiceComp)
		I_REGISTER_INTERFACE(imtdoc::IDocumentService)
		I_ASSIGN(m_collectionCompPtr, "Collection", "Document collection containing related documents", true, "Collection");
		I_ASSIGN_TO(m_collectionModelCompPtr, m_collectionCompPtr, false);
	I_END_COMPONENT

	CCollectionDocumentServiceComp();

protected:
	// reimplemented (icomp::CComponentBase)
	virtual void OnComponentCreated() override;
	virtual void OnComponentDestroyed() override;

	// reimplemented (imtdoc::TCollectionDocumentServiceWrap)
	virtual imtbase::IObjectCollection* GetCollection() const override;

private:
	/**
		Tells the service about the objects that are changed in the collection.
	*/
	class CollectionObserver: public imod::CMultiModelDispatcherBase
	{
	public:
		explicit CollectionObserver(CCollectionDocumentServiceComp& parent);

	protected:
		// reimplemented (imod::CMultiModelDispatcherBase)
		virtual void OnModelChanged(int modelId, const istd::IChangeable::ChangeSet& changeSet) override;

	private:
		CCollectionDocumentServiceComp& m_parent;
	};

private:
	I_REF(imtbase::IObjectCollection, m_collectionCompPtr);
	I_REF(imod::IModel, m_collectionModelCompPtr);

	CollectionObserver m_collectionObserver;
};


} // namespace imtdoc
