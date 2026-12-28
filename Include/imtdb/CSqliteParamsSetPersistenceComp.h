// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ACF includes
#include <ifile/CFileSerializerCompBase.h>
#include <iprm/IParamsSet.h>

// ImtCore includes
#include <imtdb/StandardParamTypes.h>


namespace imtdb
{


/**
	Loads and saves a parameter set (iprm::IParamsSet) as a SQLite file: every parameter in a row of its own, with its type and the version
	of the type. It has no state, everything it needs is in the file and in the set. When a set is loaded and saved is decided by its user,
	e.g. ifile::CAutoPersistenceComp with this component as \c FileLoader.

	\par Values
	A parameter is a JSON value of its type (IStoredParamType), checked against the schema of the type when it is loaded and saved.
	A value of an older version is converted when it is loaded. A value that cannot be used (it does not match its schema, it was saved by a
	newer program, an option does not exist any more) concerns only this parameter: it keeps the value that it has, usually its default, and
	is reported in the log.

	\par Hierarchy
	A parameter object that is found at several places of the set is one row, owned by its first place and used by the other ones, see
	CParamsSetHierarchy. If a shared parameter becomes two parameters, both take the shared value. If two parameters become a shared one, it
	takes the value of the first one.

	\par Changes of a parameter set
	A parameter that is not in the file keeps the value that it has. A stored parameter that the set does not have is ignored.
	A parameter that got another ID or was moved to another set is found with \c MovedFrom and \c MovedTo.

	\par Saving
	The file has the set as it is then, and nothing else. It is written in one transaction: if this fails, an existing file stays as it was.
*/
class CSqliteParamsSetPersistenceComp: public ifile::CFileSerializerCompBase
{
public:
	typedef ifile::CFileSerializerCompBase BaseClass;

	I_BEGIN_COMPONENT(CSqliteParamsSetPersistenceComp);
		I_ASSIGN(m_autoCreatePathAttrPtr, "AutoCreatePath", "Create the directory of the file if it does not exist", true, false);
		I_ASSIGN_MULTI_0(m_movedFromAttrPtr, "MovedFrom", "Former paths of parameters that got another ID or another set, e.g. '/SmtpPort'", false);
		I_ASSIGN_MULTI_0(m_movedToAttrPtr, "MovedTo", "Present paths of these parameters, e.g. '/Mail/Port', in the same order", false);
		I_ASSIGN_MULTI_0(m_parameterTypesCompPtr, "ParameterTypes", "Additional types of parameters, used before the standard ones", false);
	I_END_COMPONENT;

	// reimplemented (ifile::IFilePersistence)
	virtual bool IsOperationSupported(
				const istd::IChangeable* dataObjectPtr,
				const QString* filePathPtr = nullptr,
				int flags = -1,
				bool beQuiet = true) const override;
	virtual OperationState LoadFromFile(
				istd::IChangeable& data,
				const QString& filePath = QString(),
				ibase::IProgressManager* progressManagerPtr = nullptr) const override;
	virtual OperationState SaveToFile(
				const istd::IChangeable& data,
				const QString& filePath = QString(),
				ibase::IProgressManager* progressManagerPtr = nullptr) const override;

private:
	StoredParamTypes GetTypes() const;

	/**
		Get the former paths of the moved parameters by their present ones.
	*/
	QHash<QString, QString> GetFormerPaths() const;

	void LogProblems(const QString& filePath, const QStringList& problems) const;

private:
	I_ATTR(bool, m_autoCreatePathAttrPtr);
	I_MULTIATTR(QString, m_movedFromAttrPtr);
	I_MULTIATTR(QString, m_movedToAttrPtr);
	I_MULTIREF(IStoredParamType, m_parameterTypesCompPtr);
};


} // namespace imtdb


