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
#include <imtbase/CCommandLineTools.h>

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

// Reading the settings file is tried again for two seconds after it failed: another program may be writing it
const qint64 s_readRetryPeriod = 2000;
const int s_readRetryDelay = 100;

// A change of the settings file is read when its folder has not changed for a moment, at the latest a second after the
// first change: see WatchSettingsFile
const int s_changeSettleDelay = 200;
const qint64 s_changeMaxDelay = 1000;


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

	bool isLoaded = false;
	{
		QMutexLocker locker(&m_mutex);

		isLoaded = EnsureLoaded();
	}

	// The whole file is written: a change another program made a moment ago (e.g. Agentino), which the watcher has not
	// read yet, would be lost. So the file is read first, without the lock: its changes are notified as those of the
	// watcher. A file that cannot be read is not written over.
	if (!isLoaded || !ReadSettingsFile(false)){
		errorMessage = isLoaded
					? QStringLiteral("the settings file '%1' could not be read").arg(QDir::toNativeSeparators(m_filePath))
					: QStringLiteral("the settings described by a schema are not available");
		SendErrorMessage(0, QStringLiteral("Unable to set '%1': %2").arg(QString::fromUtf8(path), errorMessage), s_messageSource);
		if (errorMessagePtr != nullptr){
			*errorMessagePtr = errorMessage;
		}

		return false;
	}

	{
		QMutexLocker locker(&m_mutex);

		if (GetValueAt(m_values, path) == value){
			return true;
		}
	}

	// The observers are notified when the notifier ends, after the lock
	istd::CChangeNotifier notifier(this);

	bool retVal = false;
	bool isUnchanged = false;
	{
		QMutexLocker locker(&m_mutex);

		QJsonObject values = m_values;
		QByteArray fileContent;
		if (m_script.SetValue(values, path, value, errorMessage)){
			// The same value in another form, e.g. the absolute path of a path kept relative: the file is not touched
			if (values == m_values){
				isUnchanged = true;
				retVal = true;
			}
			else if (m_script.SerializeValues(values, fileContent, errorMessage) && WriteSettingsFile(fileContent, errorMessage)){
				m_values = values;
				retVal = true;
			}
		}
	}

	if (isUnchanged){
		notifier.Abort();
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


QString CScriptedSettingsComp::GetDataLocation() const
{
	// Also before the settings are loaded: the paths of the schema are resolved by the same folder
	if (!m_dataLocationCompPtr.IsValid() || m_dataLocationCompPtr->GetPath().isEmpty()){
		return QString();
	}

	return GetAbsolutePath(QStringLiteral("."));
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
	{
		QMutexLocker locker(&m_mutex);

		m_readRetryTimerPtr.reset();
	}

	m_watcherPtr.reset();

	// After the watcher, which starts it
	m_changeReadTimerPtr.reset();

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
	// A configurator run for a service of its folder: the ACF settings file of the service
	// (relative to the working folder, as CSettingsFilePathComp takes it for the persistence)
	QString applicationLegacyFilePath = GetCommandLineValue(imtbase::CCommandLineTools::s_settingsFileOption);
	if (!applicationLegacyFilePath.isEmpty()){
		applicationLegacyFilePath = QFileInfo(applicationLegacyFilePath).absoluteFilePath();
	}
	else if (m_legacyFilePathAttrPtr.IsValid()){
		applicationLegacyFilePath = *m_legacyFilePathAttrPtr;
	}

	if (!applicationLegacyFilePath.isEmpty()){
		// The settings file of this application next to its ACF settings file, of the same name
		legacyFilePath = applicationLegacyFilePath;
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

	// Paths of the settings in the settings location are kept relative to it; relative paths of the legacy file
	// are relative to its folder
	m_script.SetLocations(GetAbsolutePath(QStringLiteral(".")), m_legacyFilePath);

	m_loadState = LS_LOADED;

	// Before the first read: a settings file that cannot be read yet is read again by the timer of the watcher
	if (*m_autoReloadAttrPtr){
		WatchSettingsFile();
	}

	ReadSettingsFile(true);
}


QString CScriptedSettingsComp::FindArchive(QString& warningMessage) const
{
	const QDir executableDir(QCoreApplication::applicationDirPath());

	// A configurator run for a service of its folder: the settings resources of the service, also if it has none
	const QString servicePath = GetCommandLineValue(imtbase::CCommandLineTools::s_settingsServiceOption);
	if (!servicePath.isEmpty()){
		return CSettingsResources::GetArchivePath(executableDir.absoluteFilePath(servicePath));
	}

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
	const QStringList archives = CSettingsResources::FindArchivesInFolder(executableDir.absolutePath(), CSettingsScript::s_schemaFileName);
	if (archives.isEmpty()){
		return ownArchivePath;
	}

	if (archives.count() > 1){
		QStringList applications;
		for (const QString& archive : archives){
			applications.append(CSettingsResources::GetArchiveApplicationName(archive));
		}

		warningMessage = QStringLiteral("The folder has the settings of several applications (%1): those of %2 are used, %3 <executable> chooses the application")
					.arg(applications.join(QStringLiteral(", ")), applications.first(), imtbase::CCommandLineTools::s_settingsServiceOption);
	}

	return archives.first();
}


bool CScriptedSettingsComp::LoadScripts(QString& errorMessage)
{
	QString warningMessage;
	const QString archivePath = FindArchive(warningMessage);
	if (!warningMessage.isEmpty()){
		SendWarningMessage(0, warningMessage, s_messageSource);
	}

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


QString CScriptedSettingsComp::GetCommandLineValue(const QString& option) const
{
	QString value;
	if (*m_fromCommandLineAttrPtr){
		imtbase::CCommandLineTools::FindOptionValue(imtbase::CCommandLineTools::GetArguments(), option, value);
	}

	return value;
}


bool CScriptedSettingsComp::ReadSettingsFile(bool isInitial)
{
	QByteArray fileContent;
	QString errorMessage;
	if (!ReadSmallFile(m_filePath, fileContent, errorMessage)){
		RetryReadSettingsFile(QStringLiteral("%1, the settings are not changed").arg(errorMessage));

		return false;
	}

	{
		QMutexLocker locker(&m_mutex);

		// Written by this process, or removed: nothing to read. Until a first read succeeded the file is read as
		// at the start (e.g. it could not be read then): its settings are taken from the legacy file if it is empty
		if (!isInitial && !m_isFirstReadPending && (fileContent == m_fileContent || fileContent.isEmpty())){
			m_isReadRetrying = false;

			return true;
		}
	}

	QByteArray legacyContent;
	if (fileContent.isEmpty() && !m_legacyFilePath.isEmpty()){
		// Not the defaults instead: they would be written and the legacy settings lost
		if (!ReadSmallFile(m_legacyFilePath, legacyContent, errorMessage)){
			RetryReadSettingsFile(QStringLiteral("%1, the settings are not taken from it").arg(errorMessage));

			return false;
		}
	}

	QJsonObject values;
	CSettingsScript::ValuesSource source = CSettingsScript::VS_DEFAULTS;
	QStringList warnings;
	QStringList legacyMissing;
	QStringList legacyAdded;
	QStringList defaultsReplaced;
	{
		QMutexLocker locker(&m_mutex);

		// Also the content of a file being written in place by another program: it is read again
		if (!m_script.LoadValues(fileContent, legacyContent, values, source, warnings, errorMessage, &legacyMissing, &legacyAdded, &defaultsReplaced)){
			RetryReadSettingsFile(QStringLiteral("Unable to read the settings file '%1', the settings are not changed: %2")
						.arg(QDir::toNativeSeparators(m_filePath), errorMessage));

			return false;
		}
	}

	// Parameters missing in the settings file (e.g. new in this version of the schema) are taken from the legacy file
	// once; not their defaults instead: they would be written and the legacy settings lost
	if (!legacyMissing.isEmpty() && !m_legacyFilePath.isEmpty() && QFileInfo::exists(m_legacyFilePath)){
		if (!ReadSmallFile(m_legacyFilePath, legacyContent, errorMessage)){
			RetryReadSettingsFile(QStringLiteral("%1, the settings %2 are not taken from it").arg(errorMessage, legacyMissing.join(QStringLiteral(", "))));

			return false;
		}

		QMutexLocker locker(&m_mutex);

		if (!m_script.LoadValues(fileContent, legacyContent, values, source, warnings, errorMessage, nullptr, &legacyAdded, &defaultsReplaced)){
			RetryReadSettingsFile(QStringLiteral("Unable to read the settings file '%1', the settings are not changed: %2")
						.arg(QDir::toNativeSeparators(m_filePath), errorMessage));

			return false;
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
		m_isFirstReadPending = false;
		m_isReadRetrying = false;

		if ((source != CSettingsScript::VS_FILE) || !legacyAdded.isEmpty() || !defaultsReplaced.isEmpty()){
			// The settings file is written at once: from now on it holds the settings
			QByteArray newContent;
			if (m_script.SerializeValues(values, newContent, errorMessage) && WriteSettingsFile(newContent, errorMessage)){
				QStringList messages;
				if (source == CSettingsScript::VS_FILE){
					if (!legacyAdded.isEmpty()){
						messages.append(QStringLiteral("The settings %1 were taken from '%2' into '%3'")
									.arg(legacyAdded.join(QStringLiteral(", ")), QDir::toNativeSeparators(m_legacyFilePath), QDir::toNativeSeparators(m_filePath)));
					}
				}
				else if (source == CSettingsScript::VS_LEGACY){
					messages.append(QStringLiteral("The settings were taken from '%1' into '%2'").arg(QDir::toNativeSeparators(m_legacyFilePath), QDir::toNativeSeparators(m_filePath)));
				}
				else{
					messages.append(QStringLiteral("The settings file '%1' was created with the defaults").arg(QDir::toNativeSeparators(m_filePath)));
				}

				if (!defaultsReplaced.isEmpty()){
					// Their former defaults were kept as values: they get the defaults of this version
					messages.append(QStringLiteral("The defaults of %1 changed in this version: '%2' has the new defaults")
								.arg(defaultsReplaced.join(QStringLiteral(", ")), QDir::toNativeSeparators(m_filePath)));
				}

				for (const QString& message : messages){
					SendInfoMessage(0, message, s_messageSource);
				}
			}
			else{
				SendWarningMessage(0, QStringLiteral("Unable to write the settings file '%1': %2").arg(QDir::toNativeSeparators(m_filePath), errorMessage), s_messageSource);
			}
		}
	}

	if (!isInitial){
		SendInfoMessage(0, QStringLiteral("The settings file '%1' was changed and read again").arg(QDir::toNativeSeparators(m_filePath)), s_messageSource);
	}

	return true;
}


void CScriptedSettingsComp::RetryReadSettingsFile(const QString& errorMessage)
{
	QTimer* timerPtr = nullptr;
	{
		QMutexLocker locker(&m_mutex);

		// From the first failure: the changes notified meanwhile (several for one write) do not shorten it
		if (m_readRetryTimerPtr != nullptr && !m_isReadRetrying){
			m_isReadRetrying = true;
			m_readRetryDeadline = QDeadlineTimer(s_readRetryPeriod);
		}

		if (m_isReadRetrying && !m_readRetryDeadline.hasExpired()){
			timerPtr = m_readRetryTimerPtr.get();
		}
		else{
			// The next change of the file is read again as long
			m_isReadRetrying = false;
		}
	}

	if (timerPtr != nullptr){
		// Also from another thread (the first read): the timer is started in its own
		QMetaObject::invokeMethod(timerPtr, [timerPtr](){ timerPtr->start(); }, Qt::QueuedConnection);

		return;
	}

	SendErrorMessage(0, errorMessage, s_messageSource);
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

			// The folder may have been created for this file. If it was not watched, another program may have changed
			// the file since. Queued: the caller holds m_mutex, and the observers are not notified under it.
			if (m_watcherPtr != nullptr){
				QMetaObject::invokeMethod(m_watcherPtr.get(), [this](){
					if (WatchPaths()){
						ReadSettingsFile(false);
					}
				}, Qt::QueuedConnection);
			}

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

	// Without the folder (the first start) they are watched once the settings file is written: see WriteSettingsFile
	WatchPaths();

	QFileSystemWatcher* watcherPtr = m_watcherPtr.get();
	auto readFile = [this](){
		WatchPaths();
		ReadSettingsFile(false);
	};

	// Not at each change: Windows does not replace a file while another program has it open, and a program writing
	// the file through a temporary file in its folder (QSaveFile, e.g. Agentino) changes the folder just before.
	// Read at once, the file was open each time the writer tried again, a moment after its next temporary file,
	// so that all its attempts were refused. The file is read when the folder has not changed for a moment.
	m_changeReadTimerPtr = std::make_unique<QTimer>();
	QTimer* changeTimerPtr = m_changeReadTimerPtr.get();
	changeTimerPtr->setSingleShot(true);
	changeTimerPtr->setInterval(s_changeSettleDelay);
	if (changeTimerPtr->thread() != applicationThreadPtr){
		changeTimerPtr->moveToThread(applicationThreadPtr);
	}

	auto onChanged = [this, changeTimerPtr](){
		// In the thread of the application, as the timer
		if (!changeTimerPtr->isActive()){
			m_changeReadDeadline = QDeadlineTimer(s_changeMaxDelay);
			changeTimerPtr->start();
		}
		else if (!m_changeReadDeadline.hasExpired()){
			// A folder changing all the time (e.g. a log in it) does not keep the file from being read
			changeTimerPtr->start();
		}
	};

	QObject::connect(watcherPtr, &QFileSystemWatcher::fileChanged, watcherPtr, onChanged);
	QObject::connect(watcherPtr, &QFileSystemWatcher::directoryChanged, watcherPtr, onChanged);
	QObject::connect(changeTimerPtr, &QTimer::timeout, watcherPtr, readFile);

	// Not a sleep in the handler of the watcher: it runs in the event loop of the application
	auto timerPtr = std::make_unique<QTimer>();
	timerPtr->setSingleShot(true);
	timerPtr->setInterval(s_readRetryDelay);
	if (timerPtr->thread() != applicationThreadPtr){
		timerPtr->moveToThread(applicationThreadPtr);
	}

	QObject::connect(timerPtr.get(), &QTimer::timeout, watcherPtr, readFile);

	QMutexLocker locker(&m_mutex);

	m_readRetryTimerPtr = std::move(timerPtr);
}


bool CScriptedSettingsComp::WatchPaths()
{
	// The folder too: the file is replaced when it is written, and it may not exist yet
	const QString folderPath = QFileInfo(m_filePath).absolutePath();
	const bool isFolderAdded = !m_watcherPtr->directories().contains(folderPath)
				&& QFileInfo(folderPath).isDir()
				&& m_watcherPtr->addPath(folderPath);

	if (!m_watcherPtr->files().contains(m_filePath) && QFileInfo(m_filePath).isFile()){
		m_watcherPtr->addPath(m_filePath);
	}

	return isFolderAdded;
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


