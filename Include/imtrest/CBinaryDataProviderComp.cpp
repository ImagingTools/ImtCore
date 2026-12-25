// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtrest/CBinaryDataProviderComp.h>


// Qt includes
#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QRegularExpression>
#include <QtCore/QRegularExpressionMatch>


namespace imtrest
{


// reimplemented (imtbase::IBinaryDataProvider)

bool CBinaryDataProviderComp::GetData(
			QByteArray& data,
			const QByteArray& dataId,
			qint64 readFromPosition,
			qint64 readMaxLength) const
{
	if (readFromPosition < 0){
		return false;
	}

	QString homeDirPath;

	if (m_homeDirPathAttrPtr.IsValid()){
		homeDirPath = m_homeDirPathAttrPtr->GetPath();
	}

	if (m_fileTemplatePathCompPtr.IsValid() && m_fileTemplatePathCompPtr->GetPath().length()){
		homeDirPath = m_fileTemplatePathCompPtr->GetPath();
	}

	// Without a home the files would be taken from the root of the file system
	if (homeDirPath.isEmpty()){
		return false;
	}

	QString rootPath = QDir::cleanPath(QFileInfo(homeDirPath + '/').absoluteFilePath());
	if (!rootPath.endsWith('/')){
		rootPath.append('/');
	}

	QString workingFileName = QString::fromUtf8(dataId);
	if (*m_pathsProblemsAutoSolveAttrPtr){
		static const QRegularExpression regexp("(.\\/.)");
		const QRegularExpressionMatch pathSeparatorMatch = regexp.match(workingFileName);
		if (pathSeparatorMatch.hasMatch()){
			const qsizetype indexOfPathSeparator = pathSeparatorMatch.capturedStart() + 1;
			if (QFileInfo(rootPath + workingFileName.left(indexOfPathSeparator)).isFile()){
				workingFileName.remove(0, indexOfPathSeparator);
			}
		}
	}

	// The request names the path: after ".." is resolved, it must still lie in the home
	QString filePath = QDir::cleanPath(rootPath + workingFileName);
	if (!filePath.startsWith(rootPath) || QFileInfo(filePath).isDir()){
		return false;
	}

	QFile file(filePath);
	while (!file.open(QFile::ReadOnly)){
		// A missing file is looked for in the upper folders, up to the home
		const qsizetype folderEnd = filePath.lastIndexOf('/');
		if (folderEnd < rootPath.size()){
			return false;
		}

		const qsizetype upperFolderEnd = filePath.lastIndexOf('/', folderEnd - 1);
		filePath.remove(upperFolderEnd, folderEnd - upperFolderEnd);
		file.setFileName(filePath);
	}

	if (!file.seek(readFromPosition)){
		SendErrorMessage(0, QStringLiteral("Unable to seek in file. File: '%1', pos: %2").arg(filePath, QString::number(readFromPosition)));

		return false;
	}

	// The buffer is allocated for the whole length before the reading, so a length beyond the end of the file is cut
	const qint64 restLength = qMax<qint64>(0, file.size() - readFromPosition);
	data = file.read((readMaxLength < 0) ? restLength : qMin(readMaxLength, restLength));

	return true;
}


} // namespace imtrest


