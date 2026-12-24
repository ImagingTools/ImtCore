// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ACF includes
#include <icomp/CComponentBase.h>

// ImtCore includes
#include <imtdoc/IDocumentValidator.h>


namespace imtdesk
{


/**
	Validates ticket documents before save: a ticket has a title, lists and notifications show the ticket by it.
*/
class CTicketDocumentValidatorComp:
			public icomp::CComponentBase,
			virtual public imtdoc::IDocumentValidator
{
public:
	typedef icomp::CComponentBase BaseClass;

	I_BEGIN_COMPONENT(CTicketDocumentValidatorComp)
		I_REGISTER_INTERFACE(imtdoc::IDocumentValidator);
	I_END_COMPONENT

	// reimplemented (imtdoc::IDocumentValidator)
	virtual bool ValidateDocumentData(
				const istd::IChangeable& document,
				QString& errorMessage,
				const iprm::IParamsSet* validationParams = nullptr,
				const imtbase::IOperationContext* operationContextPtr = nullptr) const override;
};


} // namespace imtdesk
