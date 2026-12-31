// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtserverapp/CServerConnectionParamRepresentationControllerComp.h>
#include <GeneratedFiles/imtbasesdl/SDL/1.0/CPP/Settings.h>


// ImtCore includes
#include <imtcom/IServerConnectionInterface.h>


namespace imtserverapp
{


// protected methods

// reimplemented (imtserverapp::TJsonRepresentationControllerWrap<sdl::V1_0::imtbase::CUrlParam>)

QByteArray CServerConnectionParamRepresentationControllerComp::GetTypeId() const
{
	return sdl::V1_0::imtbase::CParamTypeIds::ParamTypeIdsFields::ServerConnectionParam.toUtf8();
}


bool CServerConnectionParamRepresentationControllerComp::IsModelSupported(const istd::IChangeable& dataModel) const
{
	const auto* serverConnectionParamPtr = dynamic_cast<const imtcom::IServerConnectionInterface*>(&dataModel);

	return serverConnectionParamPtr != nullptr;
}


bool CServerConnectionParamRepresentationControllerComp::GetSdlRepresentationFromDataModel(
			sdl::V1_0::imtbase::CServerConnectionParam& sdlRepresentation,
			const istd::IChangeable& dataModel,
			const iprm::IParamsSet* /*paramsPtr*/) const
{
	const imtcom::IServerConnectionInterface* serverConnectionParamPtr =
				dynamic_cast<const imtcom::IServerConnectionInterface*>(&dataModel);
	Q_ASSERT(serverConnectionParamPtr != nullptr);
	if (serverConnectionParamPtr == nullptr){
		return false;
	}

	const QString host = serverConnectionParamPtr->GetHost();
	sdlRepresentation.host = host;

	const int flags = serverConnectionParamPtr->GetConnectionFlags();
	sdlRepresentation.isSecure = (flags & imtcom::IServerConnectionInterface::CF_SECURE) != 0;

	int httpPort = serverConnectionParamPtr->GetPort(imtcom::IServerConnectionInterface::PT_HTTP);
	sdlRepresentation.httpPort = httpPort;

	const int wsPort = serverConnectionParamPtr->GetPort(imtcom::IServerConnectionInterface::PT_WEBSOCKET);
	const bool isSinglePort = !serverConnectionParamPtr->GetSupportedProtocols().contains(imtcom::IServerConnectionInterface::PT_WEBSOCKET)
				&& (wsPort >= 0)
				&& (wsPort == httpPort);
	sdlRepresentation.isSinglePort = isSinglePort;
	if (!isSinglePort){
		sdlRepresentation.wsPort = wsPort;
	}

	return true;
}


bool CServerConnectionParamRepresentationControllerComp::GetDataModelFromSdlRepresentation(
			istd::IChangeable& dataModel,
			const sdl::V1_0::imtbase::CServerConnectionParam& sdlRepresentation) const
{
	imtcom::IServerConnectionInterface* serverConnectionParamPtr =
				dynamic_cast<imtcom::IServerConnectionInterface*>(&dataModel);
	if (serverConnectionParamPtr == nullptr){
		return false;
	}

	if (sdlRepresentation.host){
		QString host = *sdlRepresentation.host;
		serverConnectionParamPtr->SetHost(host);
	}

	const imtcom::IServerConnectionInterface::ProtocolTypes supportedProtocols = serverConnectionParamPtr->GetSupportedProtocols();

	if (sdlRepresentation.httpPort && supportedProtocols.contains(imtcom::IServerConnectionInterface::PT_HTTP)){
		int httpPort = *sdlRepresentation.httpPort;
		serverConnectionParamPtr->SetPort(imtcom::IServerConnectionInterface::PT_HTTP, httpPort);
	}

	if (sdlRepresentation.wsPort && supportedProtocols.contains(imtcom::IServerConnectionInterface::PT_WEBSOCKET)){
		int wsPort = *sdlRepresentation.wsPort;
		serverConnectionParamPtr->SetPort(imtcom::IServerConnectionInterface::PT_WEBSOCKET, wsPort);
	}

	if (sdlRepresentation.isSecure){
		serverConnectionParamPtr->SetConnectionFlags(imtcom::IServerConnectionInterface::WithSecureMode(
					serverConnectionParamPtr->GetConnectionFlags(),
					*sdlRepresentation.isSecure));
	}

	return true;
}


bool CServerConnectionParamRepresentationControllerComp::CheckSdlRepresentation(
			const sdl::V1_0::imtbase::CServerConnectionParam& sdlRepresentation,
			const istd::IChangeable& dataModel,
			QString& errorMessage,
			const iprm::IParamsSet* paramsPtr) const
{
	const imtcom::IServerConnectionInterface* serverConnectionParamPtr = dynamic_cast<const imtcom::IServerConnectionInterface*>(&dataModel);
	if (serverConnectionParamPtr == nullptr){
		errorMessage = TranslateMessage(QT_TRANSLATE_NOOP("SettingsValidation", "The parameter cannot be changed"), paramsPtr);

		return false;
	}

	const imtcom::IServerConnectionInterface::ProtocolTypes supportedProtocols = serverConnectionParamPtr->GetSupportedProtocols();

	// Only a changed port is checked, so a page with an unset port can be saved again
	const auto isPortRefused = [serverConnectionParamPtr, &supportedProtocols](imtcom::IServerConnectionInterface::ProtocolType protocol, const istd::TNullableValue<int>& port){
		return port && supportedProtocols.contains(protocol) &&
					(*port != serverConnectionParamPtr->GetPort(protocol)) &&
					((*port < 1) || (*port > 65535));
	};

	if (isPortRefused(imtcom::IServerConnectionInterface::PT_HTTP, sdlRepresentation.httpPort)){
		errorMessage = TranslateMessage(QT_TRANSLATE_NOOP("SettingsValidation", "The HTTP port %1 is out of the allowed limits 1...65535"), paramsPtr).arg(*sdlRepresentation.httpPort);

		return false;
	}

	if (isPortRefused(imtcom::IServerConnectionInterface::PT_WEBSOCKET, sdlRepresentation.wsPort)){
		errorMessage = TranslateMessage(QT_TRANSLATE_NOOP("SettingsValidation", "The WebSocket port %1 is out of the allowed limits 1...65535"), paramsPtr).arg(*sdlRepresentation.wsPort);

		return false;
	}

	return true;
}


const iqt::ITranslationManager* CServerConnectionParamRepresentationControllerComp::GetTranslationManager() const
{
	return m_translationManagerCompPtr.GetPtr();
}


} // namespace imtserverapp


