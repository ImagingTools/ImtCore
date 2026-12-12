// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QtGlobal>

// ACF includes
#include <istd/IPolymorphic.h>


namespace imtbase
{


/**
	Revisions of a document that a write was prepared against, for example the revision that the changes of the write
	were generated from.

	An operation context that also implements this interface makes a document delegate write the new revision only if
	the document is still in this state: the new row gets the revision number lastRevision + 1, and only the current row
	of the revision currentRevision is replaced, and only if it is still active (or still deleted, see isCurrentActive).
	If another revision was written or activated in the meantime, or the document was deleted or restored, the database
	refuses the write and the collection reports IObjectCollection::OS_CONFLICT.

	imtbase::COperationContext implements this interface, see COperationContext::SetUpdateRevisionBase(). The revisions
	are read with IRevisionStateProvider before the changes of the write are generated.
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

		/**
			True if the current row is active, false if it is disabled: the document is deleted and can be restored.
		*/
		bool isCurrentActive = true;

		bool IsValid() const
		{
			return (currentRevision >= 0) && (lastRevision >= currentRevision);
		}

		bool operator==(const RevisionState& other) const
		{
			return (currentRevision == other.currentRevision)
						&& (lastRevision == other.lastRevision)
						&& (isCurrentActive == other.isCurrentActive);
		}

		bool operator!=(const RevisionState& other) const
		{
			return !operator==(other);
		}
	};

	/**
		The revisions the write was prepared against. A state that is not valid writes without the check.
	*/
	virtual RevisionState GetUpdateRevisionBase() const = 0;
};


} // namespace imtbase


