// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ACF includes
#include <icomp/CComponentBase.h>

// ImtCore includes
#include <imtintegration/IExternalServiceDescription.h>


namespace imtintegration
{


/**
	One external service of the product, described in the composition.

	\ingroup imtintegration
*/
class CExternalServiceDescriptionComp: public icomp::CComponentBase, virtual public IExternalServiceDescription
{
public:
	typedef icomp::CComponentBase BaseClass;

	I_BEGIN_COMPONENT(CExternalServiceDescriptionComp);
		I_REGISTER_INTERFACE(IExternalServiceDescription);
		I_ASSIGN(m_serviceIdAttrPtr, "ServiceId", "Stable ID of the service", true, "");
		I_ASSIGN(m_nameAttrPtr, "Name", "Name of the service", true, "");
		I_ASSIGN(m_descriptionAttrPtr, "Description", "What the service does for the product", false, "");
		I_ASSIGN(m_categoryIdAttrPtr, "CategoryId", "ID of a category of the catalog", true, "");
		I_ASSIGN(m_websiteAttrPtr, "Website", "Page of the service for the user", false, "");
		I_ASSIGN_MULTI_0(m_workModesAttrPtr, "WorkModes", "Supported modes: manual, local, direct. The first one is the default", true);
		I_ASSIGN(m_isEnabledByDefaultAttrPtr, "EnabledByDefault", "Offer the service before it is configured", true, false);
		I_ASSIGN(m_presetIdAttrPtr, "Preset", "Protocol of a language model, e.g. openai, anthropic, openai-compatible", false, "");
		I_ASSIGN(m_endpointAttrPtr, "Endpoint", "Address of the API; empty for the one of the preset", false, "");
		I_ASSIGN(m_isEndpointEditableAttrPtr, "EndpointEditable", "The organization gives the address", true, false);
		I_ASSIGN(m_checkEndpointAttrPtr, "CheckEndpoint", "Address read by the connection check; empty for the list of models of the preset", false, "");
		I_ASSIGN(m_authHeaderNameAttrPtr, "AuthHeaderName", "Header of the API key for a service without preset", false, "Authorization");
		I_ASSIGN(m_authValuePrefixAttrPtr, "AuthValuePrefix", "Prefix of the API key for a service without preset", false, "Bearer ");
		I_ASSIGN(m_credentialHintAttrPtr, "CredentialHint", "Where the user gets the API key", false, "");
	I_END_COMPONENT;

	// reimplemented (imtintegration::IExternalServiceDescription)
	virtual Description GetDescription() const override;

private:
	I_ATTR(QByteArray, m_serviceIdAttrPtr);
	I_TEXTATTR(m_nameAttrPtr);
	I_TEXTATTR(m_descriptionAttrPtr);
	I_ATTR(QByteArray, m_categoryIdAttrPtr);
	I_ATTR(QString, m_websiteAttrPtr);
	I_MULTIATTR(QByteArray, m_workModesAttrPtr);
	I_ATTR(bool, m_isEnabledByDefaultAttrPtr);
	I_ATTR(QByteArray, m_presetIdAttrPtr);
	I_ATTR(QString, m_endpointAttrPtr);
	I_ATTR(bool, m_isEndpointEditableAttrPtr);
	I_ATTR(QString, m_checkEndpointAttrPtr);
	I_ATTR(QByteArray, m_authHeaderNameAttrPtr);
	I_ATTR(QByteArray, m_authValuePrefixAttrPtr);
	I_TEXTATTR(m_credentialHintAttrPtr);
};


} // namespace imtintegration


