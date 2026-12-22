// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ACF includes
#include <iser/IObject.h>

// ImtCore includes
#include <imtbase/IObjectDifference.h>


namespace imtbase
{


/**
	Change of one value: the value before the change, the value after it and the difference between them.

	All three are model objects (\c iser::IObject), not text: the text that a user reads is only one way to show
	the change and is created from these objects when the change is shown. A value is either the object itself or
	a link to it (\ref IRevisionObjectLink); both are \c iser::IObject, so an entry can describe a system whose
	revisions are kept in a database as well as a self-contained export that holds every object.

	The entry is persistent: it is stored with the revision and read by later versions of the software. A reader
	creates the objects again by their factory IDs; an object whose factory is not known must stay readable as an
	entry, it only cannot be interpreted. The standard implementation then holds a \ref CUnknownObject, so check the
	type of a value before using it.

	\sa CObjectChange, IObjectDifference, ICompositeDifference
	\ingroup Collection
*/
class IObjectChange: virtual public iser::IObject
{
public:
	/**
		Type of the change, for example \c Change, \c Set, \c Clear, \c Add or \c Remove, or a type defined by the
		component that created the entry.
	*/
	virtual QByteArray GetChangeTypeId() const = 0;

	/**
		Stable technical identifier of the changed part, relative to the parent of the entry in a composite
		difference. It is not translated and identifies the part across revisions.
	*/
	virtual QByteArray GetKey() const = 0;

	/**
		Name of the changed part for the user, in the source language; it is translated when it is shown.
	*/
	virtual QString GetKeyName() const = 0;

	/**
		Value before the change, or \c nullptr if there was no value (the change set it or added the part).
	*/
	virtual const iser::IObject* GetOldValue() const = 0;

	/**
		Value after the change, or \c nullptr if there is no value any more (the change cleared or removed it).
	*/
	virtual const iser::IObject* GetNewValue() const = 0;

	/**
		Difference between the old and the new value, or \c nullptr if none is stored. A missing difference can
		be created from the values with an \ref IObjectComparator when it is needed.
	*/
	virtual const IObjectDifference* GetDifference() const = 0;
};


typedef istd::TUniqueInterfacePtr<IObjectChange> IObjectChangeUniquePtr;


} // namespace imtbase


