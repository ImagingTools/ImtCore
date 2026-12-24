// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauth/CSettingsAuditComp.h>


// std includes
#include <algorithm>

// Qt includes
#include <QtCore/QCoreApplication>
#include <QtCore/QCryptographicHash>
#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QSaveFile>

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


QMap<QByteArray, QByteArray> CSettingsAuditComp::CreateDigests(const QMap<QByteArray, QByteArray>& snapshot)
{
	QMap<QByteArray, QByteArray> retVal;

	for (auto iter = snapshot.cbegin(); iter != snapshot.cend(); ++iter){
		retVal.insert(iter.key(), QCryptographicHash::hash(iter.value(), QCryptographicHash::Sha256).toHex());
	}

	return retVal;
}


QString CSettingsAuditComp::GetStateFilePath(const QString& settingsFilePath)
{
	if (settingsFilePath.isEmpty()){
		return QString();
	}

	const QFileInfo fileInfo(settingsFilePath);

	return QDir::cleanPath(QDir(fileInfo.path()).filePath(fileInfo.completeBaseName() + QStringLiteral(".audit.json")));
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

	QString settingsFilePath = m_settingsFilePathAttrPtr.IsValid() ? *m_settingsFilePathAttrPtr : QString();
	if (!settingsFilePath.isEmpty() && QDir::isRelativePath(settingsFilePath) && m_dataLocationCompPtr.IsValid()){
		settingsFilePath = QDir(m_dataLocationCompPtr->GetPath()).absoluteFilePath(settingsFilePath);
	}
	m_stateFilePath = GetStateFilePath(settingsFilePath);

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

	// Also a change reported by a caller: the state file holds the last state
	if (!changedGroups.isEmpty()){
		WriteState();
	}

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

	if (!m_stateFilePath.isEmpty()){
		ReportChangesSinceLastRun();
		WriteState();
	}
}


void CSettingsAuditComp::ReportChangesSinceLastRun()
{
	QMap<QByteArray, QByteArray> lastDigests;
	QString errorMessage;
	const StateReadResult result = ReadState(lastDigests, errorMessage);
	if (result == SRR_NONE){
		return;
	}

	if (result == SRR_FAILED){
		ReportSecurityEvent(
					m_securityAuditLogCompPtr.GetPtr(),
					SecurityAuditEvents::s_configurationChanged,
					ISecurityAuditLog::O_FAILURE,
					QByteArray(),
					(*m_settingsNameAttrPtr).toUtf8(),
					QStringLiteral("The state at the last run cannot be read, the changes while the application did not run are not known: %1").arg(errorMessage),
					QByteArray(),
					ISecurityAuditLog::S_WARNING);

		return;
	}

	const QByteArrayList changedGroups = GetChangedGroups(lastDigests, CreateDigests(m_snapshot));
	if (changedGroups.isEmpty()){
		return;
	}

	ReportSecurityEvent(
				m_securityAuditLogCompPtr.GetPtr(),
				SecurityAuditEvents::s_configurationChanged,
				ISecurityAuditLog::O_SUCCESS,
				QByteArray(),
				(*m_settingsNameAttrPtr).toUtf8(),
				QStringLiteral("Changed while the application did not run: %1").arg(QString::fromUtf8(changedGroups.join(", "))));
}


CSettingsAuditComp::StateReadResult CSettingsAuditComp::ReadState(QMap<QByteArray, QByteArray>& digests, QString& errorMessage) const
{
	QFile file(m_stateFilePath);
	if (!file.exists()){
		return SRR_NONE;
	}

	if (!file.open(QIODevice::ReadOnly)){
		errorMessage = QStringLiteral("'%1': %2").arg(QDir::toNativeSeparators(m_stateFilePath), file.errorString());

		return SRR_FAILED;
	}

	QJsonParseError parseError;
	const QJsonDocument document = QJsonDocument::fromJson(file.readAll(), &parseError);
	const QJsonObject root = document.object();
	const QJsonValue parameters = root.value(QStringLiteral("parameters"));
	if (parseError.error != QJsonParseError::NoError || !document.isObject() || root.value(QStringLiteral("formatVersion")).toInt() != 1 || !parameters.isObject()){
		errorMessage = QStringLiteral("'%1' is no state of the settings").arg(QDir::toNativeSeparators(m_stateFilePath));

		return SRR_FAILED;
	}

	const QJsonObject parametersObject = parameters.toObject();
	for (auto iter = parametersObject.constBegin(); iter != parametersObject.constEnd(); ++iter){
		digests.insert(iter.key().toUtf8(), iter.value().toString().toLatin1());
	}

	return SRR_READ;
}


void CSettingsAuditComp::WriteState()
{
	if (m_stateFilePath.isEmpty()){
		return;
	}

	QJsonObject parameters;
	const QMap<QByteArray, QByteArray> digests = CreateDigests(m_snapshot);
	for (auto iter = digests.cbegin(); iter != digests.cend(); ++iter){
		parameters.insert(QString::fromUtf8(iter.key()), QString::fromLatin1(iter.value()));
	}

	QJsonObject root;
	root.insert(QStringLiteral("formatVersion"), 1);
	root.insert(QStringLiteral("parameters"), parameters);

	QDir().mkpath(QFileInfo(m_stateFilePath).path());

	QSaveFile file(m_stateFilePath);
	if (!file.open(QIODevice::WriteOnly) || (file.write(QJsonDocument(root).toJson()) < 0) || !file.commit()){
		SendWarningMessage(
					0,
					QStringLiteral("The state of the settings cannot be written to '%1': %2. The changes while the application does not run will not be reported").arg(QDir::toNativeSeparators(m_stateFilePath), file.errorString()),
					"CSettingsAuditComp");
	}
}


} // namespace imtauth


