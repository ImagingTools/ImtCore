// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QByteArray>
#include <QtCore/QJsonObject>
#include <QtCore/QJsonValue>

// ACF includes
#include <istd/IChangeable.h>


namespace imtsettings
{


/**
	Settings of an application described by a schema and read and written by SettingsModel.js, both from the
	settings resources of the application (<binary>.settingsResources.zip).
	A parameter is given by the path of the IDs of its groups and its own ID, e.g. "Sessions/SessionLifetime".
	A change of the values is notified as a change of this object.
	\ingroup Settings
*/
class IScriptedSettings: virtual public istd::IChangeable
{
public:
	/**
		Value of the parameter; undefined if the parameter is unknown or the settings are not available.
	*/
	virtual QJsonValue GetValue(const QByteArray& path) const = 0;

	/**
		Change the value of the parameter and save the settings file.
		\return False if the value is refused by the schema or the file cannot be written; nothing is changed then.
	*/
	virtual bool SetValue(const QByteArray& path, const QJsonValue& value, QString* errorMessagePtr = nullptr) = 0;

	/**
		Description of the parameter in the schema: its type, name, description, default and limits.
		Empty if the parameter is unknown or the settings are not available.
	*/
	virtual QJsonObject GetParameterInfo(const QByteArray& path) const = 0;

	/**
		Absolute folder of the settings (e.g. the company data folder): a relative value of a parameter of the type
		path is relative to it. Empty if it is unknown.
	*/
	virtual QString GetDataLocation() const = 0;
};


} // namespace imtsettings


