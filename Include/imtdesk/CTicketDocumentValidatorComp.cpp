// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtdesk/CTicketDocumentValidatorComp.h>


// ImtCore includes
#include <imtdesk/ISupportTicket.h>


namespace imtdesk
{


// reimplemented (imtdoc::IDocumentValidator)

bool CTicketDocumentValidatorComp::ValidateDocumentData(
			const istd::IChangeable& document,
			QString& errorMessage,
			const iprm::IParamsSet* /*validationParams*/,
			const imtbase::IOperationContext* /*operationContextPtr*/) const
{
	const ISupportTicket* ticketPtr = dynamic_cast<const ISupportTicket*>(&document);
	if (ticketPtr == nullptr){
		errorMessage = QStringLiteral("Invalid document type for ticket validation");

		return false;
	}

	if (ticketPtr->GetTitle().trimmed().isEmpty()){
		errorMessage = QStringLiteral("Enter the title of the ticket");

		return false;
	}

	return true;
}


} // namespace imtdesk
