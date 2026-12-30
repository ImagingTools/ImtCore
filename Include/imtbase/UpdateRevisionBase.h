// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QByteArray>

// ACF includes
#include <istd/IPolymorphic.h>


namespace imtbase
{


class IOperationContext;


/**
	Set the revisions that the object \a objectId has now as the revision base of \a operationContext (IUpdateRevisionBase),
	so that the update of the object is refused as a conflict if the object is changed before the update is stored.

	Call it before the changes of the update are generated: they are then compared with this revision or a newer one, and
	a newer one makes the write fail. \a revisionStateProviderPtr gives the revisions if it implements IRevisionStateProvider,
	for example the change generator (CDocumentChangeGeneratorCompBase asks the collection it compares with) or the
	collection itself.

	\return true if the context has a valid revision base now. False if the provider or the context do not support it
	(the context must be a COperationContext), the object has no revisions or they could not be read: the update is then
	written without the check, as before.
*/
bool SetUpdateRevisionBase(
			const istd::IPolymorphic* revisionStateProviderPtr,
			const QByteArray& objectId,
			IOperationContext& operationContext);


} // namespace imtbase


