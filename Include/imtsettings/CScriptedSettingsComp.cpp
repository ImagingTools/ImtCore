// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtsettings/CScriptedSettingsComp.h>


// Qt includes
#include <QtCore/QCoreApplication>
#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QSaveFile>
#include <QtCore/QThread>

// ACF includes
#include <istd/CChangeNotifier.h>

// ImtCore includes
#include <imtsettings/CSettingsResources.h>


namespace imtsettings
{


namespace
{


const QString s_messageSource = QStringLiteral("ScriptedSettings");

// The settings file is JSON of some kilobytes
const qint64 s_maxSettingsFileSize = 4 * 1024 * 1024;

// Writing the settings file is tried again for one second
const int s_writeAttempts = 20;
const unsigned long s_writeRetryDelay = 50;


bool ReadSmallFile(const QString& filePath, QByteArray& content, QString& errorMessage)
{
	content.clear();

	QFile file(filePath);
	if (!file.exists()){
		return true;
	}

	if (!file.open(QIODevice::ReadOnly)){
		errorMessage = QStringLiteral("Unable to read '%1': %2").arg(filePath, file.errorString());

		return false;
	}

	content = file.read(s_maxSettingsFileSize + 1);
	if (content.size() > s_maxSettingsFileSize){
		errorMessage = QStringLiteral("'%1' is too large").arg(filePath);
		content.clear();

		return false;
	}

	return true;
}


} // namespace


// reimplemented (imtsettings::IScriptedSettings)

QJsonValue CScriptedSettingsComp::GetValue(const QByteArray& path) const
{
	QMutexLocker locker(&m_mutex);

	if (!EnsureLoaded()){
		return QJsonValue(QJsonValue::Undefined);
	}

	return GetValueAt(m_values, path);
}


bool CScriptedSettingsComp::SetValue(const QByteArray& path, const QJsonValue& value, QString* errorMessagePtr)
{
	QString errorMessage;

	{
		QMutexLocker locker(&m_mutex);

		if (!EnsureLoaded()){
			errorMessage = QStringLiteral("the settings described by a schema are not available");
			SendErrorMessage(0, QStringLiteral("Unable to set '%1': %2").arg(QString::fromUtf8(path), errorMessage), s_messageSource);
			if (errorMessagePtr != nullptr){
				*errorMessagePtr = errorMessage;
			}

			return false;
		}

		if (GetValueAt(m_values, path) == value){
			return true;
		}
	}

	// The observers are notified when the notifier ends, after the lock
	istd::CChangeNotifier notifier(this);

	bool retVal = false;
	{
		QMutexLocker locker(&m_mutex);

		QJsonObject values = m_values;
		QByteArray fileContent;
		if (m_script.SetValue(values, path, value, errorMessage)
					&& m_script.SerializeValues(values, fileContent, errorMessage)
					&& WriteSettingsFile(fileContent, errorMessage)){
			m_values = values;
			retVal = true;
		}
	}

	if (!retVal){
		notifier.Abort();

		SendErrorMessage(0, QStringLiteral("Unable to set '%1': %2").arg(QString::fromUtf8(path), errorMessage), s_messageSource);
		if (errorMessagePtr != nullptr){
			*errorMessagePtr = errorMessage;
		}
	}

	return retVal;
}


QJsonObject CScriptedSettingsComp::GetParameterInfo(const QByteArray& path) const
{
	QMutexLocker locker(&m_mutex);

	if (!EnsureLoaded()){
		return QJsonObject();
	}

	const auto foundIter = m_parameterInfos.constFind(path);
	if (foundIter != m_parameterInfos.constEnd()){
		return *foundIter;
	}

	QJsonObject info;
	QString errorMessage;
	if (!m_script.GetParameterInfo(path, info, errorMessage)){
		SendWarningMessage(0, QStringLiteral("No description of '%1' in the schema: %2").arg(QString::fromUtf8(path), errorMessage), s_messageSource);
	}

	m_parameterInfos.insert(path, info);

	return info;
}


// protected methods

// reimplemented (icomp::CComponentBase)

void CScriptedSettingsComp::OnComponentCreated()
{
	BaseClass::OnComponentCreated();

	// Usually there is no QCoreApplication yet: then the settings are read at their first use
	QMutexLocker locker(&m_mutex);

	EnsureLoaded();
}


void CScriptedSettingsComp::OnComponentDestroyed()
{
	m_watcherPtr.reset();

	BaseClass::OnComponentDestroyed();
}


// private methods

bool CScriptedSettingsComp::EnsureLoaded() const
{
	if (m_loadState == LS_NONE && QCoreApplication::instance() != nullptr){
		const_cast<CScriptedSettingsComp*>(this)->Load();
	}

	return m_loadState == LS_LOADED;
}


void CScriptedSettingsComp::Load()
{
	// Once, also when it fails
	m_loadState = LS_FAILED;

	QString errorMessage;
	if (!LoadScripts(errorMessage)){
		SendErrorMessage(0, QStringLiteral("The settings described by a schema are not available, their defaults are used: %1").arg(errorMessage), s_messageSource);

		return;
	}

	QString filePath = m_script.GetFilePath();
	QString legacyFilePath = m_script.GetLegacyFilePath();
	if (m_legacyFilePathAttrPtr.IsValid() && !(*m_legacyFilePathAttrPtr).isEmpty()){
		// The settings file of this application next to its ACF settings file, of the same name
		legacyFilePath = *m_legacyFilePathAttrPtr;
		const QFileInfo legacyFileInfo(legacyFilePath);
		filePath = QDir(legacyFileInfo.path()).filePath(legacyFileInfo.completeBaseName() + QStringLiteral(".json"));
	}

	m_filePath = GetAbsolutePath(filePath);
	if (m_filePath.isEmpty()){
		SendErrorMessage(0, QStringLiteral("The schema of the settings gives no settings file"), s_messageSource);

		return;
	}

	if (!legacyFilePath.isEmpty()){
		m_legacyFilePath = GetAbsolutePath(legacyFilePath);
	}

	m_loadState = LS_LOADED;

	ReadSettingsFile(true);

	if (*m_autoReloadAttrPtr){
		WatchSettingsFile();
	}
}


QString CScriptedSettingsComp::FindArchive() const
{
	const QDir executableDir(QCoreApplication::applicationDirPath());

	if (m_archivePathAttrPtr.IsValid() && !(*m_archivePathAttrPtr).isEmpty()){
		return executableDir.absoluteFilePath(*m_archivePathAttrPtr);
	}

	const QString ownArchivePath = CSettingsResources::GetArchivePath(QCoreApplication::applicationFilePath());
	if (QFileInfo(ownArchivePath).isFile()){
		return ownArchivePath;
	}

	if (!*m_findArchiveInFolderAttrPtr){
		return ownArchivePath;
	}

	// A configurator has no settings resources of its own: those of its application
	const QStringList archives = executableDir.entryList(QStringList() << QStringLiteral("*.settingsResources.zip"), QDir::Files, QDir::Name);
	for (const QString& archive : archives){
		const QString archivePath = executableDir.absoluteFilePath(archive);
		QByteArray schema;
		QString errorMessage;
		if (CSettingsResources::ReadArchiveFile(archivePath, CSettingsScript::s_schemaFileName, schema, errorMessage) == CSettingsResources::RR_FOUND){
			return archivePath;
		}
	}

	return ownArchivePath;
}


bool CScriptedSettingsComp::LoadScripts(QString& errorMessage)
{
	const QString archivePath = FindArchive();

	QByteArray modelScript;
	CSettingsResources::ReadResult result = CSettingsResources::ReadArchiveFile(archivePath, CSettingsScript::s_modelFileName, modelScript, errorMessage);
	if (result == CSettingsResources::RR_NOT_FOUND){
		errorMessage = QStringLiteral("there is no %1 in '%2'").arg(CSettingsScript::s_modelFileName, QDir::toNativeSeparators(archivePath));
	}

	if (result != CSettingsResources::RR_FOUND){
		return false;
	}

	QByteArray schema;
	result = CSettingsResources::ReadArchiveFile(archivePath, CSettingsScript::s_schemaFileName, schema, errorMessage);
	if (result == CSettingsResources::RR_NOT_FOUND){
		errorMessage = QStringLiteral("there is no %1 in '%2'").arg(CSettingsScript::s_schemaFileName, QDir::toNativeSeparators(archivePath));
	}

	if (result != CSettingsResources::RR_FOUND){
		return false;
	}

	QMutexLocker locker(&m_mutex);

	return m_script.SetScripts(QString::fromUtf8(modelScript), schema, errorMessage);
}


QString CScriptedSettingsComp::GetAbsolutePath(const QString& relativePath) const
{
	if (relativePath.isEmpty()){
		return QString();
	}

	if (QDir::isAbsolutePath(relativePath) || !m_dataLocationCompPtr.IsValid()){
		return QDir::cleanPath(relativePath);
	}

	return QDir::cleanPath(QDir(m_dataLocationCompPtr->GetPath()).absoluteFilePath(relativePath));
}


void CScriptedSettingsComp::ReadSettingsFile(bool isInitial)
{
	QByteArray fileContent;
	QString errorMessage;
	if (!ReadSmallFile(m_filePath, fileContent, errorMessage)){
		SendErrorMessage(0, errorMessage, s_messageSource);

		return;
	}

	if (!isInitial){
		QMutexLocker locker(&m_mutex);

		// Written by this process, or removed: nothing to read
		if (fileContent == m_fileContent || fileContent.isEmpty()){
			return;
		}
	}

	QByteArray legacyContent;
	if (fileContent.isEmpty() && !m_legacyFilePath.isEmpty()){
		if (!ReadSmallFile(m_legacyFilePath, legacyContent, errorMessage)){
			SendWarningMessage(0, errorMessage, s_messageSource);
		}
	}

	QJsonObject values;
	CSettingsScript::ValuesSource source = CSettingsScript::VS_DEFAULTS;
	QStringList warnings;
	{
		QMutexLocker locker(&m_mutex);

		if (!m_script.LoadValues(fileContent, legacyContent, values, source, warnings, errorMessage)){
			SendErrorMessage(0, QStringLiteral("Unable to read the settings file '%1', the settings are not changed: %2")
						.arg(QDir::toNativeSeparators(m_filePath), errorMessage), s_messageSource);

			return;
		}
	}

	for (const QString& warning : warnings){
		SendWarningMessage(0, QStringLiteral("%1: %2").arg(QDir::toNativeSeparators(m_filePath), warning), s_messageSource);
	}

	{
		istd::CChangeNotifier notifier(isInitial ? nullptr : this);

		QMutexLocker locker(&m_mutex);

		m_values = values;
		m_fileContent = fileContent;

		if (source != CSettingsScript::VS_FILE){
			// The settings file is written at once: from now on it holds the settings
			QByteArray newContent;
			if (m_script.SerializeValues(values, newContent, errorMessage) && WriteSettingsFile(newContent, errorMessage)){
				SendInfoMessage(0, (source == CSettingsScript::VS_LEGACY)
							? QStringLiteral("The settings were taken from '%1' into '%2'").arg(QDir::toNativeSeparators(m_legacyFilePath), QDir::toNativeSeparators(m_filePath))
							: QStringLiteral("The settings file '%1' was created with the defaults").arg(QDir::toNativeSeparators(m_filePath)),
							s_messageSource);
			}
			else{
				SendWarningMessage(0, QStringLiteral("Unable to write the settings file '%1': %2").arg(QDir::toNativeSeparators(m_filePath), errorMessage), s_messageSource);
			}
		}
	}

	if (!isInitial){
		SendInfoMessage(0, QStringLiteral("The settings file '%1' was changed and read again").arg(QDir::toNativeSeparators(m_filePath)), s_messageSource);
	}
}


bool CScriptedSettingsComp::WriteSettingsFile(const QByteArray& content, QString& errorMessage)
{
	const QFileInfo fileInfo(m_filePath);
	if (!fileInfo.absoluteDir().exists() && !QDir().mkpath(fileInfo.absolutePath())){
		errorMessage = QStringLiteral("Unable to create the folder '%1'").arg(QDir::toNativeSeparators(fileInfo.absolutePath()));

		return false;
	}

	// Through a temporary file: a failed write never damages the settings file. Another program reading the file
	// (e.g. the service, which reads it when its folder changes) keeps Windows from replacing it: it is written
	// again for a moment.
	QString writeError;
	for (int attempt = 0; attempt < s_writeAttempts; ++attempt){
		if (attempt > 0){
			QThread::msleep(s_writeRetryDelay);
		}

		QSaveFile file(m_filePath);
		if (file.open(QIODevice::WriteOnly) && file.write(content) == content.size() && file.commit()){
			m_fileContent = content;

			return true;
		}

		writeError = file.errorString();
	}

	errorMessage = QStringLiteral("Unable to write '%1': %2").arg(QDir::toNativeSeparators(m_filePath), writeError);

	return false;
}


void CScriptedSettingsComp::WatchSettingsFile()
{
	m_watcherPtr = std::make_unique<QFileSystemWatcher>();

	// The first use may be in another thread: the changes are handled by the event loop of the application
	QThread* applicationThreadPtr = QCoreApplication::instance()->thread();
	if (m_watcherPtr->thread() != applicationThreadPtr){
		m_watcherPtr->moveToThread(applicationThreadPtr);
	}

	// The folder too: the file is replaced when it is written, and it may not exist yet
	const QString folderPath = QFileInfo(m_filePath).absolutePath();
	m_watcherPtr->addPath(folderPath);
	if (QFileInfo(m_filePath).isFile()){
		m_watcherPtr->addPath(m_filePath);
	}

	QFileSystemWatcher* watcherPtr = m_watcherPtr.get();
	auto onChanged = [this, watcherPtr](){
		if (QFileInfo(m_filePath).isFile() && !watcherPtr->files().contains(m_filePath)){
			watcherPtr->addPath(m_filePath);
		}

		ReadSettingsFile(false);
	};

	QObject::connect(watcherPtr, &QFileSystemWatcher::fileChanged, watcherPtr, onChanged);
	QObject::connect(watcherPtr, &QFileSystemWatcher::directoryChanged, watcherPtr, onChanged);
}


QJsonValue CScriptedSettingsComp::GetValueAt(const QJsonObject& values, const QByteArray& path)
{
	const QList<QByteArray> ids = path.split('/');
	QJsonValue current(values);
	for (const QByteArray& id : ids){
		if (!current.isObject()){
			return QJsonValue(QJsonValue::Undefined);
		}

		current = current.toObject().value(QString::fromUtf8(id));
	}

	return current;
}


} // namespace imtsettings


