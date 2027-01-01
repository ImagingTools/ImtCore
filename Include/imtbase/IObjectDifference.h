// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ACF includes
#include <iser/IObject.h>


namespace imtbase
{


/**
	Common base of all objects that describe the difference between two values.

	The difference is a model of its own and its type does not have to be the type of the values: the difference
	of two bitmaps can be a mask of the changed areas, the difference of two texts a list of insertions and
	deletions, the difference of two documents a list of changes of their parts (\ref ICompositeDifference).
	Like the values, a difference is an \c iser::IObject, so it can be stored, exported and created again by its
	factory ID.

	\sa IObjectChange, IObjectComparator
	\ingroup Collection
*/
class IObjectDifference: virtual public iser::IObject
{
public:
	/**
		Check whether the compared values differ at all. A difference without differences describes two values
		that are equal in the sense of the comparison, even if their data is not identical (for example two
		bitmaps that differ below the tolerance of the comparison).
	*/
	virtual bool HasDifferences() const = 0;
};


typedef istd::TUniqueInterfacePtr<IObjectDifference> IObjectDifferenceUniquePtr;


} // namespace imtbase


