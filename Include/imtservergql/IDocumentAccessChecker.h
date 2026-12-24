// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ACF includes
#include <istd/IPolymorphic.h>

// ImtCore includes
#include <imtauth/IDocumentShareInfo.h>


class QString;

namespace imtgql
{
class CGqlRequest;
}


namespace imtservergql
{


/**
	Tells who may open and save the documents of a collection whose access does not follow the organizations.
*/
class IDocumentAccessChecker: virtual public istd::IPolymorphic
{
public:
	/**
		Check the access of the request to a stored document.
		\param objectId     ID of the document in its collection.
		\param accessLevel  \c DAL_VIEW to open the document, \c DAL_EDIT to save it.
		\param errorMessage Reason of the refusal, shown to the user.
	*/
	virtual bool CheckDocumentAccess(
				const imtgql::CGqlRequest& gqlRequest,
				const QByteArray& objectId,
				imtauth::IDocumentShareInfo::AccessLevel accessLevel,
				QString& errorMessage) const = 0;
};


} // namespace imtservergql


