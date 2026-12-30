// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QString>
#include <QtCore/QDir>

// ACF includes
#include <ilog/TLoggerCompWrap.h>
#include <ifile/IFileNameParam.h>
#include <ifile/IRelativeFilePath.h>

// ImtCore includes
#include <imtbase/IBinaryDataProvider.h>


namespace imtrest
{


/**
	This component provides file from disc, resources or memory.
	Only files inside of the home directory are provided; without a home directory there are none.
	A missing file is looked for in the upper folders of its path, up to the home directory.
 */
class CBinaryDataProviderComp: public imtbase::IBinaryDataProvider, public ilog::CLoggerComponentBase
{
public:
	typedef ilog::CLoggerComponentBase BaseClass;

	I_BEGIN_COMPONENT(CBinaryDataProviderComp);
		I_REGISTER_INTERFACE(imtbase::IBinaryDataProvider);
		I_ASSIGN(m_homeDirPathAttrPtr, "HomePath", "Home path", false, "HomePath");
		I_ASSIGN(m_pathsProblemsAutoSolveAttrPtr, "AutoSolvePathsProblems", "If 'true' servelt'll automatically solve paths problems", true, true);
		I_ASSIGN(m_fileTemplatePathCompPtr, "FileTemplateHomePath", "FileTemplate based Home path\n Note: type is ignored only value matters \n Warning: overwrites HomePath!", false, "FileTemplatePath");
	I_END_COMPONENT

	// reimplemented (imtbase::IBinaryDataProvider)
	virtual bool GetData(
				QByteArray& data,
				const QByteArray& dataId,
				qint64 readFromPosition = 0,
				qint64 readMaxLength = -1) const override;

protected:
	I_REF (ifile::IRelativeFilePath, m_homeDirPathAttrPtr);
	I_ATTR (bool, m_pathsProblemsAutoSolveAttrPtr);
	I_REF(ifile::IFileNameParam, m_fileTemplatePathCompPtr);
};


} // namespace imtrest


