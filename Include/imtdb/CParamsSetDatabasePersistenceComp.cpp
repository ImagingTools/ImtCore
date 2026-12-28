// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtdb/CParamsSetDatabasePersistenceComp.h>


// Qt includes
#include <QtCore/QDir>
#include <QtCore/QFileInfo>


namespace imtdb
{


namespace
{


/// ID of the model of the runtime status, the models of the sets have their index
constexpr int s_runtimeStatusModelId = -1;

/// Milliseconds between two tries to read the database if this always fails
constexpr int s_maxReloadInterval = 60000;


} // anonymous namespace


// public methods

CParamsSetDatabasePersistenceComp::CParamsSetDatabasePersistenceComp()
	:m_isLoaded(false),
	m_isChanged(false),
	m_isSaveRequested(false)
{
}


// protected methods

// reimplemented (icomp::CComponentBase)

void CParamsSetDatabasePersistenceComp::OnComponentCreated()
{
	BaseClass::OnComponentCreated();

	if (!CreateStore()){
		return;
	}

	LoadParams();

	for (int index = 0; index < m_paramsSetModelsCompPtr.GetCount(); ++index){
		if (m_paramsSetModelsCompPtr[index] != nullptr){
			BaseClass2::RegisterModel(m_paramsSetModelsCompPtr[index], index);
		}
	}

	if (m_runtimeStatusCompPtr.IsValid() && m_runtimeStatusModelCompPtr.IsValid()){
		BaseClass2::RegisterModel(m_runtimeStatusModelCompPtr.GetPtr(), s_runtimeStatusModelId);
	}

	if (*m_reloadIntervalAttrPtr > 0){
		connect(&m_reloadTimer, &QTimer::timeout, this, &CParamsSetDatabasePersistenceComp::OnReloadTimeout);

		m_reloadTimer.start(GetReloadInterval());
	}
}


void CParamsSetDatabasePersistenceComp::OnComponentDestroyed()
{
	BaseClass2::UnregisterAllModels();

	m_reloadTimer.stop();

	if (m_isChanged){
		SaveParams();
	}

	m_storePtr.reset();

	BaseClass::OnComponentDestroyed();
}


// reimplemented (imod::CMultiModelDispatcherBase)

void CParamsSetDatabasePersistenceComp::OnModelChanged(int modelId, const istd::IChangeable::ChangeSet& /*changeSet*/)
{
	if (modelId == s_runtimeStatusModelId){
		if ((m_runtimeStatusCompPtr->GetRuntimeStatus() == ibase::IRuntimeStatusProvider::RS_SHUTDOWN) && m_isChanged){
			SaveParams();
		}

		return;
	}

	RequestSave();
}


// private slots

void CParamsSetDatabasePersistenceComp::OnSaveRequested()
{
	m_isSaveRequested = false;

	// The changes can be written already, e.g. at the shutdown
	if (m_isChanged && (m_storePtr != nullptr)){
		SaveParams();
	}
}


void CParamsSetDatabasePersistenceComp::OnReloadTimeout()
{
	const bool isReloaded = m_isLoaded ? ReloadParams() : LoadParams();

	const int interval = isReloaded ? GetReloadInterval() : qMax(GetReloadInterval(), qMin(m_reloadTimer.interval() * 2, s_maxReloadInterval));
	if (interval != m_reloadTimer.interval()){
		m_reloadTimer.setInterval(interval);
	}
}


// private methods

int CParamsSetDatabasePersistenceComp::GetReloadInterval() const
{
	return qMax(1, qRound(*m_reloadIntervalAttrPtr * 1000));
}


bool CParamsSetDatabasePersistenceComp::ReloadParams()
{
	QStringList problems;
	bool isDatabaseChanged = false;
	if (!m_storePtr->CheckForChanges(isDatabaseChanged, problems)){
		LogProblems(problems);

		return false;
	}

	// An own change that is not written yet goes first, it would be lost by the reading. A write that failed is repeated here
	if (m_isChanged && !SaveParams()){
		return false;
	}

	if (!isDatabaseChanged){
		return true;
	}

	if (IsVerboseEnabled()){
		SendVerboseMessage(tr("The settings were changed by another program and are read again"));
	}

	const bool isLoaded = m_storePtr->Load(problems);

	LogProblems(problems);

	return isLoaded;
}


bool CParamsSetDatabasePersistenceComp::CreateStore()
{
	// The engine opens the database when it is used the first time
	if (m_databaseFilePathCompPtr.IsValid() && !m_databaseFilePathCompPtr->GetPath().isEmpty()){
		const QString directoryPath = QFileInfo(m_databaseFilePathCompPtr->GetPath()).absolutePath();
		if (!QDir().mkpath(directoryPath)){
			SendErrorMessage(0, tr("The directory '%1' of the settings database cannot be created").arg(directoryPath));
		}
	}

	if (!m_databaseEngineCompPtr.IsValid()){
		SendErrorMessage(0, tr("The settings are not stored: there is no database engine"));

		return false;
	}

	if (!m_paramsSetsCompPtr.IsValid() || (m_paramsSetsCompPtr.GetCount() != m_setIdsAttrPtr.GetCount())){
		SendErrorMessage(0, tr("The settings are not stored: every parameter set needs an ID (attribute SetIds)"));

		return false;
	}

	CParamsSetStore::ParamsSetInfos paramsSets;
	QSet<QByteArray> setIds;
	for (int index = 0; index < m_paramsSetsCompPtr.GetCount(); ++index){
		CParamsSetStore::ParamsSetInfo info;
		info.setId = m_setIdsAttrPtr[index];
		info.paramsSetPtr = m_paramsSetsCompPtr[index];

		if (info.setId.isEmpty() || setIds.contains(info.setId) || (info.paramsSetPtr == nullptr)){
			SendErrorMessage(0, tr("The settings are not stored: the parameter set %1 is not valid or its ID '%2' is not unique")
						.arg(index)
						.arg(QString::fromUtf8(info.setId)));

			return false;
		}

		setIds.insert(info.setId);
		paramsSets << info;
	}

	StoredParamTypes additionalTypes;
	for (int index = 0; index < m_parameterTypesCompPtr.GetCount(); ++index){
		const IStoredParamType* typePtr = m_parameterTypesCompPtr[index];
		if (typePtr != nullptr){
			// The type belongs to its component
			additionalTypes.push_back(StoredParamTypePtr(typePtr, [](const IStoredParamType*){}));
		}
	}

	QHash<QString, QString> formerPaths;
	if (m_movedFromAttrPtr.GetCount() != m_movedToAttrPtr.GetCount()){
		SendErrorMessage(0, tr("The moved parameters are not used: the attributes MovedFrom and MovedTo have not the same count"));
	}
	else{
		for (int index = 0; index < m_movedToAttrPtr.GetCount(); ++index){
			formerPaths.insert(m_movedToAttrPtr[index], m_movedFromAttrPtr[index]);
		}
	}

	m_storePtr = std::make_unique<CParamsSetStore>(*m_databaseEngineCompPtr, paramsSets, additionalTypes);
	m_storePtr->SetMovedParameters(formerPaths);

	return true;
}


bool CParamsSetDatabasePersistenceComp::LoadParams()
{
	QStringList problems;
	bool isStored = false;
	if (!m_storePtr->EnsureTables(problems) || !m_storePtr->FindParamsSets(isStored, problems)){
		LogProblems(problems);

		return false;
	}

	const bool isImported = isStored || ImportParams();

	m_isLoaded = m_storePtr->Load(problems);

	LogProblems(problems);

	// New parameters and values of older versions are written. A file that could not be read is tried again at the next start
	if (m_isLoaded && isImported){
		RequestSave();
	}

	return m_isLoaded;
}


bool CParamsSetDatabasePersistenceComp::ImportParams()
{
	if (!m_importPersistenceCompPtr.IsValid() || !m_importFilePathCompPtr.IsValid()){
		return true;
	}

	const QString filePath = m_importFilePathCompPtr->GetPath();
	if (!QFileInfo(filePath).isFile()){
		return true;
	}

	if (m_importPersistenceCompPtr->LoadFromFile(*m_paramsSetsCompPtr[0], filePath) != ifile::IFilePersistence::OS_OK){
		SendErrorMessage(0, tr("The settings of the file '%1' cannot be read, the parameters that could not be read have their defaults").arg(filePath));

		return false;
	}

	SendInfoMessage(0, tr("The settings of the file '%1' are taken over to the database").arg(filePath));

	return true;
}


void CParamsSetDatabasePersistenceComp::RequestSave()
{
	m_isChanged = true;

	if (!m_isSaveRequested.exchange(true)){
		QMetaObject::invokeMethod(this, &CParamsSetDatabasePersistenceComp::OnSaveRequested, Qt::QueuedConnection);
	}
}


bool CParamsSetDatabasePersistenceComp::SaveParams()
{
	if (!m_isLoaded){
		LogProblems({tr("The changes of the settings are not stored: the stored settings could not be read")});

		return false;
	}

	// A change from another thread during the writing requests the next one
	m_isChanged = false;

	QStringList problems;
	const bool isSaved = m_storePtr->Save(problems);
	if (!isSaved){
		m_isChanged = true;
	}

	LogProblems(problems);

	return isSaved;
}


void CParamsSetDatabasePersistenceComp::LogProblems(const QStringList& problems)
{
	for (const QString& problem : problems){
		if (!m_loggedProblems.contains(problem)){
			m_loggedProblems.insert(problem);

			SendWarningMessage(0, problem);
		}
	}
}


} // namespace imtdb


