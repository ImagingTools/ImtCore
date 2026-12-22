// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtfile/CFileTools.h>


// Qt includes
#include <QtCore/QCryptographicHash>
#include <QtCore/QDir>

#ifdef Q_OS_WIN
#include <QtCore/QElapsedTimer>
#include <QtCore/QThread>
#include <windows.h>
#else
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#endif


namespace imtfile
{
namespace
{


#ifdef Q_OS_WIN


/**
	The text of an error of the system for the log.
*/
QString GetErrorText(DWORD errorCode)
{
	LPWSTR textPtr = nullptr;
	const DWORD size = ::FormatMessageW(
				FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
				nullptr,
				errorCode,
				0,
				reinterpret_cast<LPWSTR>(&textPtr),
				0,
				nullptr);

	QString retVal = (size > 0) ? QString::fromWCharArray(textPtr, int(size)).trimmed() : QString();

	::LocalFree(textPtr);

	return QStringLiteral("%1 (error %2)").arg(retVal).arg(errorCode);
}


#endif


} // namespace


// public static methods

bool CFileTools::OpenRegularFile(const QString& filePath, QFile& file)
{
#ifdef Q_OS_WIN
	// A folder, a junction or a link is not opened. Pipes and devices are not in the folders: what is opened is a file of the disk,
	// a device would be sequential
	const std::wstring nativePath = QDir::toNativeSeparators(filePath).toStdWString();
	const DWORD attributes = ::GetFileAttributesW(nativePath.c_str());
	if ((attributes == INVALID_FILE_ATTRIBUTES) || ((attributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)) != 0)){
		return false;
	}

	file.setFileName(filePath);
	if (!file.open(QIODevice::ReadOnly)){
		return false;
	}

	if (file.isSequential()){
		file.close();

		return false;
	}

	return true;
#else
	// Opened without waiting (a FIFO without a writer would wait), the opened file itself is checked
	const int fileHandle = ::open(QFile::encodeName(filePath).constData(), O_RDONLY | O_NONBLOCK | O_NOFOLLOW | O_CLOEXEC);
	if (fileHandle < 0){
		return false;
	}

	struct stat info;
	if ((::fstat(fileHandle, &info) != 0) || !S_ISREG(info.st_mode) || !file.open(fileHandle, QIODevice::ReadOnly, QFileDevice::AutoCloseHandle)){
		::close(fileHandle);

		return false;
	}

	return true;
#endif
}


QByteArray CFileTools::GetFileDigest(const QString& filePath)
{
	QFile file;
	if (!OpenRegularFile(filePath, file)){
		return {};
	}

	QCryptographicHash hash(QCryptographicHash::Sha256);
	if (!hash.addData(&file)){
		return {};
	}

	return hash.result();
}


bool CFileTools::ReplaceFileAtomically(const QString& sourcePath, const QString& targetPath, QString& errorMessage)
{
#ifdef Q_OS_WIN
	const qint64 maxWaitMs = 1000;
	const unsigned long retryDelayMs = 20;

	const std::wstring nativeSourcePath = QDir::toNativeSeparators(sourcePath).toStdWString();
	const std::wstring nativeTargetPath = QDir::toNativeSeparators(targetPath).toStdWString();

	QElapsedTimer timer;
	timer.start();
	while (true){
		if (::MoveFileExW(nativeSourcePath.c_str(), nativeTargetPath.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0){
			return true;
		}

		const DWORD errorCode = ::GetLastError();
		const bool isBusy = (errorCode == ERROR_ACCESS_DENIED) || (errorCode == ERROR_SHARING_VIOLATION) || (errorCode == ERROR_LOCK_VIOLATION);
		if (!isBusy || (timer.elapsed() >= maxWaitMs)){
			errorMessage = QStringLiteral("The file '%1' cannot be replaced: %2").arg(targetPath, GetErrorText(errorCode));

			return false;
		}

		QThread::msleep(retryDelayMs);
	}
#else
	// The file that other programs have open is replaced as well
	if (::rename(QFile::encodeName(sourcePath).constData(), QFile::encodeName(targetPath).constData()) != 0){
		const int errorCode = errno;

		errorMessage = QStringLiteral("The file '%1' cannot be replaced: %2 (error %3)").arg(targetPath, QString::fromLocal8Bit(std::strerror(errorCode))).arg(errorCode);

		return false;
	}

	return true;
#endif
}


} // namespace imtfile


