// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ImtCore includes
#include <imtbase/IUpdateRevisionBase.h>


namespace imtbase
{


/**
	Tells the revisions that an object has now in its storage, see IUpdateRevisionBase.

	Implemented by the SQL object collection (imtdb::CSqlDatabaseObjectCollectionComp) and by the change generator
	CDocumentChangeGeneratorCompBase, which asks the collection it reads the stored documents from. A caller that
	generates the changes of an update itself reads the revisions before, so that the write is refused if the document
	changed in the meantime: see SetUpdateRevisionBase() in imtbase/UpdateRevisionBase.h.
*/
class IRevisionStateProvider: virtual public istd::IPolymorphic
{
public:
	/**
		Read the revisions that the object \a objectId has now.
		A storage without revisions, or an object that has none, gives a state that is not valid.
		\return false if the state could not be read.
	*/
	virtual bool GetRevisionState(const QByteArray& objectId, IUpdateRevisionBase::RevisionState& state) const = 0;
};


} // namespace imtbase


