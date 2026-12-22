// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QJsonObject>
#include <QtCore/QJsonValue>

// ACF includes
#include <icomp/CComponentBase.h>
#include <imod/CSingleModelObserverBase.h>

// ImtCore includes
#include <imtsettings/IScriptedSettings.h>


namespace imtsettings
{


/**
	Base of the adapters giving a parameter of the settings described by a schema (IScriptedSettings) with an
	interface of ACF, e.g. iprm::IEnableableParam: the settings and the path of the parameter in the schema.
	The value lives in the settings file of the schema; a change of the settings is notified as a change of
	the adapter.
	\ingroup Settings
*/
class CScriptedParamCompBase:
			public icomp::CComponentBase,
			protected imod::CSingleModelObserverBase
{
public:
	typedef icomp::CComponentBase BaseClass;

	I_BEGIN_BASE_COMPONENT(CScriptedParamCompBase);
		I_ASSIGN(m_settingsCompPtr, "Settings", "Settings described by a schema", true, "Settings");
		I_ASSIGN(m_pathAttrPtr, "Path", "Path of the parameter in the schema, e.g. Sessions/SessionLifetime", true, "");
	I_END_COMPONENT;

protected:
	/**
		Value of the parameter in the settings; undefined if the settings are not available.
	*/
	QJsonValue GetSettingsValue() const;

	/**
		Change the value of the parameter in the settings and save the settings file.
		\return False if the value is refused by the schema or the settings are not available.
	*/
	bool SetSettingsValue(const QJsonValue& value);

	/**
		Description of the parameter in the schema; empty if the settings are not available.
	*/
	QJsonObject GetSettingsParameterInfo() const;

	/**
		Absolute folder of the settings (IScriptedSettings::GetDataLocation()); empty if it is unknown.
	*/
	QString GetSettingsDataLocation() const;

	// reimplemented (imod::CSingleModelObserverBase)
	virtual void OnUpdate(const istd::IChangeable::ChangeSet& changeSet) override;

	// reimplemented (icomp::CComponentBase)
	virtual void OnComponentCreated() override;
	virtual void OnComponentDestroyed() override;

private:
	I_REF(IScriptedSettings, m_settingsCompPtr);
	I_ATTR(QByteArray, m_pathAttrPtr);
};


} // namespace imtsettings


