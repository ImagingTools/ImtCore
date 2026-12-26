// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ImtCore includes
#include <imtbase/IObjectDifference.h>


namespace imtbase
{


class IObjectChange;


/**
	Difference of a value made of parts: one change entry for every changed part.

	The entries can have composite differences of their own, so the difference of a document is a tree: the
	changes of the document, the changes of its parts and so on. The changelog of a revision is the composite
	difference between the document of the previous revision and the document of this revision.

	\ingroup Collection
*/
class ICompositeDifference: virtual public IObjectDifference
{
public:
	/**
		Number of changed parts.
	*/
	virtual int GetChangesCount() const = 0;

	/**
		Change of the part with the index \a index (from 0 to \ref GetChangesCount() - 1), or \c nullptr if the
		index is out of range.
	*/
	virtual const IObjectChange* GetChange(int index) const = 0;
};


} // namespace imtbase


