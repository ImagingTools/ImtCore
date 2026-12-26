// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QByteArrayList>

// ImtCore includes
#include <imtbase/ICollectionObjectLink.h>


namespace imtbase
{


/**
	Link to a value as it was in one revision of an object of a collection.

	A change entry holds this link instead of the value when the value is kept in the database anyway, so a
	large value (a bitmap, a whole document) is not stored again with every change. To get rid of the database,
	for example for an export, the link is replaced by the object it points to: both are \c iser::IObject.

	As an \c iser::IObject the link has the factory ID of the link class, so a reader creates a link again and not
	the linked object; the type of the linked value is \ref GetLinkedTypeId. (\ref CObjectLink returns the type of
	the linked object as its factory ID, so it cannot be stored as a value of a change.)

	\ingroup Collection
*/
class IRevisionObjectLink: virtual public ICollectionObjectLink
{
public:
	/**
		Revision of the linked object.
	*/
	virtual qlonglong GetRevision() const = 0;

	/**
		Path of the value inside the linked object, or an empty path if the value is the whole object. The path
		uses the keys of the change entries, from the object to the value.
	*/
	virtual QByteArrayList GetValuePath() const = 0;

	/**
		Factory ID of the linked value.
	*/
	virtual QByteArray GetLinkedTypeId() const = 0;

	/**
		Load the linked object as it was in the revision \ref GetRevision. This is the whole object, also if
		\ref GetValuePath is not empty.

		\ref GetLinkedObject of the base interface does not know the revision: it returns the object as it is now.
		\return \c false if there is no collection or the revision cannot be loaded.
	*/
	virtual bool GetRevisionObject(imtbase::IObjectCollection::DataPtr& objectPtr) const = 0;
};


} // namespace imtbase


