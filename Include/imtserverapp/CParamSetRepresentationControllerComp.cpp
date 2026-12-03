// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtserverapp/CParamSetRepresentationControllerComp.h>
#include <GeneratedFiles/imtbasesdl/SDL/1.0/CPP/ImtBaseTypes.h>


namespace imtserverapp
{


QByteArray CParamSetRepresentationControllerComp::GetTypeId() const
{
	return m_representationController.GetTypeId();
}


bool CParamSetRepresentationControllerComp::IsModelSupported(const istd::IChangeable& dataModel) const
{
	return m_representationController.IsModelSupported(dataModel);
}


bool CParamSetRepresentationControllerComp::GetSdlRepresentationFromDataModel(
			sdl::V1_0::imtbase::CParamsSet& sdlRepresentation,
			const istd::IChangeable& dataModel,
			const iprm::IParamsSet* paramsPtr) const
{
	return m_representationController.GetSdlRepresentationFromDataModel(sdlRepresentation, dataModel, paramsPtr);
}


bool CParamSetRepresentationControllerComp::GetDataModelFromSdlRepresentation(
			istd::IChangeable& dataModel,
			const sdl::V1_0::imtbase::CParamsSet& sdlRepresentation) const
{
	return m_representationController.GetDataModelFromSdlRepresentation(dataModel, sdlRepresentation);
}


void CParamSetRepresentationControllerComp::OnComponentCreated()
{
	BaseClass::OnComponentCreated();

	RegisterSubControllers(m_paramRepresentationControllersCompPtr);

	if (m_customParamRepresentationControllerCompPtr.IsValid()){
		m_representationController.RegisterSubController(*m_customParamRepresentationControllerCompPtr);
	}

	if (m_translationManagerCompPtr.IsValid()){
		m_representationController.SetTranslationManager(m_translationManagerCompPtr.GetPtr());
	}

	const int paramPathCount = m_paramPathsAttrPtr.GetCount();
	if (paramPathCount != m_paramPathControllersCompPtr.GetCount()){
		SendErrorMessage(0, QString("ParamPaths has %1 entries, ParamPathControllers %2").arg(paramPathCount).arg(m_paramPathControllersCompPtr.GetCount()));
	}

	for (int index = 0; index < qMin(paramPathCount, m_paramPathControllersCompPtr.GetCount()); ++index){
		const IJsonRepresentationController* controllerPtr = m_paramPathControllersCompPtr[index];
		if (controllerPtr != nullptr){
			m_representationController.RegisterParamController(m_paramPathsAttrPtr[index], *controllerPtr);
		}
	}
}


void CParamSetRepresentationControllerComp::RegisterSubControllers(const icomp::TMultiReferenceMember<IJsonRepresentationController>& controllers)
{
	if (!controllers.IsValid()){
		return;
	}

	for (int index = 0; index < controllers.GetCount(); ++index){
		const IJsonRepresentationController* representationControllerPtr = controllers[index];
		if (representationControllerPtr != nullptr){
			m_representationController.RegisterSubController(*representationControllerPtr);
		}
	}
}


} // namespace imtserverapp