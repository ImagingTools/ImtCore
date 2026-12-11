// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QMap>

// ACF includes
#include <icomp/CComponentBase.h>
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

	\ingroup Authentication
*/
class CSettingsAuditComp:
			public icomp::CComponentBase,
			public imod::TSingleModelObserverBase<iprm::IParamsSet>,
			virtual public ISettingsChangeAudit
{
public:
	typedef icomp::CComponentBase BaseClass;
	typedef imod::TSingleModelObserverBase<iprm::IParamsSet> BaseClass2;

	I_BEGIN_COMPONENT(CSettingsAuditComp);
		I_REGISTER_INTERFACE(ISettingsChangeAudit);
		I_ASSIGN(m_settingsCompPtr, "Settings", "Settings whose changes are reported", true, "Settings");
		I_ASSIGN_TO(m_settingsModelCompPtr, m_settingsCompPtr, true);
		I_ASSIGN(m_securityAuditLogCompPtr, "SecurityAuditLog", "Security audit trail", true, "SecurityAuditLog");
		I_ASSIGN(m_settingsNameAttrPtr, "SettingsName", "Name of the settings in the event, e.g. 'Server settings'", true, "Settings");
	I_END_COMPONENT;

	/**
		Serialized state of each group of a parameter set, for comparison.
	*/
	static QMap<QByteArray, QByteArray> CreateSnapshot(const iprm::IParamsSet& settings);

	/**
		IDs of the groups that differ between two snapshots, sorted.
	*/
	static QByteArrayList GetChangedGroups(const QMap<QByteArray, QByteArray>& previous, const QMap<QByteArray, QByteArray>& current);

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
	I_REF(iprm::IParamsSet, m_settingsCompPtr);
	I_REF(imod::IModel, m_settingsModelCompPtr);
	I_REF(ISecurityAuditLog, m_securityAuditLogCompPtr);
	I_ATTR(QString, m_settingsNameAttrPtr);

	QMap<QByteArray, QByteArray> m_snapshot;
	/// Depth of the changes reported by a caller; only used in the thread of the settings
	int m_reportedChangeDepth = 0;
};


} // namespace imtauth


