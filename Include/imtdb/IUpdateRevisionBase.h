// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QtGlobal>

// ACF includes
#include <istd/IPolymorphic.h>


namespace imtdb
{


/**
	Revisions of a document that a write was prepared against, for example the revision that the changes of the write
	were generated from.

	An operation context that also implements this interface makes a document delegate write the new revision only if
	the document still has these revisions: the new row gets the revision number lastRevision + 1, and only the current
	row of the revision currentRevision is deactivated. If another revision was written or activated in the meantime,
	a unique index of the document table refuses the write and the collection reports IObjectCollection::OS_CONFLICT.
*/
class IUpdateRevisionBase: virtual public istd::IPolymorphic
{
public:
	struct RevisionState
	{
		/**
			Revision number of the current row (Active or Disabled), -1 if the document has none.
		*/
		qint64 currentRevision = -1;

		/**
			Highest revision number of the document, -1 if the document has none.
		*/
		qint64 lastRevision = -1;

		bool IsValid() const
		{
			return (currentRevision >= 0) && (lastRevision >= currentRevision);
		}
	};

	/**
		The revisions the write was prepared against. A state that is not valid writes without the check.
	*/
	virtual RevisionState GetUpdateRevisionBase() const = 0;
};


} // namespace imtdb


