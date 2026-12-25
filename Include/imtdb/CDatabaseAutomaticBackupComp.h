// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// STL includes
#include <atomic>
#include <memory>

// Qt includes
#include <QtCore/QDir>
#include <QtCore/QTimer>
#include <QtCore/QFutureWatcher>

// ACF includes
#include <icomp/CComponentBase.h>
#include <ifile/IFileNameParam.h>
#include <ilog/TLoggerCompWrap.h>
#include <ifile/IFilePersistence.h>
#include <ifile/IRelativeFilePath.h>
#include <iprm/IParamsSet.h>

// ImtCore includes
#include <imtbase/TModelUpdateBinder.h>
#include <imtdb/IDatabaseLoginSettings.h>
#include <imtapp/IBackupSettings.h>


namespace imtdb
{


class CDatabaseAutomaticBackupComp:
			public QObject,
			public ilog::CLoggerComponentBase
{
	Q_OBJECT
public:
	typedef ilog::CLoggerComponentBase BaseClass;

	I_BEGIN_COMPONENT(CDatabaseAutomaticBackupComp);
		I_ASSIGN(m_databaseLoginSettingsCompPtr, "DatabaseLoginSettings", "Database login settings", false, "DatabaseLoginSettings");
		I_ASSIGN(m_backupSettingsCompPtr, "BackupSettings", "Backup settings", false, "BackupSettings");
		I_ASSIGN(m_programAttrPtr, "Program", "Program name", true, "Program");
		I_ASSIGN(m_checkIntervalAttrPtr, "CheckInterval", "Interval for backup timer (in msec)", true, 60000);
		I_ASSIGN(m_maxBackupCountAttrPtr, "MaxBackupCount", "Maximum number of backups, if -1 - unlimited", true, 20);
		I_ASSIGN(m_backupOnStartAttrPtr, "BackupOnStart", "Backup on start", true, true);
	I_END_COMPONENT;

	CDatabaseAutomaticBackupComp();

protected:
	// reimplemented (icomp::CComponentBase)
	virtual void OnComponentCreated() override;
	virtual void OnComponentDestroyed() override;

private:
	/**
		Components are created in a separate thread that has no running event loop, often before
		QCoreApplication exists. Timers and future watchers created there never fire, and settings
		that are read through the application (for example settings by schema) are not available yet.
		Therefore the component only registers itself on creation and starts its work in the
		application thread, once the application is running.
	*/
	void StartInApplicationThread();

	/**
		Starts the backup on start once the database is set up (see IsDatabaseSetUp()); in the application thread.
	*/
	void StartBackupOnStart();

	/**
		Whether the login settings name a database. In the database engine composite they are the settings the engine
		works with: they are taken when the engine has opened the database, created it and executed its patches, so the
		backup on start does not run before (e.g. on a database not created yet).
	*/
	bool IsDatabaseSetUp() const;

	void OnDatabaseLoginChanged(const istd::IChangeable::ChangeSet& changeSet, const imtdb::IDatabaseLoginSettings* loginSettingsPtr);
	static void StartBackup(QFutureWatcher<bool>& watcher, CDatabaseAutomaticBackupComp* componentPtr);

	bool Backup();
	/**
		Removes the file of a failed backup: pg_dump may leave an empty or partial file, which would count as the last
		backup (the next one only after the interval) and take a place among the kept backups.
	*/
	void RemoveIncompleteBackup(const QString& filePath);
	void CleanupOldBackups(const QString& backupFolderPath);
	QStringList GetPrevBackupsList(const QString& backupFolderPath, const QDir::SortFlags& sortFlags = QDir::Time | QDir::Reversed);

private Q_SLOTS:
	void OnTimeout();
	void OnBackupFinished();

protected:
	I_REF(imtdb::IDatabaseLoginSettings, m_databaseLoginSettingsCompPtr);
	I_REF(iprm::IParamsSet, m_backupSettingsCompPtr);
	I_ATTR(QString, m_programAttrPtr);
	I_ATTR(int, m_checkIntervalAttrPtr);
	I_ATTR(int, m_maxBackupCountAttrPtr);
	I_ATTR(bool, m_backupOnStartAttrPtr);

private:
	QDateTime m_lastBackupDateTime;

	// Both objects live in the application thread, see StartInApplicationThread()
	std::unique_ptr<QTimer> m_timerPtr;
	std::unique_ptr<QFutureWatcher<bool>> m_backupWatcherPtr;

	imtbase::TModelUpdateBinder<imtdb::IDatabaseLoginSettings, CDatabaseAutomaticBackupComp> m_databaseLoginObserver;

	// The backup on start waits for the database to be set up
	std::atomic<bool> m_isStartBackupPending{false};
};


} // namespace imtdb


