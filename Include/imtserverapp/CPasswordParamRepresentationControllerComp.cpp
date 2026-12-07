// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtserverapp/CPasswordParamRepresentationControllerComp.h>


// ImtCore includes
#include <imtcrypt/ISecretParam.h>
#include <GeneratedFiles/imtbasesdl/SDL/1.0/CPP/Settings.h>


namespace imtserverapp
{


// protected methods

QByteArray CPasswordParamRepresentationControllerComp::GetTypeId() const
{
	return sdl::V1_0::imtbase::CParamTypeIds::ParamTypeIdsFields::PasswordParam.toUtf8();
}


bool CPasswordParamRepresentationControllerComp::IsModelSupported(const istd::IChangeable& dataModel) const
{
	return (dynamic_cast<const imtcrypt::ISecretParam*>(&dataModel) != nullptr) && BaseClass::IsModelSupported(dataModel);
}


} // namespace imtserverapp


