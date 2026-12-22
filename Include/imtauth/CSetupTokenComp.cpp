// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauth/CSetupTokenComp.h>


// Qt includes
#include <QtCore/QCryptographicHash>
#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QMutexLocker>
#include <QtCore/QRandomGenerator>

#ifdef Q_OS_UNIX
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

// ImtCore includes
#include <imtauth/SecurityAudit.h>
#include <imtauth/imtauth.h>


namespace imtauth
{


namespace
{


const QByteArray s_tokenPrefix = QByteArrayLiteral("imt_stp_");
const int s_randomByteCount = 24;
// A token file is a single line; anything longer is not a token
const qint64 s_maxFileSize = 256;


bool IsWellFormedToken(const QByteArray& token)
{
	if (!token.startsWith(s_tokenPrefix) || token.size() != s_tokenPrefix.size() + s_randomByteCount * 4 / 3){
		return false;
	}

	for (int index = s_tokenPrefix.size(); index < token.size(); ++index){
		const char character = token.at(index);
		const bool isAllowed = (character >= 'A' && character <= 'Z') || (character >= 'a' && character <= 'z')
					|| (character >= '0' && character <= '9') || character == '-' || character == '_';
		if (!isAllowed){
			return false;
		}
	}

	return true;
}


} // anonymous namespace


// public methods

// reimplemented (ISetupTokenController)

bool CSetupTokenComp::EnsureSetupToken(QString* locationPtr) const
{
	const QString filePath = GetFilePath();
	if (locationPtr != nullptr){
		*locationPtr = filePath;
	}

	if (filePath.isEmpty()){
		SendErrorMessage(0, QStringLiteral("No file is set for the setup token: the administrator account cannot be created"), "CSetupTokenComp");

		return false;
	}

	QMutexLocker locker(&m_mutex);

	if (!ReadTokenFile(filePath).isEmpty()){
		return true;
	}

	if (!WriteTokenFile(filePath, CreateToken())){
		locker.unlock();
		SendErrorMessage(0, QStringLiteral("Unable to write the setup token to '%1'").arg(QDir::toNativeSeparators(filePath)), "CSetupTokenComp");

		return false;
	}

	locker.unlock();

	// The file is named, the token never
	SendInfoMessage(
				0,
				QStringLiteral("No administrator account exists. The setup token to create it was written to '%1'").arg(QDir::toNativeSeparators(filePath)),
				"CSetupTokenComp");
	ReportSecurityEvent(
				m_securityAuditLogCompPtr.GetPtr(),
				SecurityAuditEvents::s_setupTokenIssued,
				ISecurityAuditLog::O_SUCCESS,
				QByteArray(),
				s_superuserLogin,
				QDir::toNativeSeparators(filePath));

	return true;
}


bool CSetupTokenComp::CheckSetupToken(const QByteArray& token) const
{
	const QByteArray expectedToken = ReadSetupToken();
	if (expectedToken.isEmpty() || token.isEmpty()){
		return false;
	}

	return IsSameToken(token.trimmed(), expectedToken);
}


QByteArray CSetupTokenComp::ReadSetupToken() const
{
	const QString filePath = GetFilePath();
	if (filePath.isEmpty()){
		return QByteArray();
	}

	QMutexLocker locker(&m_mutex);

	return ReadTokenFile(filePath);
}


bool CSetupTokenComp::RemoveSetupToken() const
{
	const QString filePath = GetFilePath();
	if (filePath.isEmpty()){
		return true;
	}

	QMutexLocker locker(&m_mutex);

	if (!QFile::exists(filePath) || QFile::remove(filePath)){
		return true;
	}

	locker.unlock();
	SendErrorMessage(0, QStringLiteral("Unable to remove the used setup token '%1'").arg(QDir::toNativeSeparators(filePath)), "CSetupTokenComp");

	return false;
}


QByteArray CSetupTokenComp::CreateToken()
{
	QByteArray randomBytes(s_randomByteCount, Qt::Uninitialized);
	QRandomGenerator::system()->fillRange(reinterpret_cast<quint32*>(randomBytes.data()), s_randomByteCount / int(sizeof(quint32)));

	return s_tokenPrefix + randomBytes.toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals);
}


