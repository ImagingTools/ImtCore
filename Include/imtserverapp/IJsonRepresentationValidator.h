// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QJsonObject>
#include <QtCore/QString>

// ACF includes
#include <istd/IChangeable.h>
#include <iprm/IParamsSet.h>


namespace imtserverapp
{


/**
	Checks a JSON representation before it is applied to a data model, without changing the model.
	A representation controller implements it beside IJsonRepresentationController, so a whole set of parameters can
	be checked first and changed only if every parameter is valid.
*/
class IJsonRepresentationValidator: virtual public istd::IPolymorphic
{
public:
	/**
		Check whether the representation can be applied to the data model.
		\param errorMessage	Reason of a refusal, readable by the user. A set of parameters puts the path of the parameter
							in front of it, e.g. "Sessions / Session lifetime: 5 is out of the allowed limits 60...86400".
		\param paramsPtr	Request parameters, e.g. the language of the names in errorMessage (LanguageParam)
	*/
	virtual bool CheckRepresentation(
				const QJsonObject& representation,
				const istd::IChangeable& dataModel,
				QString& errorMessage,
				const iprm::IParamsSet* paramsPtr = nullptr) const = 0;
};


} // namespace imtserverapp


