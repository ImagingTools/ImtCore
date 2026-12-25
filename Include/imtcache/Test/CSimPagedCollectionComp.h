// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// STL includes
#include <functional>

// Qt includes
#include <QtCore/QDateTime>

// ACF includes
#include <icomp/CComponentBase.h>

// ImtCore includes
#include <imtbase/CObjectCollection.h>
#include <imtbase/IComplexCollectionFilter.h>


/**
	Remote collection as a cache builder sees it: it gives its objects in pages ordered by the time of the last change and
	the id, after the cursor of the filter, and no iterator. Between two pages the objects may change.
*/
class CSimPagedCollectionComp:
			public icomp::CComponentBase,
			public imtbase::CObjectCollection
{
public:
	using BaseClass		= icomp::CComponentBase;
	using BaseClass2	= imtbase::CObjectCollection;

	I_BEGIN_COMPONENT(CSimPagedCollectionComp)
		I_REGISTER_INTERFACE(imtbase::IObjectCollection)
	I_END_COMPONENT;

	/**
		Stores the object with this id, or changes the stored one.
	*/
	void SetItem(const QByteArray& itemId, const QString& name, const QDateTime& changedAt);

	void RemoveItem(const QByteArray& itemId);

	/**
		The number of the pages given so far.
	*/
	int GetPageCount() const;

	// reimplemented (imtbase::IObjectCollection)
	virtual imtbase::IObjectCollectionUniquePtr CreateSubCollection(
				int offset = 0,
				int count = -1,
				const iprm::IParamsSet* selectionParamsPtr = nullptr) const override;

	// reimplemented (imtbase::ICollectionInfo)
	virtual int GetElementsCount(
				const iprm::IParamsSet* selectionParamsPtr = nullptr,
				ilog::IMessageConsumer* logPtr = nullptr) const override;
	virtual Ids GetElementIds(
				int offset = 0,
				int count = -1,
				const iprm::IParamsSet* selectionParamsPtr = nullptr,
				ilog::IMessageConsumer* logPtr = nullptr) const override;

	/// Called after a page was given, with the number of the pages given so far.
	std::function<void(int)> onPageGiven;

	/// The ids cannot be read, as from a server that does not respond.
	bool isIdReadFailing = false;

private:
	struct Item
	{
		QByteArray id;
		QString name;
		QDateTime changedAt;
	};

	static bool IsAccepted(const Item& item, const imtbase::IComplexCollectionFilter::FilterExpression& expression);

private:
	QList<Item> m_items;
	mutable int m_pageCount = 0;
};

