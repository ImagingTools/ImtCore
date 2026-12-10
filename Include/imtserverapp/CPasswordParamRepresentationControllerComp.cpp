// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtserverapp/CPasswordParamRepresentationControllerComp.h>


// ACF includes
#include <iprm/ITextParam.h>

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
	return (dynamic_cast<const imtcrypt::ISecretParam*>(&dataModel) != nullptr) && (dynamic_cast<const iprm::ITextParam*>(&dataModel) != nullptr);
}


} // namespace imtserverapp


