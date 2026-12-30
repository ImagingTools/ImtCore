// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QMutex>

// ACF includes
#include <ilog/TLoggerCompWrap.h>
#include <iprm/ITextParam.h>

// ImtCore includes
#include <imtauth/IExternalOidcProviderList.h>


namespace imtauth
{


/**
	OpenID Connect providers described by a JSON array in a text setting (one object per provider, see
	CConfiguredOidcProvider). The setting is read at every call; an invalid entry is left out and logged once.
	\ingroup Authorization
*/
class CJsonOidcProviderListComp:
			public ilog::CLoggerComponentBase,
			virtual public IExternalOidcProviderList
{
public:
	typedef ilog::CLoggerComponentBase BaseClass;

	I_BEGIN_COMPONENT(CJsonOidcProviderListComp);
		I_REGISTER_INTERFACE(IExternalOidcProviderList);
		I_ASSIGN(m_configurationParamCompPtr, "ConfigurationParam", "Setting holding the JSON array of the providers", false, "ConfigurationParam");
		I_ASSIGN(m_configurationAttrPtr, "Configuration", "JSON array of the providers, used if the setting is empty", false, "");
	I_END_COMPONENT;

	// reimplemented (imtauth::IExternalOidcProviderList)
	virtual Providers GetProviders() const override;

private:
	QString GetConfigurationText() const;

private:
	I_REF(iprm::ITextParam, m_configurationParamCompPtr);
	I_ATTR(QString, m_configurationAttrPtr);

	mutable QMutex m_mutex;
	mutable QString m_parsedText;
	mutable Providers m_providers;
};


} // namespace imtauth


