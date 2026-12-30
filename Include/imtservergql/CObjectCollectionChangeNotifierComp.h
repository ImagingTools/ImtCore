// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ACF includes
#include <imod/CSingleModelObserverBase.h>
#include <imod/TSingleModelObserverBase.h>

// ImtCore includes
#include <imtbase/IObjectCollection.h>
#include <imtservergql/CGqlPublisherCompBase.h>


namespace imtservergql
{


/**
	Notifier about changes in the underlaying object collection.
*/
class CObjectCollectionChangeNotifierComp:
			public imtservergql::CGqlPublisherCompBase,
			protected imod::TSingleModelObserverBase<imtbase::IObjectCollection>
{
public:
	typedef imtservergql::CGqlPublisherCompBase BaseClass;
	typedef imod::TSingleModelObserverBase<imtbase::IObjectCollection> BaseClass2;

	I_BEGIN_COMPONENT(CObjectCollectionChangeNotifierComp);
		I_ASSIGN(m_objectCollectionCompPtr, "ObjectCollection", "Object collection", true, "ObjectCollection");
		I_ASSIGN_TO(m_objectCollectionModelCompPtr, m_objectCollectionCompPtr, true);
		I_ASSIGN(m_collectionIdAttrPtr, "CollectionId", "Collection-ID", false, "");
		I_ASSIGN(m_tenantScopedAttrPtr, "TenantScoped", "Route document changes only to sessions that can see the documents", true, false);
		I_ASSIGN(m_dataSpaceScopedAttrPtr, "DataSpaceScoped", "Route changes within their exact data space; only service subscribers may relay the scope", true, false);
		I_ASSIGN(m_scopedRefreshOnlyAttrPtr, "ScopedRefreshOnly", "Send a product- and data-space-local refresh without object details to users", true, false);
		I_ASSIGN(m_isOpenToUsersAttrPtr, "OpenToUsers", "Any user may subscribe: the events tell nothing a user may not know", true, false);
		I_ASSIGN(m_documentShareManagerModelCompPtr, "DocumentShareManager", "Shares of the documents: a change of the shares of documents of the collection changes who sees them", false, "DocumentShareManager");
	I_END_COMPONENT;

protected:
	// reimplemented (imtgql::IGqlSubscriberController)
	virtual bool IsRequestSupported(const imtgql::CGqlRequest& gqlRequest) const override;
	virtual bool IsOpenFor(SubscriberKind subscriberKind, const imtgql::CGqlRequest& gqlRequest) const override;

	// reimplemented (icomp::CComponentBase)
	virtual void OnComponentCreated() override;
	virtual void OnComponentDestroyed() override;

	// reimplemented (imod::CSingleModelObserverBase)
	virtual void OnUpdate(const istd::IChangeable::ChangeSet& changeSet) override;

	/**
		The shares of documents changed: the lists of the collection are told when the documents are of it.
	*/
	void OnSharesUpdate(const istd::IChangeable::ChangeSet& changeSet);
	void PublishChange(const QByteArray& data, const std::function<bool(const imtgql::CGqlRequest&)>& isVisible = {});

private:
	class SharesObserver: public imod::CSingleModelObserverBase
	{
	public:
		explicit SharesObserver(CObjectCollectionChangeNotifierComp& parent): m_parent(parent){}

	protected:
		// reimplemented (imod::CSingleModelObserverBase)
		virtual void OnUpdate(const istd::IChangeable::ChangeSet& changeSet) override
		{
			m_parent.OnSharesUpdate(changeSet);
		}

	private:
		CObjectCollectionChangeNotifierComp& m_parent;
	};

	SharesObserver m_sharesObserver{*this};


protected:
	I_REF(imtbase::IObjectCollection, m_objectCollectionCompPtr);
	I_REF(imod::IModel, m_objectCollectionModelCompPtr);
	I_ATTR(QByteArray, m_collectionIdAttrPtr);
	I_ATTR(bool, m_tenantScopedAttrPtr);
	I_ATTR(bool, m_dataSpaceScopedAttrPtr);
	I_ATTR(bool, m_scopedRefreshOnlyAttrPtr);
	I_ATTR(bool, m_isOpenToUsersAttrPtr);
	I_REF(imod::IModel, m_documentShareManagerModelCompPtr);
};


} // namespace imtservergql

