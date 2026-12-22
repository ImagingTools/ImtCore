// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauth/CSettingsAuditComp.h>


// std includes
#include <algorithm>

// Qt includes
#include <QtCore/QCoreApplication>

// ACF includes
#include <iser/CMemoryWriteArchive.h>

// ImtCore includes
#include <imtauth/SecurityAudit.h>


namespace imtauth
{


// public methods

QMap<QByteArray, QByteArray> CSettingsAuditComp::CreateSnapshot(const iprm::IParamsSet& settings)
{
	QMap<QByteArray, QByteArray> retVal;

	const iprm::IParamsSet::Ids paramIds = settings.GetParamIds();
	for (const QByteArray& paramId : paramIds){
		const iser::ISerializable* paramPtr = settings.GetParameter(paramId);
		if (paramPtr == nullptr){
			continue;
		}

		iser::CMemoryWriteArchive archive(nullptr, false);
		if (!const_cast<iser::ISerializable*>(paramPtr)->Serialize(archive)){
			continue;
		}

		retVal.insert(paramId, QByteArray(static_cast<const char*>(archive.GetBuffer()), archive.GetBufferSize()));
	}

	return retVal;
}


QByteArrayList CSettingsAuditComp::GetChangedGroups(const QMap<QByteArray, QByteArray>& previous, const QMap<QByteArray, QByteArray>& current)
{
	QByteArrayList retVal;

	for (auto iter = current.cbegin(); iter != current.cend(); ++iter){
		if (!previous.contains(iter.key()) || previous.value(iter.key()) != iter.value()){
			retVal.append(iter.key());
		}
	}

	for (auto iter = previous.cbegin(); iter != previous.cend(); ++iter){
		if (!current.contains(iter.key())){
			retVal.append(iter.key());
		}
	}

	std::sort(retVal.begin(), retVal.end());

	return retVal;
}


// reimplemented (imtauth::ISettingsChangeAudit)

void CSettingsAuditComp::BeginReportedChange()
{
	++m_reportedChangeDepth;
}


void CSettingsAuditComp::EndReportedChange()
{
	Q_ASSERT(m_reportedChangeDepth > 0);
	if (m_reportedChangeDepth > 0){
		--m_reportedChangeDepth;
	}
}


// protected methods

// reimplemented (icomp::CComponentBase)

void CSettingsAuditComp::OnComponentCreated()
{
	BaseClass::OnComponentCreated();

	// Without a model the settings cannot be observed; the composite must give a settings set that is a model
	if (!m_settingsCompPtr.IsValid() || !m_settingsModelCompPtr.IsValid()){
		Q_ASSERT_X(false, "The settings are not set or are not a model", "CSettingsAuditComp");

		return;
	}

	m_settingsModelCompPtr->AttachObserver(this);

	if (QCoreApplication::instance() != nullptr){
		TakeSnapshot();
	}
	else{
		// The settings may not be read yet and give their defaults: the state is taken when the event loop starts
		m_snapshotContextPtr = std::make_unique<QObject>();
		QMetaObject::invokeMethod(m_snapshotContextPtr.get(), [this](){
			TakeSnapshot();
		}, Qt::QueuedConnection);
	}
}


void CSettingsAuditComp::OnComponentDestroyed()
{
	m_snapshotContextPtr.reset();

	EnsureModelDetached();

	BaseClass::OnComponentDestroyed();
}


// reimplemented (imod::CSingleModelObserverBase)

void CSettingsAuditComp::OnUpdate(const istd::IChangeable::ChangeSet& /*changeSet*/)
{
	if (!m_settingsCompPtr.IsValid()){
		return;
	}

	// A change before the application runs (e.g. the settings file loaded at the start) is part of the state the
	// changes are compared with; that state is taken when the event loop starts
	if (!m_hasSnapshot){
		return;
	}

	const QMap<QByteArray, QByteArray> snapshot = CreateSnapshot(*m_settingsCompPtr);
	const QByteArrayList changedGroups = GetChangedGroups(m_snapshot, snapshot);
	m_snapshot = snapshot;

	// The caller of the change has reported it with its actor
	if (changedGroups.isEmpty() || (m_reportedChangeDepth > 0)){
		return;
	}

	ReportSecurityEvent(
				m_securityAuditLogCompPtr.GetPtr(),
				SecurityAuditEvents::s_configurationChanged,
				ISecurityAuditLog::O_SUCCESS,
				QByteArray(),
				(*m_settingsNameAttrPtr).toUtf8(),
				QStringLiteral("Changed: %1").arg(QString::fromUtf8(changedGroups.join(", "))));
}


// private methods

void CSettingsAuditComp::TakeSnapshot()
{
	if (m_hasSnapshot || !m_settingsCompPtr.IsValid()){
		return;
	}

	m_snapshot = CreateSnapshot(*m_settingsCompPtr);
	m_hasSnapshot = true;
}


} // namespace imtauth


