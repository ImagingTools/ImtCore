// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// STL includes
#include <atomic>
#include <memory>

// Qt includes
#include <QtCore/QObject>
#include <QtCore/QSet>
#include <QtCore/QTimer>

// ACF includes
#include <ibase/IRuntimeStatusProvider.h>
#include <ifile/IFileNameParam.h>
#include <ifile/IFilePersistence.h>
#include <ilog/TLoggerCompWrap.h>
#include <imod/CMultiModelDispatcherBase.h>
#include <imod/IModel.h>
#include <iprm/IParamsSet.h>

// ImtCore includes
#include <imtdb/CParamsSetStore.h>
#include <imtdb/IDatabaseEngine.h>


namespace imtdb
{


/**
	Keeps parameter sets in a SQLite database (see CParamsSetStore): they are read when the component is created and every change is
	written. All sets that share parameters belong to one component, their order decides which one owns a shared parameter.

	If the sets are not in the database yet, the first one can be read from the file of the previous persistence. The file stays as it is.

	As long as the database cannot be read, nothing is written: the defaults would replace the stored values.
*/
class CParamsSetDatabasePersistenceComp:
			public QObject,
			public ilog::CLoggerComponentBase,
			protected imod::CMultiModelDispatcherBase
{
	Q_OBJECT

public:
	typedef ilog::CLoggerComponentBase BaseClass;
	typedef imod::CMultiModelDispatcherBase BaseClass2;

	I_BEGIN_COMPONENT(CParamsSetDatabasePersistenceComp);
		I_ASSIGN(m_databaseEngineCompPtr, "DatabaseEngine", "Engine of the SQLite database for the parameters", true, "DatabaseEngine");
		I_ASSIGN_MULTI_0(m_paramsSetsCompPtr, "ParamsSets", "Parameter sets to be stored. A parameter that is found in several sets is stored once, the first set owns it", true);
		I_ASSIGN_TO(m_paramsSetModelsCompPtr, m_paramsSetsCompPtr, false);
		I_ASSIGN_MULTI_0(m_setIdsAttrPtr, "SetIds", "IDs of the parameter sets in the database, one for each set. A changed ID is another set", true);
		I_ASSIGN(m_databaseFilePathCompPtr, "DatabaseFilePath", "File of the database, its directory is created if it does not exist", false, "DatabaseFilePath");
		I_ASSIGN_MULTI_0(m_movedFromAttrPtr, "MovedFrom", "Former paths of parameters that got another ID or another set, e.g. 'Settings/SmtpPort' (the ID of the set in the database first)", false);
		I_ASSIGN_MULTI_0(m_movedToAttrPtr, "MovedTo", "Present paths of these parameters, e.g. 'Settings/Mail/Port', in the same order", false);
		I_ASSIGN_MULTI_0(m_parameterTypesCompPtr, "ParameterTypes", "Additional types of stored parameters, used before the standard ones", false);
		I_ASSIGN(m_importPersistenceCompPtr, "ImportPersistence", "Reads the file of the previous persistence", false, "ImportPersistence");
		I_ASSIGN(m_importFilePathCompPtr, "ImportFilePath", "File of the previous persistence, it is read to the first set if no set is in the database yet", false, "ImportFilePath");
		I_ASSIGN(m_reloadIntervalAttrPtr, "ReloadInterval", "Time in seconds between two checks for changes of other programs. 0 - no checks", true, 2.0);
		I_ASSIGN(m_runtimeStatusCompPtr, "RuntimeStatus", "Runtime status of the application, the last changes are written when it is shut down", false, "RuntimeStatus");
		I_ASSIGN_TO(m_runtimeStatusModelCompPtr, m_runtimeStatusCompPtr, false);
	I_END_COMPONENT;

	CParamsSetDatabasePersistenceComp();

protected:
	// reimplemented (icomp::CComponentBase)
	virtual void OnComponentCreated() override;
	virtual void OnComponentDestroyed() override;

	// reimplemented (imod::CMultiModelDispatcherBase)
	virtual void OnModelChanged(int modelId, const istd::IChangeable::ChangeSet& changeSet) override;

private Q_SLOTS:
	void OnSaveRequested();
	void OnReloadTimeout();

private:
	bool CreateStore();
	int GetReloadInterval() const;

	/**
		Read the parameters again if another program has changed them.
	*/
	bool ReloadParams();

	/**
		Read the parameters for the first time.
	*/
	bool LoadParams();
	bool ImportParams();

	/**
		Write the changes later in the thread of the component: several changes in a row are written together.
	*/
	void RequestSave();
	bool SaveParams();

	/**
		Log problems of single parameters, each of them once.
	*/
	void LogProblems(const QStringList& problems);

private:
	I_REF(IDatabaseEngine, m_databaseEngineCompPtr);
	I_MULTIREF(iprm::IParamsSet, m_paramsSetsCompPtr);
	I_MULTIREF(imod::IModel, m_paramsSetModelsCompPtr);
	I_MULTIATTR(QByteArray, m_setIdsAttrPtr);
	I_REF(ifile::IFileNameParam, m_databaseFilePathCompPtr);
	I_MULTIATTR(QString, m_movedFromAttrPtr);
	I_MULTIATTR(QString, m_movedToAttrPtr);
	I_MULTIREF(IStoredParamType, m_parameterTypesCompPtr);
	I_REF(ifile::IFilePersistence, m_importPersistenceCompPtr);
	I_REF(ifile::IFileNameParam, m_importFilePathCompPtr);
	I_ATTR(double, m_reloadIntervalAttrPtr);
	I_REF(ibase::IRuntimeStatusProvider, m_runtimeStatusCompPtr);
	I_REF(imod::IModel, m_runtimeStatusModelCompPtr);

	std::unique_ptr<CParamsSetStore> m_storePtr;
	bool m_isLoaded;

	/// The parameters are changed since they were written; the changes can come from any thread
	std::atomic<bool> m_isChanged;
	std::atomic<bool> m_isSaveRequested;

	/// The interval grows while the database cannot be read, so the log is not filled
	QTimer m_reloadTimer;
	QSet<QString> m_loggedProblems;
};


} // namespace imtdb


