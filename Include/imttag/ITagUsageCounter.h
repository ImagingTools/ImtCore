// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QByteArrayList>
#include <QtCore/QMap>

// ACF includes
#include <istd/IPolymorphic.h>


namespace imttag
{


/**
	Counts the assignments of tags where they are stored.
*/
class ITagUsageCounter: virtual public istd::IPolymorphic
{
public:
	/**
		Get the number of the entities each of the tags is assigned to, all tags at once.
		\param tenantId	Only the entities of this tenant are counted; all of them if it is empty.
		\param counts	The counts by the tag; a tag without an entity is not contained.
		\return False if the assignments could not be read.
	*/
	virtual bool CountTagUsages(const QByteArrayList& tagIds, const QByteArray& tenantId, QMap<QByteArray, int>& counts) const = 0;
};


} // namespace imttag


