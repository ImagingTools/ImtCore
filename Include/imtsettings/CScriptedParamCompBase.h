// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QJsonObject>
#include <QtCore/QJsonValue>
#include <QtCore/QMutex>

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
	The value lives in the settings file of the schema. A change of the settings is notified as a change of the
	adapter only if the value of its parameter differs from the one notified last: a change of another parameter
	(e.g. of the session lifetime) does not reach the observers of this one (e.g. the database connection). Reading
	the value does not count as a notification: an adapter read between the change and its own notification (e.g. by
	an observer of another adapter) still notifies. The value is first read when the adapter is attached to the
	settings (ACF calls OnUpdate of a new observer).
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

	/**
		Value of a parameter in the group of this adapter (Path is a group), e.g. "Host" for Server/Host; undefined
		if the settings are not available.
	*/
	QJsonValue GetSettingsValueAt(const QByteArray& relativePath) const;

	/**
		Change a parameter in the group of this adapter and save the settings file.
		\return False if the value is refused by the schema or the settings are not available.
	*/
	bool SetSettingsValueAt(const QByteArray& relativePath, const QJsonValue& value, QString* errorMessagePtr = nullptr);

	/**
		Called when the value of the parameter (of the group) changed, before the observers are notified; the value
		is the new one (undefined if the settings are not available). Here a composed adapter takes the values.
	*/
	virtual void OnSettingsValueChanged(const QJsonValue& value);

	/**
		For an adapter that keeps the values (a composed adapter): if the settings were not available when the value
		was read, it is read again and given to OnSettingsValueChanged(), without a notification. ScriptedSettings
		reads its file at the first use once there is a QCoreApplication, without notifying: an adapter created
		before keeps the defaults otherwise. Call it before the values are used. Once the value was read, the
		settings notify its changes.
	*/
	void TakeUnreadSettingsValue() const;

	// reimplemented (imod::IObserver)
	virtual void BeforeUpdate(imod::IModel* modelPtr) override;

	// reimplemented (imod::CSingleModelObserverBase)
	virtual void OnUpdate(const istd::IChangeable::ChangeSet& changeSet) override;

	// reimplemented (icomp::CComponentBase)
	virtual void OnComponentCreated() override;
	virtual void OnComponentDestroyed() override;

private:
	I_REF(IScriptedSettings, m_settingsCompPtr);
	I_ATTR(QByteArray, m_pathAttrPtr);

	// The value the observers know: notified last, or the first one read (TakeUnreadSettingsValue); compared when the
	// settings change
	mutable QMutex m_notifiedValueMutex;
	mutable QJsonValue m_notifiedValue;
	mutable bool m_isNotifiedValueKnown = false;
	// The settings were not available yet, the adapter gives the defaults
	mutable bool m_isFirstValuePending = true;
};


} // namespace imtsettings


