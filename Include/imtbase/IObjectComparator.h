// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QString>

// ACF includes
#include <istd/IPolymorphic.h>
#include <iser/IObject.h>

// ImtCore includes
#include <imtbase/IObjectDifference.h>


namespace imtbase
{


/**
	Creates the difference between two values.

	A comparator knows some types of values and the model of their difference; a comparator of a document
	compares its parts with the comparators of the parts and returns an \ref ICompositeDifference.

	\ingroup Collection
*/
class IObjectComparator: virtual public istd::IPolymorphic
{
public:
	/**
		Check whether the comparator can compare these two values.
	*/
	virtual bool IsComparisonSupported(const iser::IObject& oldValue, const iser::IObject& newValue) const = 0;

	/**
		Create the difference between \a oldValue and \a newValue.
		\return The difference, or an invalid pointer if the values cannot be compared; \a errorMessage then
				says why. Equal values give a difference without differences, not an invalid pointer.
	*/
	virtual IObjectDifferenceUniquePtr CompareObjects(
				const iser::IObject& oldValue,
				const iser::IObject& newValue,
				QString& errorMessage) const = 0;
};


} // namespace imtbase


