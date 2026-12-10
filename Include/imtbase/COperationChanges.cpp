// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtbase/COperationChanges.h>


// ACF includes
#include <istd/TSingleFactory.h>
#include <iser/CJsonMemReadArchive.h>
#include <iser/CJsonMemWriteArchive.h>

// ImtCore includes
#include <imtbase/COperationDescription.h>


namespace imtbase
{


const QByteArray COperationChanges::s_operationInfoTypeId = QByteArrayLiteral("OperationInfo");


// public static methods

bool COperationChanges::HasChanges(const IOperationContext* operationContextPtr)
{
	if (operationContextPtr == nullptr){
		return false;
	}

	// The changes collection is only read here.
	const IObjectCollection* changesPtr = const_cast<IOperationContext*>(operationContextPtr)->GetChangesCollection();

	return (changesPtr != nullptr) && !changesPtr->GetElementIds().isEmpty();
}


QByteArray COperationChanges::ToJson(const IOperationContext* operationContextPtr, const iser::IVersionInfo* versionInfoPtr)
{
	if (!HasChanges(operationContextPtr)){
		return QByteArray();
	}

	auto* changesPtr = dynamic_cast<iser::ISerializable*>(const_cast<IOperationContext*>(operationContextPtr)->GetChangesCollection());
	if (changesPtr == nullptr){
		return QByteArray();
	}

	iser::CJsonMemWriteArchive archive(versionInfoPtr);
	if (!changesPtr->Serialize(archive)){
		return QByteArray();
	}

	return archive.GetData();
}


void COperationChanges::PrepareCollection(CObjectCollection& changesCollection)
{
	typedef istd::TSingleFactory<istd::IChangeable, COperationDescription> OperationDescriptionFactory;
	changesCollection.RegisterFactory<OperationDescriptionFactory>(s_operationInfoTypeId);
}


bool COperationChanges::FromJson(const QByteArray& json, CObjectCollection& changesCollection)
{
	PrepareCollection(changesCollection);

	if (json.trimmed().isEmpty()){
		return false;
	}

	iser::CJsonMemReadArchive archive(json);

	return changesCollection.Serialize(archive);
}


} // namespace imtbase


