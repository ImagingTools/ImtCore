// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtdb/CSqliteParamsSetPersistenceComp.h>


// Qt includes
#include <QtCore/QFileInfo>

// ACF includes
#include <istd/CSystem.h>
#include <iprm/IParamsSet.h>

// ImtCore includes
#include <imtdb/CParamsSetHierarchy.h>
#include <imtdb/CParamsSetSqliteFile.h>
#include <imtdb/CStandardParamTypes.h>


namespace imtdb
{


namespace
{


const QString s_messageSource = QStringLiteral("CSqliteParamsSetPersistenceComp");


} // anonymous namespace


// public methods

// reimplemented (ifile::IFilePersistence)

bool CSqliteParamsSetPersistenceComp::IsOperationSupported(
			const istd::IChangeable* dataObjectPtr,
			const QString* filePathPtr,
			int flags,
			bool beQuiet) const
{
	if ((dataObjectPtr != nullptr) && (dynamic_cast<const iprm::IParamsSet*>(dataObjectPtr) == nullptr)){
		if (!beQuiet){
			SendInfoMessage(MI_BAD_OBJECT_TYPE, QStringLiteral("Object is not a parameter set"), s_messageSource);
		}

		return false;
	}

	return BaseClass::IsOperationSupported(dataObjectPtr, filePathPtr, flags, beQuiet);
}


ifile::IFilePersistence::OperationState CSqliteParamsSetPersistenceComp::LoadFromFile(
			istd::IChangeable& data,
			const QString& filePath,
			ibase::IProgressManager* /*progressManagerPtr*/) const
{
	iprm::IParamsSet* paramsSetPtr = dynamic_cast<iprm::IParamsSet*>(&data);
	if (!IsOperationSupported(&data, &filePath, QF_LOAD | QF_FILE, *m_beQuiteOnLoadAttrPtr) || (paramsSetPtr == nullptr)){
		return OS_FAILED;
	}

	CStoredParamsSet storedParamsSet;
	QString errorMessage;
	if (!CParamsSetSqliteFile(filePath).Read(storedParamsSet, errorMessage)){
		SendErrorMessage(MI_CANNOT_LOAD, QStringLiteral("Parameters cannot be loaded from '%1': %2").arg(filePath, errorMessage), s_messageSource);

		return OS_FAILED;
	}

	const CStoredParamTypes types = GetTypes();
	const CParamsSetHierarchy hierarchy(*paramsSetPtr, types);

	QStringList problems;
	storedParamsSet.WriteToHierarchy(hierarchy, types, GetFormerPaths(), problems);
	LogProblems(filePath, problems);

	return OS_OK;
}


ifile::IFilePersistence::OperationState CSqliteParamsSetPersistenceComp::SaveToFile(
			const istd::IChangeable& data,
			const QString& filePath,
			ibase::IProgressManager* /*progressManagerPtr*/) const
{
	if (*m_autoCreatePathAttrPtr && !istd::CSystem::EnsurePathExists(QFileInfo(filePath).absolutePath())){
		SendErrorMessage(MI_FILE_NOT_EXIST, QStringLiteral("The directory of '%1' cannot be created").arg(filePath), s_messageSource);
	}

	const iprm::IParamsSet* paramsSetPtr = dynamic_cast<const iprm::IParamsSet*>(&data);
	if (!IsOperationSupported(&data, &filePath, QF_SAVE | QF_FILE, false) || (paramsSetPtr == nullptr)){
		return OS_FAILED;
	}

	// The set is not changed: the hierarchy has editable parameters because the same one is used for loading
	const CStoredParamTypes types = GetTypes();
	const CParamsSetHierarchy hierarchy(const_cast<iprm::IParamsSet&>(*paramsSetPtr), types);

	QStringList problems = hierarchy.GetProblems();
	CStoredParamsSet storedParamsSet;
	storedParamsSet.ReadFromHierarchy(hierarchy, problems);

	QString errorMessage;
	if (!CParamsSetSqliteFile(filePath).Write(storedParamsSet, errorMessage)){
		SendErrorMessage(MI_CANNOT_SAVE, QStringLiteral("Parameters cannot be saved to '%1': %2").arg(filePath, errorMessage), s_messageSource);

		return OS_FAILED;
	}

	LogProblems(filePath, problems);

	return OS_OK;
}


// private methods

CStoredParamTypes CSqliteParamsSetPersistenceComp::GetTypes() const
{
	// They have no state, only the schemas
	static const CStandardParamTypes standardTypes;

	CStoredParamTypes types;
	for (int index = 0; index < m_parameterTypesCompPtr.GetCount(); ++index){
		const IStoredParamType* typePtr = m_parameterTypesCompPtr[index];
		if (typePtr != nullptr){
			// The type belongs to its component
			types.AddType(CStoredParamTypes::TypePtr(typePtr, [](const IStoredParamType*){}));
		}
	}

	types.AddTypes(standardTypes);

	return types;
}


CStoredParamsSet::FormerPaths CSqliteParamsSetPersistenceComp::GetFormerPaths() const
{
	CStoredParamsSet::FormerPaths formerPaths;

	if (m_movedFromAttrPtr.GetCount() != m_movedToAttrPtr.GetCount()){
		SendErrorMessage(MI_CANNOT_LOAD, QStringLiteral("'MovedFrom' and 'MovedTo' must have the same number of paths, they are not used"), s_messageSource);

		return formerPaths;
	}

	for (int index = 0; index < m_movedToAttrPtr.GetCount(); ++index){
		formerPaths.insert(m_movedToAttrPtr[index], m_movedFromAttrPtr[index]);
	}

	return formerPaths;
}


void CSqliteParamsSetPersistenceComp::LogProblems(const QString& filePath, const QStringList& problems) const
{
	for (const QString& problem : problems){
		SendWarningMessage(0, QStringLiteral("Parameter file '%1', %2").arg(filePath, problem), s_messageSource);
	}
}


} // namespace imtdb


