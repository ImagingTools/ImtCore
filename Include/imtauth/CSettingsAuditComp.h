// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// std includes
#include <memory>

// Qt includes
#include <QtCore/QMap>
#include <QtCore/QObject>

// ACF includes
#include <ifile/IFileNameParam.h>
#include <ilog/TLoggerCompWrap.h>
#include <imod/IModel.h>
#include <imod/TSingleModelObserverBase.h>
#include <iprm/IParamsSet.h>

// ImtCore includes
#include <imtauth/ISecurityAuditLog.h>
#include <imtauth/ISettingsChangeAudit.h>


namespace imtauth
{


/**
	Reports a change of the settings to the security audit trail (event ConfigurationChanged).
	The event names the changed groups of the settings, never their values: a group may hold a password.
	A group is compared by its serialized state, so a change notification without a real change is no event.
	A change that a caller reports itself (ISettingsChangeAudit) is no event here.
	The settings are compared with their state when the application runs: a component created before the application
	takes this state when the event loop starts, since some settings (e.g. those described by a schema) are read only
	then. A change before that (e.g. the settings file loaded at the start) is part of this state, no event.

	With SettingsFilePath the state at the last run is kept next to the settings file, in the file of the same name with
	the extension .audit.json: a SHA-256 digest of the serialized state of each group, never a value. At the start the
	settings are compared with it, and the groups changed while the application did not run (e.g. by a configurator or
	an agent) are reported. A state file that cannot be read is reported as an unknown change (outcome failure); a
	missing one, e.g. at the first run, is no event.

	\ingroup Authentication
*/
class CSettingsAuditComp:
			public ilog::CLoggerComponentBase,
			public imod::TSingleModelObserverBase<iprm::IParamsSet>,
			virtual public ISettingsChangeAudit
{
public:
	typedef ilog::CLoggerComponentBase BaseClass;
	typedef imod::TSingleModelObserverBase<iprm::IParamsSet> BaseClass2;

	I_BEGIN_COMPONENT(CSettingsAuditComp);
		I_REGISTER_INTERFACE(ISettingsChangeAudit);
		I_ASSIGN(m_settingsCompPtr, "Settings", "Settings whose changes are reported", true, "Settings");
		I_ASSIGN_TO(m_settingsModelCompPtr, m_settingsCompPtr, true);
		I_ASSIGN(m_securityAuditLogCompPtr, "SecurityAuditLog", "Security audit trail", true, "SecurityAuditLog");
		I_ASSIGN(m_settingsNameAttrPtr, "SettingsName", "Name of the settings in the event, e.g. 'Server settings'", true, "Settings");
		I_ASSIGN(m_settingsFilePathAttrPtr, "SettingsFilePath", "Settings file, relative to DataLocation; the state at the last run is kept next to it (<name>.audit.json) to report the changes while the application did not run. Empty: these changes are not reported", false, "");
		I_ASSIGN(m_dataLocationCompPtr, "DataLocation", "Folder a relative SettingsFilePath is relative to, e.g. the company data folder", false, "DataLocation");
	I_END_COMPONENT;

	/**
		Serialized state of each group of a parameter set, for comparison.
	*/
	static QMap<QByteArray, QByteArray> CreateSnapshot(const iprm::IParamsSet& settings);

	/**
		IDs of the groups that differ between two snapshots, sorted.
	*/
	static QByteArrayList GetChangedGroups(const QMap<QByteArray, QByteArray>& previous, const QMap<QByteArray, QByteArray>& current);

	/**
		SHA-256 digest (hex) of each group of a snapshot, as kept in the state file.
	*/
	static QMap<QByteArray, QByteArray> CreateDigests(const QMap<QByteArray, QByteArray>& snapshot);

	/**
		State file kept next to a settings file: the same name with the extension .audit.json.
	*/
	static QString GetStateFilePath(const QString& settingsFilePath);

	// reimplemented (imtauth::ISettingsChangeAudit)
	virtual void BeginReportedChange() override;
	virtual void EndReportedChange() override;

protected:
	// reimplemented (icomp::CComponentBase)
	virtual void OnComponentCreated() override;
	virtual void OnComponentDestroyed() override;

	// reimplemented (imod::CSingleModelObserverBase)
	virtual void OnUpdate(const istd::IChangeable::ChangeSet& changeSet) override;

private:
	enum StateReadResult
	{
		/// No state file, e.g. at the first run
		SRR_NONE,
		SRR_READ,
		/// The state file is there but cannot be read
		SRR_FAILED
	};

	/**
		Take the state the changes are compared with, once, and report the changes since the last run.
	*/
	void TakeSnapshot();

	/**
		Report the groups changed since the last run, as kept in the state file.
	*/
	void ReportChangesSinceLastRun();

	StateReadResult ReadState(QMap<QByteArray, QByteArray>& digests, QString& errorMessage) const;
	void WriteState();

	I_REF(iprm::IParamsSet, m_settingsCompPtr);
	I_REF(imod::IModel, m_settingsModelCompPtr);
	I_REF(ISecurityAuditLog, m_securityAuditLogCompPtr);
	I_ATTR(QString, m_settingsNameAttrPtr);
	I_ATTR(QString, m_settingsFilePathAttrPtr);
	I_REF(ifile::IFileNameParam, m_dataLocationCompPtr);

	QMap<QByteArray, QByteArray> m_snapshot;
	/// The state the changes are compared with is taken
	bool m_hasSnapshot = false;
	/// Receiver of the call that takes the state when the event loop starts
	std::unique_ptr<QObject> m_snapshotContextPtr;
	/// Absolute path of the state file; empty: no state is kept
	QString m_stateFilePath;
	/// Depth of the changes reported by a caller; only used in the thread of the settings
	int m_reportedChangeDepth = 0;
};


} // namespace imtauth


