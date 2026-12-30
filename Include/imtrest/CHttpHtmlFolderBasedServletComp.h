// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QTextStream>

// ACF includes
#include <ifile/IFileNameParam.h>
#include <ilog/TLoggerCompWrap.h>

// ImtCore includes
#include <imthttp/IRequestServlet.h>


namespace imtrest
{


/**
 * \brief The CHttpHtmlFolderBasedHandlerComp class generates HTML-document with list of objects for all the files and directories in the directory
 */
class CHttpHtmlFolderBasedServletComp:
			public ilog::CLoggerComponentBase,
			virtual public imthttp::IRequestServlet
{
public:
	typedef ilog::CLoggerComponentBase BaseClass;

	CHttpHtmlFolderBasedServletComp();

	I_BEGIN_COMPONENT(CHttpHtmlFolderBasedServletComp);
		I_REGISTER_INTERFACE(imthttp::IRequestServlet);
		I_ASSIGN(m_commandIdAttrPtr, "CommandId", "List of command-ID used with corresponded handlers", true, "");
		I_ASSIGN(m_homeDirPathAttrPtr, "HomePath", "Home path", true, QDir::currentPath());
		I_ASSIGN(m_pathsProblemsAutoSolveAttrPtr, "AutoSolvePathsProblems", "If 'true' servelt'll automatically solve paths problems", true, true);
		I_ASSIGN(m_fileTemplatePathCompPtr, "FileTemplateHomePath", "FileTemplate based Home path\n Note: type is ignored only value matters \n Warning: overwrites HomePath!", false, "FileTemplatePath");
	I_END_COMPONENT

	QByteArray Generate(const QString& directoryPath, const QString& commandId = QString()) const;
	QByteArray GenerateSingleEntry(const QFileInfo& fileInfo, const QString& commandId = QString()) const;
	QByteArray GetMimeType(const QFileInfo& fileInfo) const;

	// reimplemented (imthttp::IRequestServlet)
	virtual bool IsCommandSupported(const QByteArray& commandId) const override;
	virtual imthttp::ConstResponsePtr ProcessRequest(const imthttp::IRequest& request, const QByteArray& subCommandId = QByteArray()) const override;

private:
	I_ATTR (QString, m_homeDirPathAttrPtr);
	I_ATTR (bool, m_pathsProblemsAutoSolveAttrPtr);
	I_REF(ifile::IFileNameParam, m_fileTemplatePathCompPtr);
	I_ATTR(QByteArray, m_commandIdAttrPtr);

	QByteArray m_beginOfMessage;
	QByteArray m_endOfMessage;
};


} // namespace imtrest


