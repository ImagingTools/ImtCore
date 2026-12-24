// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QByteArray>
#include <QtCore/QJsonObject>
#include <QtCore/QJsonValue>
#include <QtCore/QMap>
#include <QtCore/QString>
#include <QtCore/QStringList>


namespace imtsettings
{


/**
	Calls of SettingsModel.js with a schema: loading, checking and saving the values of the settings and their
	representation for the GUI of the settings (see SettingsModel.js for the schema and the settings file).

	Every call runs in a new script engine of the calling thread: the class can be used from any thread, the
	engine is never shared. The calls are rare (start, a change of the settings), a new engine costs milliseconds.
*/
class CSettingsScript
{
public:
	/// Name of the files in the settings resources
	static const QString s_modelFileName;
	static const QString s_schemaFileName;

	enum ValuesSource
	{
		/// The settings file was read
		VS_FILE,
		/// There was no settings file: the values were taken from the legacy settings file
		VS_LEGACY,
		/// Neither file was there: the defaults of the schema
		VS_DEFAULTS
	};

	/**
		\param modelScript	SettingsModel.js
		\param schema		schema.json
	*/
	bool SetScripts(const QString& modelScript, const QByteArray& schema, QString& errorMessage);
	bool IsValid() const;

	/// Relative paths of the schema: the settings file, the legacy settings file and the files of the secret store
	QString GetFilePath() const;
	QString GetLegacyFilePath() const;
	QString GetSecretStoreFilePath() const;
	QString GetMasterKeyFilePath() const;

	/**
		Locations the paths of the settings (type path) are resolved by; every later call gives them to SettingsModel.js.
		\param dataLocation		Absolute settings location of the application: the paths in it are kept relative to it.
		\param legacyFilePath	Absolute legacy settings file: its relative paths are relative to its folder.
	*/
	void SetLocations(const QString& dataLocation, const QString& legacyFilePath);

	/**
		Values of the settings file, else of the legacy settings file, else the defaults. A parameter with a legacy path
		missing in the settings file (e.g. new in this version of the schema) is taken from the legacy settings if
		they are given.
		\param warnings				Values refused and replaced by their defaults.
		\param legacyMissingPtr		Parameters missing in the settings file to take from the legacy settings: call again
									with them.
		\param legacyAddedPtr		Parameters missing in the settings file, taken from the legacy settings (or their
									defaults): the settings file is to be written.
		\param defaultsReplacedPtr	Parameters whose value was a former default (replacesDefaults of the schema), now
									the current default: the settings file is to be written.
	*/
	bool LoadValues(
				const QByteArray& fileContent,
				const QByteArray& legacyContent,
				QJsonObject& values,
				ValuesSource& source,
				QStringList& warnings,
				QString& errorMessage,
				QStringList* legacyMissingPtr = nullptr,
				QStringList* legacyAddedPtr = nullptr,
				QStringList* defaultsReplacedPtr = nullptr) const;
	bool SerializeValues(const QJsonObject& values, QByteArray& fileContent, QString& errorMessage) const;
	bool SetValue(QJsonObject& values, const QByteArray& path, const QJsonValue& value, QString& errorMessage) const;
	bool GetParameterInfo(const QByteArray& path, QJsonObject& info, QString& errorMessage) const;

	/// Representation of the GUI of the settings: the JSON of the representation controllers of ImtCore (ParamsSet)
	bool GetRepresentation(const QJsonObject& values, QJsonObject& representation, QString& errorMessage) const;

	/**
		Values and secrets given by the representation; parameters missing in it keep their values.
		\param secrets			Secrets to put into the secret store, by their names; a secret left empty is not changed.
		\param restartPathsPtr	If set, the paths of the changed parameters the application takes only when it is
								started again ("restart" in the schema).
		\param isRestartKnownPtr	If set, false when the model of the settings does not tell them (a model older than
								this): then every change may need a restart.
	*/
	bool ApplyRepresentation(
				const QJsonObject& representation,
				QJsonObject& values,
				QMap<QByteArray, QByteArray>& secrets,
				QString& errorMessage,
				QStringList* restartPathsPtr = nullptr,
				bool* isRestartKnownPtr = nullptr) const;

	/// The representation of the schema put into another one (e.g. of a configurator), see SettingsModel.js
	bool MergeRepresentation(const QJsonObject& values, const QJsonObject& base, QJsonObject& merged, QString& errorMessage) const;

	/// The representation without the parameters of the schema
	bool RemoveRepresentation(const QJsonObject& representation, QJsonObject& rest, QString& errorMessage) const;

private:
	bool Invoke(const QString& functionName, const QJsonObject& arguments, QJsonValue& result, QString& errorMessage) const;

private:
	QString m_modelScript;
	QByteArray m_schema;
	QJsonObject m_schemaObject;
	QString m_dataLocation;
	QString m_legacyFolder;
};


} // namespace imtsettings


