// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtintegration/CExternalServiceDescriptionComp.h>


namespace imtintegration
{


// reimplemented (imtintegration::IExternalServiceDescription)

IExternalServiceDescription::Description CExternalServiceDescriptionComp::GetDescription() const
{
	Description retVal;
	retVal.id = *m_serviceIdAttrPtr;
	retVal.name = *m_nameAttrPtr;
	retVal.description = m_descriptionAttrPtr.IsValid() ? QString(*m_descriptionAttrPtr) : QString();
	retVal.categoryId = *m_categoryIdAttrPtr;
	retVal.website = m_websiteAttrPtr.IsValid() ? *m_websiteAttrPtr : QString();
	for (int i = 0; i < m_workModesAttrPtr.GetCount(); ++i){
		retVal.workModes.append(m_workModesAttrPtr[i]);
	}

	retVal.isEnabledByDefault = *m_isEnabledByDefaultAttrPtr;
	retVal.presetId = m_presetIdAttrPtr.IsValid() ? *m_presetIdAttrPtr : QByteArray();
	retVal.endpoint = m_endpointAttrPtr.IsValid() ? *m_endpointAttrPtr : QString();
	retVal.isEndpointEditable = *m_isEndpointEditableAttrPtr;
	retVal.checkEndpoint = m_checkEndpointAttrPtr.IsValid() ? *m_checkEndpointAttrPtr : QString();
	retVal.authHeaderName = m_authHeaderNameAttrPtr.IsValid() ? *m_authHeaderNameAttrPtr : QByteArray();
	retVal.authValuePrefix = m_authValuePrefixAttrPtr.IsValid() ? *m_authValuePrefixAttrPtr : QByteArray();
	retVal.credentialHint = m_credentialHintAttrPtr.IsValid() ? QString(*m_credentialHintAttrPtr) : QString();

	return retVal;
}


} // namespace imtintegration


