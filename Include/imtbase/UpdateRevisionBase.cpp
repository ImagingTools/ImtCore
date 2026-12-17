// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtbase/UpdateRevisionBase.h>


// ImtCore includes
#include <imtbase/COperationContext.h>
#include <imtbase/IRevisionStateProvider.h>


namespace imtbase
{


bool SetUpdateRevisionBase(
			const istd::IPolymorphic* revisionStateProviderPtr,
			const QByteArray& objectId,
			IOperationContext& operationContext)
{
	auto* contextPtr = dynamic_cast<COperationContext*>(&operationContext);
	if (contextPtr == nullptr){
		return false;
	}

	// A base that is not current any more must not stay in the context
	contextPtr->SetUpdateRevisionBase(IUpdateRevisionBase::RevisionState());

	const auto* providerPtr = dynamic_cast<const IRevisionStateProvider*>(revisionStateProviderPtr);
	if ((providerPtr == nullptr) || objectId.isEmpty()){
		return false;
	}

	IUpdateRevisionBase::RevisionState revisionState;
	if (!providerPtr->GetRevisionState(objectId, revisionState) || !revisionState.IsValid()){
		return false;
	}

	contextPtr->SetUpdateRevisionBase(revisionState);

	return true;
}


} // namespace imtbase


