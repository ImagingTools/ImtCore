// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtsettings/CSettingsScript.h>


// Qt includes
#include <QtCore/QCoreApplication>
#include <QtCore/QDir>
#include <QtCore/QFileInfo>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtQml/QJSEngine>


namespace imtsettings
{


const QString CSettingsScript::s_modelFileName = QStringLiteral("settings/SettingsModel.js");
const QString CSettingsScript::s_schemaFileName = QStringLiteral("settings/schema.json");


// public methods

bool CSettingsScript::SetScripts(const QString& modelScript, const QByteArray& schema, QString& errorMessage)
{
	QJsonParseError parseError;
	const QJsonDocument schemaDocument = QJsonDocument::fromJson(schema, &parseError);
	if (parseError.error != QJsonParseError::NoError || !schemaDocument.isObject()){
		errorMessage = QStringLiteral("The schema of the settings is not a JSON object: %1").arg(parseError.errorString());

		return false;
	}

	if (modelScript.isEmpty()){
		errorMessage = QStringLiteral("SettingsModel.js is empty");

		return false;
	}

	m_modelScript = modelScript;
	m_schema = schema;
	m_schemaObject = schemaDocument.object();

	// Fails early on a broken script or an unsupported schema version
	QJsonValue result;
	if (!Invoke(QStringLiteral("describe"), QJsonObject(), result, errorMessage)){
		m_modelScript.clear();
		m_schema.clear();
		m_schemaObject = QJsonObject();

		return false;
	}

	return true;
}


bool CSettingsScript::IsValid() const
{
	return !m_modelScript.isEmpty();
}


QString CSettingsScript::GetFilePath() const
{
	return m_schemaObject.value(QStringLiteral("file")).toString();
}


QString CSettingsScript::GetLegacyFilePath() const
{
	return m_schemaObject.value(QStringLiteral("legacyFile")).toString();
}


QString CSettingsScript::GetSecretStoreFilePath() const
{
	return m_schemaObject.value(QStringLiteral("secretStore")).toObject().value(QStringLiteral("storeFile")).toString();
}


QString CSettingsScript::GetMasterKeyFilePath() const
{
	return m_schemaObject.value(QStringLiteral("secretStore")).toObject().value(QStringLiteral("masterKeyFile")).toString();
}


void CSettingsScript::SetLocations(const QString& dataLocation, const QString& legacyFilePath)
{
	m_dataLocation = dataLocation.isEmpty() ? QString() : QDir::cleanPath(QDir::fromNativeSeparators(dataLocation));
	m_legacyFolder = legacyFilePath.isEmpty() ? QString() : QDir::cleanPath(QFileInfo(QDir::fromNativeSeparators(legacyFilePath)).path());
}


bool CSettingsScript::LoadValues(
			const QByteArray& fileContent,
			const QByteArray& legacyContent,
			QJsonObject& values,
			ValuesSource& source,
			QStringList& warnings,
			QString& errorMessage,
			QStringList* legacyMissingPtr,
			QStringList* legacyAddedPtr,
			QStringList* defaultsReplacedPtr) const
{
	QJsonValue result;
	const QJsonObject arguments{
		{QStringLiteral("fileText"), QString::fromUtf8(fileContent)},
		{QStringLiteral("legacyText"), QString::fromUtf8(legacyContent)}
	};
	if (!Invoke(QStringLiteral("load"), arguments, result, errorMessage)){
		return false;
	}

	const QJsonObject resultObject = result.toObject();
	values = resultObject.value(QStringLiteral("values")).toObject();

	const QString sourceName = resultObject.value(QStringLiteral("source")).toString();
	source = (sourceName == QStringLiteral("file")) ? VS_FILE : (sourceName == QStringLiteral("legacy")) ? VS_LEGACY : VS_DEFAULTS;

	warnings.clear();
	const QJsonArray warningItems = resultObject.value(QStringLiteral("warnings")).toArray();
	for (const QJsonValue& warning : warningItems){
		warnings.append(warning.toString());
	}

	if (legacyMissingPtr != nullptr){
		legacyMissingPtr->clear();
		const QJsonArray missingItems = resultObject.value(QStringLiteral("legacyMissing")).toArray();
		for (const QJsonValue& item : missingItems){
			legacyMissingPtr->append(item.toString());
		}
	}

	if (legacyAddedPtr != nullptr){
		legacyAddedPtr->clear();
		const QJsonArray addedItems = resultObject.value(QStringLiteral("legacyAdded")).toArray();
		for (const QJsonValue& item : addedItems){
			legacyAddedPtr->append(item.toString());
		}
	}

	if (defaultsReplacedPtr != nullptr){
		defaultsReplacedPtr->clear();
		const QJsonArray replacedItems = resultObject.value(QStringLiteral("defaultsReplaced")).toArray();
		for (const QJsonValue& item : replacedItems){
			defaultsReplacedPtr->append(item.toString());
		}
	}

	return true;
}


bool CSettingsScript::SerializeValues(const QJsonObject& values, QByteArray& fileContent, QString& errorMessage) const
{
	QJsonValue result;
	if (!Invoke(QStringLiteral("serialize"), QJsonObject{{QStringLiteral("values"), values}}, result, errorMessage)){
		return false;
	}

	fileContent = result.toString().toUtf8();

	return true;
}


bool CSettingsScript::SetValue(QJsonObject& values, const QByteArray& path, const QJsonValue& value, QString& errorMessage) const
{
	QJsonValue result;
	const QJsonObject arguments{
		{QStringLiteral("values"), values},
		{QStringLiteral("path"), QString::fromUtf8(path)},
		{QStringLiteral("value"), value}
	};
	if (!Invoke(QStringLiteral("setValue"), arguments, result, errorMessage)){
		return false;
	}

	values = result.toObject();

	return true;
}


bool CSettingsScript::GetParameterInfo(const QByteArray& path, QJsonObject& info, QString& errorMessage) const
{
	QJsonValue result;
	if (!Invoke(QStringLiteral("parameterInfo"), QJsonObject{{QStringLiteral("path"), QString::fromUtf8(path)}}, result, errorMessage)){
		return false;
	}

	info = result.toObject();

	return true;
}


bool CSettingsScript::GetRepresentation(const QJsonObject& values, QJsonObject& representation, QString& errorMessage) const
{
	QJsonValue result;
	if (!Invoke(QStringLiteral("toRepresentation"), QJsonObject{{QStringLiteral("values"), values}}, result, errorMessage)){
		return false;
	}

	representation = result.toObject();

	return true;
}


bool CSettingsScript::ApplyRepresentation(
			const QJsonObject& representation,
			QJsonObject& values,
			QMap<QByteArray, QByteArray>& secrets,
			QString& errorMessage,
			QStringList* restartPathsPtr,
			bool* isRestartKnownPtr) const
{
	QJsonValue result;
	const QJsonObject arguments{
		{QStringLiteral("values"), values},
		{QStringLiteral("representation"), representation}
	};
	if (!Invoke(QStringLiteral("applyRepresentation"), arguments, result, errorMessage)){
		return false;
	}

	const QJsonObject resultObject = result.toObject();
	values = resultObject.value(QStringLiteral("values")).toObject();

	const QJsonValue restartValue = resultObject.value(QStringLiteral("restart"));
	if (isRestartKnownPtr != nullptr){
		*isRestartKnownPtr = restartValue.isArray();
	}

	if (restartPathsPtr != nullptr){
		restartPathsPtr->clear();
		const QJsonArray restartPaths = restartValue.toArray();
		for (const QJsonValue& path : restartPaths){
			restartPathsPtr->append(path.toString());
		}
	}

	secrets.clear();
	const QJsonObject secretItems = resultObject.value(QStringLiteral("secrets")).toObject();
	for (auto iterator = secretItems.constBegin(); iterator != secretItems.constEnd(); ++iterator){
		secrets.insert(iterator.key().toUtf8(), iterator.value().toString().toUtf8());
	}

	return true;
}


bool CSettingsScript::MergeRepresentation(const QJsonObject& values, const QJsonObject& base, QJsonObject& merged, QString& errorMessage) const
{
	QJsonValue result;
	const QJsonObject arguments{
		{QStringLiteral("values"), values},
		{QStringLiteral("base"), base}
	};
	if (!Invoke(QStringLiteral("mergeRepresentation"), arguments, result, errorMessage)){
		return false;
	}

	merged = result.toObject();

	return true;
}


bool CSettingsScript::RemoveRepresentation(const QJsonObject& representation, QJsonObject& rest, QString& errorMessage) const
{
	QJsonValue result;
	if (!Invoke(QStringLiteral("removeRepresentation"), QJsonObject{{QStringLiteral("representation"), representation}}, result, errorMessage)){
		return false;
	}

	rest = result.toObject();

	return true;
}


// private methods

bool CSettingsScript::Invoke(const QString& functionName, const QJsonObject& arguments, QJsonValue& result, QString& errorMessage) const
{
	if (m_modelScript.isEmpty()){
		errorMessage = QStringLiteral("SettingsModel.js and the schema of the settings are not loaded");

		return false;
	}

	if (QCoreApplication::instance() == nullptr){
		errorMessage = QStringLiteral("SettingsModel.js cannot be run before the QCoreApplication of the application exists");

		return false;
	}

	QJSEngine engine;
	const QJSValue evaluated = engine.evaluate(m_modelScript, s_modelFileName);
	if (evaluated.isError()){
		errorMessage = QStringLiteral("SettingsModel.js cannot be run: %1 (line %2)")
					.arg(evaluated.toString())
					.arg(evaluated.property(QStringLiteral("lineNumber")).toInt());

		return false;
	}

	const QJSValue invoke = engine.globalObject().property(QStringLiteral("SettingsModel")).property(QStringLiteral("invoke"));
	if (!invoke.isCallable()){
		errorMessage = QStringLiteral("SettingsModel.js has no function SettingsModel.invoke()");

		return false;
	}

	// The locations of the paths for every call
	QJsonObject callArguments = arguments;
	if (!m_dataLocation.isEmpty() && !callArguments.contains(QStringLiteral("dataLocation"))){
		callArguments.insert(QStringLiteral("dataLocation"), m_dataLocation);
	}

	if (!m_legacyFolder.isEmpty() && !callArguments.contains(QStringLiteral("legacyFolder"))){
		callArguments.insert(QStringLiteral("legacyFolder"), m_legacyFolder);
	}

	const QJSValue returned = invoke.call(QJSValueList{
				QJSValue(functionName),
				QJSValue(QString::fromUtf8(m_schema)),
				QJSValue(QString::fromUtf8(QJsonDocument(callArguments).toJson(QJsonDocument::Compact)))});
	if (returned.isError()){
		errorMessage = QStringLiteral("SettingsModel.%1() failed: %2").arg(functionName, returned.toString());

		return false;
	}

	const QJsonDocument returnedDocument = QJsonDocument::fromJson(returned.toString().toUtf8());
	const QJsonObject returnedObject = returnedDocument.object();
	if (!returnedObject.value(QStringLiteral("successful")).toBool()){
		errorMessage = returnedObject.value(QStringLiteral("message")).toString();
		if (errorMessage.isEmpty()){
			errorMessage = QStringLiteral("SettingsModel.%1() failed").arg(functionName);
		}

		return false;
	}

	result = returnedObject.value(QStringLiteral("result"));

	return true;
}


} // namespace imtsettings