bool CSetupTokenComp::IsSameToken(const QByteArray& token, const QByteArray& expectedToken)
{
	// Hashes have one length, so the comparison takes the same time whatever the input
	const QByteArray tokenHash = QCryptographicHash::hash(token, QCryptographicHash::Sha256);
	const QByteArray expectedHash = QCryptographicHash::hash(expectedToken, QCryptographicHash::Sha256);

	unsigned char difference = 0;
	for (int index = 0; index < tokenHash.size(); ++index){
		difference |= static_cast<unsigned char>(tokenHash.at(index) ^ expectedHash.at(index));
	}

	return difference == 0 && !expectedToken.isEmpty();
}


// protected methods

// reimplemented (icomp::CComponentBase)

void CSetupTokenComp::OnComponentCreated()
{
	BaseClass::OnComponentCreated();

	if (!m_superuserProviderCompPtr.IsValid()){
		return;
	}

	// Only a known missing superuser issues the token; an unknown state (database not reachable) waits for the first request
	QString errorMessage;
	if (m_superuserProviderCompPtr->SuperuserExists(errorMessage) != ISuperuserProvider::ES_NOT_EXISTS){
		return;
	}

	// A token kept from an earlier start is named again; a new one is named when it is written
	if (!ReadSetupToken().isEmpty()){
		SendInfoMessage(
					0,
					QStringLiteral("No administrator account exists. The setup token to create it is in '%1'").arg(QDir::toNativeSeparators(GetFilePath())),
					"CSetupTokenComp");

		return;
	}

	EnsureSetupToken();
}


// private methods

QString CSetupTokenComp::GetFilePath() const
{
	if (m_fileNameParamCompPtr.IsValid()){
		const QString path = m_fileNameParamCompPtr->GetPath();
		if (!path.isEmpty()){
			return path;
		}
	}

	return m_filePathAttrPtr.IsValid() ? *m_filePathAttrPtr : QString();
}


QByteArray CSetupTokenComp::ReadTokenFile(const QString& filePath)
{
	QFile file(filePath);
	if (!file.exists() || file.size() > s_maxFileSize || !file.open(QIODevice::ReadOnly)){
		return QByteArray();
	}

#ifdef Q_OS_UNIX
	// A token that others could read proves nothing
	struct stat fileStatus;
	if (::fstat(file.handle(), &fileStatus) != 0 || (fileStatus.st_mode & (S_IRWXG | S_IRWXO)) != 0){
		return QByteArray();
	}
#endif

	const QByteArray token = file.readAll().trimmed();

	return IsWellFormedToken(token) ? token : QByteArray();
}


bool CSetupTokenComp::WriteTokenFile(const QString& filePath, const QByteArray& token)
{
	const QFileInfo fileInfo(filePath);
	if (!QDir().mkpath(fileInfo.absolutePath())){
		return false;
	}

	// A file that is not trusted (wider mode, malformed) is replaced, so it is created anew with the owner-only mode
	if (QFile::exists(filePath) && !QFile::remove(filePath)){
		return false;
	}

	const QByteArray content = token + '\n';

#ifdef Q_OS_UNIX
	// Created with its mode in one step, so the token is never readable by others, not even briefly
	const int descriptor = ::open(QFile::encodeName(filePath).constData(), O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, S_IRUSR | S_IWUSR);
	if (descriptor < 0){
		return false;
	}

	QFile file;
	if (!file.open(descriptor, QIODevice::WriteOnly, QFileDevice::AutoCloseHandle)){
		::close(descriptor);
		return false;
	}
#else
	// On Windows the ACL of the folder applies, so the folder must be protected
	QFile file(filePath);
	if (!file.open(QIODevice::WriteOnly | QIODevice::NewOnly)){
		return false;
	}

	if (!file.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner)){
		file.close();
		QFile::remove(filePath);
		return false;
	}
#endif

	const bool isWritten = file.write(content) == content.size() && file.flush();
	file.close();
	if (!isWritten){
		QFile::remove(filePath);
	}

	return isWritten;
}


} // namespace imtauth


