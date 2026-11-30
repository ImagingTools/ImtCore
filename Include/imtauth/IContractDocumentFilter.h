// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QByteArrayList>

// ACF includes
#include <iser/ISerializable.h>
#include <istd/TSmartPtr.h>


namespace imtauth
{


/**
	Selection of the documents of a collection by the contracts they are shared under, as the organization of the
	tenant filter of the same selection sees them: its own documents it shares under a contract,
	and the documents an organization shares with it under a contract.
	\ingroup Tenant
*/
class IContractDocumentFilter: virtual public iser::ISerializable
{
public:
	enum FilterMode
	{
		/// The documents shared under one of the contracts
		FM_ANY = 0,
		/// The documents shared under any contract
		FM_WITH_CONTRACT,
		/// The documents not shared under a contract
		FM_WITHOUT_CONTRACT
	};

	I_DECLARE_ENUM(FilterMode, FM_ANY, FM_WITH_CONTRACT, FM_WITHOUT_CONTRACT);

	virtual FilterMode GetFilterMode() const = 0;
	virtual void SetFilterMode(FilterMode mode) = 0;

	/**
		The contracts of FM_ANY; no contract selects no document.
	*/
	virtual QByteArrayList GetContractIds() const = 0;
	virtual void SetContractIds(const QByteArrayList& contractIds) = 0;
};


typedef istd::TUniqueInterfacePtr<IContractDocumentFilter> IContractDocumentFilterUniquePtr;


} // namespace imtauth


