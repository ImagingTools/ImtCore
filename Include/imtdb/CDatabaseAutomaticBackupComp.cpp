// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtdb/CDatabaseAutomaticBackupComp.h>


// Qt includes
#include <QtCore/QCoreApplication>
#include <QtCore/QProcess>
#include <QtCore/QDateTime>
#include <QtCore/QFile>
#include <QtCore/QDebug>
#include <QtConcurrent/QtConcurrent>

// ACF includes
#include <iprm/TParamsPtr.h>

// ImtCore includes
#include <imtbase/imtbase.h>
#include <imtbase/CApplicationThreadCalls.h>


namespace imtdb
{


CDatabaseAutomaticBackupComp::CDatabaseAutomaticBackupComp()
	:m_databaseLoginObserver(*this)
{
}


// reimplemented (icomp::CComponentBase)

void CDatabaseAutomaticBackupComp::OnComponentCreated()
{
	BaseClass::OnComponentCreated();

#ifndef AUTOMATIC_DB_BACKUPS
	qDebug() << "Automatic database backups are disabled. Use ImtCore's CMake option 'AUTOMATIC_DB_BACKUPS' to enable them.";
	
	return;
#endif

	if (!m_backupSettingsCompPtr.IsValid()){
		return;
	}

	imtbase::CApplicationThreadCalls::Post(this, [this](){ StartInApplicationThread(); });
}


void CDatabaseAutomaticBackupComp::OnComponentDestroyed()
{
	m_databaseLoginObserver.UnregisterAllObjects();
	m_isStartBackupPending = false;

	imtbase::CApplicationThreadCalls::Cancel(this);

	if (m_timerPtr){
		m_timerPtr->stop();
	}

	if (m_backupWatcherPtr){
		m_backupWatcherPtr->disconnect();

		if (m_backupWatcherPtr->isStarted()){
			m_backupWatcherPtr->cancel();
			m_backupWatcherPtr->waitForFinished();
		}
	}

	m_timerPtr.reset();
	m_backupWatcherPtr.reset();

	BaseClass::OnComponentDestroyed();
}


// private methods

void CDatabaseAutomaticBackupComp::StartInApplicationThread()
{
	// In the thread that runs the event loop of the application. Not compared with QCoreApplication::thread(): the thread
	// objects of Qt may differ there (in the Puma servers QThread::currentThread() is not QCoreApplication::thread()
	// and QThread::isMainThread() is false)
	Q_ASSERT(QCoreApplication::instance() != nullptr);

	m_timerPtr = std::make_unique<QTimer>();
	m_backupWatcherPtr = std::make_unique<QFutureWatcher<bool>>();

	// The component itself lives in the creation thread, so the timer and the watcher are the receivers
	connect(m_backupWatcherPtr.get(), &QFutureWatcher<bool>::finished, m_backupWatcherPtr.get(), [this](){ OnBackupFinished(); });
	connect(m_timerPtr.get(), &QTimer::timeout, m_timerPtr.get(), [this](){ OnTimeout(); });

	m_timerPtr->setInterval(*m_checkIntervalAttrPtr);

	iprm::TParamsPtr<imtapp::ISchedulerParams> schedulerParamPtr(m_backupSettingsCompPtr.GetPtr(), QByteArrayLiteral("SchedulerParams"));
	if (!*m_backupOnStartAttrPtr || !schedulerParamPtr.IsValid() || schedulerParamPtr->GetInterval() <= 0){
		m_timerPtr->start();
	}
	else{
		// The timer is started when the backup on start has finished (OnBackupFinished)
		m_isStartBackupPending = true;

		if (m_databaseLoginSettingsCompPtr.IsValid()){
			m_databaseLoginObserver.RegisterObject(m_databaseLoginSettingsCompPtr.GetPtr(), &CDatabaseAutomaticBackupComp::OnDatabaseLoginChanged);
		}

		StartBackupOnStart();
	}
}


void CDatabaseAutomaticBackupComp::StartBackupOnStart()
{
	if (!m_isStartBackupPending || !m_backupWatcherPtr || !IsDatabaseSetUp()){
		return;
	}

	m_isStartBackupPending = false;

	StartBackup(*m_backupWatcherPtr, this);
}


bool CDatabaseAutomaticBackupComp::IsDatabaseSetUp() const
{
	return m_databaseLoginSettingsCompPtr.IsValid() && !m_databaseLoginSettingsCompPtr->GetDatabaseName().isEmpty();
}


void CDatabaseAutomaticBackupComp::OnDatabaseLoginChanged(
			const istd::IChangeable::ChangeSet& /*changeSet*/,
			const imtdb::IDatabaseLoginSettings* /*loginSettingsPtr*/)
{
	// In the thread that sets the database up
	if (m_isStartBackupPending){
		imtbase::CApplicationThreadCalls::Post(this, [this](){ StartBackupOnStart(); });
	}
}


void CDatabaseAutomaticBackupComp::StartBackup(QFutureWatcher<bool>& watcher, CDatabaseAutomaticBackupComp* componentPtr)
{
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
	watcher.setFuture(QtConcurrent::run(componentPtr, &CDatabaseAutomaticBackupComp::Backup));
#else
	watcher.setFuture(QtConcurrent::run(&CDatabaseAutomaticBackupComp::Backup, componentPtr));
#endif
}


bool CDatabaseAutomaticBackupComp::Backup()
{
	if (!m_databaseLoginSettingsCompPtr.IsValid()){
		Q_ASSERT_X(false, "Attribute 'DatabaseLoginSettings' was not set", "CDatabaseAutomaticBackupComp");

		return false;
	}

	if (!m_backupSettingsCompPtr.IsValid()){
		Q_ASSERT_X(false, "Attribute 'BackupSettings' was not set", "CDatabaseAutomaticBackupComp");

		return false;
	}

	// Read at each backup: the settings may not be set up at the first call
	const QString host		= m_databaseLoginSettingsCompPtr->GetHost();
	const QString dbName	= m_databaseLoginSettingsCompPtr->GetDatabaseName();
	const QString password	= m_databaseLoginSettingsCompPtr->GetPassword();
	const QString userName	= m_databaseLoginSettingsCompPtr->GetUserName();
	const int port			= m_databaseLoginSettingsCompPtr->GetPort();

	iprm::TParamsPtr<ifile::IFileNameParam> fileNameParamPtr(m_backupSettingsCompPtr.GetPtr(), QByteArrayLiteral("BackupFolder"), false);

	const QString backupFolderPath = fileNameParamPtr.IsValid() ? fileNameParamPtr->GetPath() : QStringLiteral(".");
	QDir folder(backupFolderPath);

	if (!folder.exists() && !folder.mkpath(backupFolderPath)){
		SendErrorMessage(0, QStringLiteral("Failed to create backup folder: '%1'").arg(backupFolderPath), QStringLiteral("CDatabaseAutomaticBackupComp"));

		return false;
	}

	static const QString fmt = QStringLiteral("yyyyMMddhhmmss");
	const QString fileName = dbName + '_' + QDateTime::currentDateTime().toString(fmt) + QStringLiteral(".backup");
	const QString filePath = folder.filePath(fileName);

	// Use pg_dump with compression to reduce backup size
	QString pgDumpCommand = QStringLiteral(R"(pg_dump -h %1 -U %2 -p %3 -Fc -f "%4" "%5")")
								.arg(host, userName, QString::number(port), filePath, dbName);

	QProcess process;
	process.setProcessEnvironment(QProcessEnvironment::systemEnvironment());
	process.setEnvironment({ QStringLiteral("PGPASSWORD=") + password });

#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
	process.start(pgDumpCommand);
#else
	process.startCommand(pgDumpCommand);
#endif

	if (!process.waitForFinished(-1)){
		SendErrorMessage(0, QStringLiteral("Backup process timed out"), QStringLiteral("CDatabaseAutomaticBackupComp"));
		RemoveIncompleteBackup(filePath);

		return false;
	}

	if (process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0){
		SendErrorMessage(0, QStringLiteral("Backup failed: '%1'").arg(process.readAllStandardError()), QStringLiteral("CDatabaseAutomaticBackupComp"));
		RemoveIncompleteBackup(filePath);

		return false;
	}

	SendInfoMessage(0, QStringLiteral("Backup successful: '%1'").arg(filePath), QStringLiteral("CDatabaseAutomaticBackupComp"));

	m_lastBackupDateTime = QDateTime::currentDateTime();

	CleanupOldBackups(backupFolderPath);

	return true;
}


void CDatabaseAutomaticBackupComp::RemoveIncompleteBackup(const QString& filePath)
{
	if (QFile::exists(filePath) && !QFile::remove(filePath)){
		SendErrorMessage(0, QStringLiteral("Failed to remove the file of the failed backup: '%1'").arg(filePath), QStringLiteral("CDatabaseAutomaticBackupComp"));
	}
}


void CDatabaseAutomaticBackupComp::CleanupOldBackups(const QString& backupFolderPath)
{
	// Maximum number of backups to keep
	if (*m_maxBackupCountAttrPtr < 0){
		return;
	}

	QStringList backupFiles = GetPrevBackupsList(backupFolderPath);

	QDir folder(backupFolderPath);
	while (backupFiles.size() > *m_maxBackupCountAttrPtr){
		const QString oldestBackup = backupFiles.takeFirst();
		if (!folder.remove(oldestBackup)){
			SendErrorMessage(0, QStringLiteral("Failed to remove old backup: '%1'").arg(oldestBackup), QStringLiteral("CDatabaseAutomaticBackupComp"));
		}
		else{
			SendInfoMessage(0, QStringLiteral("Deleted old backup: '%1'").arg(oldestBackup), QStringLiteral("CDatabaseAutomaticBackupComp"));
		}
	}
}


QStringList CDatabaseAutomaticBackupComp::GetPrevBackupsList(const QString& backupFolderPath, const QDir::SortFlags& sortFlags)
{
	QDir folder(backupFolderPath);
	if (!m_databaseLoginSettingsCompPtr.IsValid() && !folder.exists()){
		return QStringList();
	}

	const QString dbName = m_databaseLoginSettingsCompPtr->GetDatabaseName();
	const QStringList filters({ dbName + QStringLiteral("_*.backup") });

	folder.setSorting(sortFlags);
	folder.setFilter(QDir::Files);

	return folder.entryList(filters);
}


// private slots

void CDatabaseAutomaticBackupComp::OnBackupFinished()
{
	if (!m_backupWatcherPtr || !m_timerPtr){
		return;
	}

	bool backupSuccess = m_backupWatcherPtr->result();
	if(backupSuccess){
		SendInfoMessage(0, QStringLiteral("Database backup completed successfully"), QStringLiteral("CDatabaseAutomaticBackupComp"));
	}
	else{
		SendWarningMessage(0, QStringLiteral("Database backup failed"), QStringLiteral("CDatabaseAutomaticBackupComp"));
	}

	if (!m_timerPtr->isActive()){
		m_timerPtr->start();
	}
}


void CDatabaseAutomaticBackupComp::OnTimeout()
{
	if (!m_backupSettingsCompPtr.IsValid()){
		Q_ASSERT_X(false, "Attribute 'BackupSettings' was not set", "CDatabaseAutomaticBackupComp");

		return;
	}

	if (!m_backupWatcherPtr || !m_timerPtr){
		return;
	}

	if(m_backupWatcherPtr->isRunning()){
		return;
	}

	// Nothing to back up before the database is set up
	if (!IsDatabaseSetUp()){
		return;
	}

	iprm::TParamsPtr<imtapp::ISchedulerParams> schedulerParamPtr(m_backupSettingsCompPtr.GetPtr(), QByteArrayLiteral("SchedulerParams"));
	if (!schedulerParamPtr.IsValid()){
		SendErrorMessage(0, QStringLiteral("Scheduler parameters are invalid"), QStringLiteral("CDatabaseAutomaticBackupComp"));

		return;
	}

	const int interval = schedulerParamPtr->GetInterval();
	if (interval <= 0){
		return;
	}

	const QDateTime currentDateTime = QDateTime::currentDateTime();
	QDateTime startTime = schedulerParamPtr->GetStartTime();
	if(currentDateTime.daysTo(startTime) <= 0){
		startTime.setDate(currentDateTime.date());
	}

	if (!startTime.isValid()){
		SendErrorMessage(0, QStringLiteral("Invalid start time"), QStringLiteral("CDatabaseAutomaticBackupComp"));

		return;
	}

	if (currentDateTime < startTime){
		return;
	}

	/** Prevent reduntant backups right after startup if any backups within the given time constraint already exist.
		Check latest backup modification time if such backup exists and set it as last backup time.
		Ensure continued backup creation in case of manual backup directory cleanup.
	*/
	iprm::TParamsPtr<ifile::IFileNameParam> fileNameParamPtr(m_backupSettingsCompPtr.GetPtr(), QByteArrayLiteral("BackupFolder"), false);
	const QString backupFolderPath = fileNameParamPtr.IsValid() ? fileNameParamPtr->GetPath() : QStringLiteral(".");

	QStringList backupFiles = GetPrevBackupsList(backupFolderPath, QDir::Time);
	if(backupFiles.isEmpty()){
		m_lastBackupDateTime = QDateTime();
	}
	else{
		const QString latestBackupName = backupFiles.takeFirst();
		const QFile latestBackup(backupFolderPath + '/' + latestBackupName);
		if(latestBackup.exists()){\
			const qint64 latestBackupTimeSecs = latestBackup.fileTime(QFileDevice::FileModificationTime).toSecsSinceEpoch();
			const QDateTime latestBackupTime = QDateTime::fromSecsSinceEpoch(latestBackupTimeSecs);
			if(latestBackupTime.isValid()){
				m_lastBackupDateTime = latestBackupTime;
			}
		}
	}

	const bool validLastBackupDate = m_lastBackupDateTime.isValid();
	bool shouldBackup = !validLastBackupDate;
	if (validLastBackupDate){
		const int secs = imtbase::narrow_cast<int>(m_lastBackupDateTime.secsTo(currentDateTime));
		shouldBackup = bool(secs >= interval);
	}

	if (shouldBackup){
		SendInfoMessage(0, QStringLiteral("Starting database backup..."), QStringLiteral("CDatabaseAutomaticBackupComp"));

		m_timerPtr->stop();

		StartBackup(*m_backupWatcherPtr, this);
	}
}


} // namespace imtdb

