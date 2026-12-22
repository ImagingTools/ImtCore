// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ACF includes
#include <ilog/TLoggerCompWrap.h>

// ImtCore includes
#include <imtserverapp/TJsonRepresentationControllerWrap.h>
#include <GeneratedFiles/imtbasesdl/SDL/1.0/CPP/Settings_fwd.h>


namespace imtserverapp
{


/**
	Write-only representation of a secret (imtcrypt::ISecretParam with a text), e.g. the password of the SMTP server,
	for clients that must not read it (SecretParam). The representation only tells whether the secret has a value;
	a change with an empty text keeps the secret, a change with a text replaces it.
	PasswordParamRepresentationController, which gives the value, stays for local tools like the configurator.
*/
class CSecretParamRepresentationControllerComp:
			public ilog::CLoggerComponentBase,
			public TJsonRepresentationControllerWrap<sdl::V1_0::imtbase::CSecretParam>
{
public:
	typedef ilog::CLoggerComponentBase BaseClass;

	I_BEGIN_COMPONENT(CSecretParamRepresentationControllerComp)
		I_REGISTER_INTERFACE(IJsonRepresentationController);
	I_END_COMPONENT;

protected:
	// reimplemented (TJsonRepresentationControllerWrap<sdl::V1_0::imtbase::CSecretParam>)
	virtual QByteArray GetTypeId() const override;
	virtual bool IsModelSupported(const istd::IChangeable& dataModel) const override;
	virtual bool GetSdlRepresentationFromDataModel(
				sdl::V1_0::imtbase::CSecretParam& sdlRepresentation,
				const istd::IChangeable& dataModel,
				const iprm::IParamsSet* paramsPtr = nullptr) const override;
	virtual bool GetDataModelFromSdlRepresentation(
				istd::IChangeable& dataModel,
				const sdl::V1_0::imtbase::CSecretParam& sdlRepresentation) const override;
};


} // namespace imtserverapp


