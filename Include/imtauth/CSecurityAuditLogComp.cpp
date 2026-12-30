// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauth/CSecurityAuditLogComp.h>


// Qt includes
#include <QtCore/QDateTime>
#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QRegularExpression>

// ImtCore includes
#include <imtauth/CAuditMessage.h>
#include <imtauth/SecurityAudit.h>

#ifdef Q_OS_UNIX
#include <fcntl.h>
#include <sys/stat.h>
#include <syslog.h>
#include <unistd.h>
#endif


namespace imtauth
{


namespace
{


const int s_minFileSize = 64 * 1024;


QString OutcomeName(ISecurityAuditLog::Outcome outcome)
{
	return (outcome == ISecurityAuditLog::O_SUCCESS) ? QStringLiteral("success") : QStringLiteral("failure");
}


QString SeverityName(ISecurityAuditLog::Severity severity)
{
	switch (severity){
	case ISecurityAuditLog::S_CRITICAL:
		return QStringLiteral("critical");
	case ISecurityAuditLog::S_WARNING:
		return QStringLiteral("warning");
	default:
		return QStringLiteral("info");
	}
}


} // anonymous namespace


// public methods

CSecurityAuditLogComp::CSecurityAuditLogComp()
	:m_isWriteErrorReported(false),
	m_isSyslogOpen(false)
{
}


// reimplemented (ISecurityAuditLog)

void CSecurityAuditLogComp::ReportSecurityEvent(const Event& event) const
{
	// The opt-out is for the trail only: whoever has another audit in place may still want the alerts
	if (m_alertNotifierCompPtr.IsValid()){
		m_alertNotifierCompPtr->ReportSecurityEvent(event);
	}

	if (!IsEnabled()){
		return;
	}

	const QDateTime time = QDateTime::currentDateTimeUtc();
	const QByteArray line = CreateEventLine(event, time);
	const Severity severity = GetSecurityEventSeverity(event);

	QMutexLocker locker(&m_mutex);

	const QString filePath = GetFilePath();
	if (!filePath.isEmpty()){
		if (AppendLine(filePath, line)){
			m_isWriteErrorReported = false;
		}
		else if (!m_isWriteErrorReported){
			// Reported once per failure period, so a full disk does not flood the application log
			m_isWriteErrorReported = true;
			locker.unlock();
			SendErrorMessage(0, QStringLiteral("Unable to write or rotate the security audit file '%1'").arg(filePath), "CSecurityAuditLogComp");
			locker.relock();
		}
	}

#ifdef Q_OS_UNIX
	if (*m_useSyslogAttrPtr){
		if (!m_isSyslogOpen){
			openlog("imtcore-audit", LOG_PID, LOG_AUTHPRIV);
			m_isSyslogOpen = true;
		}

		const int priority = (severity == S_CRITICAL) ? LOG_CRIT : ((severity == S_WARNING) ? LOG_WARNING : LOG_NOTICE);
		syslog(priority, "%s", line.constData());
	}
#endif

	locker.unlock();

	// An event without an organization, such as a refused sign-in, is kept in the file: no organization reads it
	if (m_auditLogCompPtr.IsValid() && !event.tenantId.isEmpty()){
		CAuditMessage message;
		CreateAuditMessage(event, time, message);
		m_auditLogCompPtr->AddAuditMessage(message);
	}

	if (*m_forwardToLogAttrPtr){
		const QString message = QStringLiteral("Security audit: %1").arg(QString::fromUtf8(line));
		if (severity == S_CRITICAL){
			SendCriticalMessage(0, message, "SecurityAudit");
		}
		else if (severity == S_WARNING){
			SendWarningMessage(0, message, "SecurityAudit");
		}
		else{
			SendInfoMessage(0, message, "SecurityAudit");
		}
	}
}


QByteArray CSecurityAuditLogComp::CreateEventLine(const Event& event, const QDateTime& time)
{
	QJsonObject object;
	object.insert(QStringLiteral("time"), time.toUTC().toString(Qt::ISODateWithMs));
	object.insert(QStringLiteral("event"), SanitizeText(QString::fromUtf8(event.eventId), MAX_FIELD_LENGTH));
	object.insert(QStringLiteral("outcome"), OutcomeName(event.outcome));
	object.insert(QStringLiteral("severity"), SeverityName(GetSecurityEventSeverity(event)));
	if (!event.actorId.isEmpty()){
		object.insert(QStringLiteral("actor"), SanitizeText(QString::fromUtf8(event.actorId), MAX_FIELD_LENGTH));
	}

	if (!event.subjectId.isEmpty()){
		object.insert(QStringLiteral("subject"), SanitizeText(QString::fromUtf8(event.subjectId), MAX_FIELD_LENGTH));
	}

	if (!event.productId.isEmpty()){
		object.insert(QStringLiteral("product"), SanitizeText(QString::fromUtf8(event.productId), MAX_FIELD_LENGTH));
	}

	if (!event.tenantId.isEmpty()){
		object.insert(QStringLiteral("tenant"), SanitizeText(QString::fromUtf8(event.tenantId), MAX_FIELD_LENGTH));
	}

	if (!event.details.isEmpty()){
		object.insert(QStringLiteral("details"), SanitizeText(event.details, MAX_DETAILS_LENGTH));
	}

	return QJsonDocument(object).toJson(QJsonDocument::Compact);
}


void CSecurityAuditLogComp::CreateAuditMessage(const Event& event, const QDateTime& time, CAuditMessage& message)
{
	istd::IInformationProvider::InformationCategory category = istd::IInformationProvider::IC_INFO;
	const Severity severity = GetSecurityEventSeverity(event);
	if (severity == S_CRITICAL){
		category = istd::IInformationProvider::IC_CRITICAL;
	}
	else if (severity == S_WARNING){
		category = istd::IInformationProvider::IC_WARNING;
	}

	message.SetMessageValues(category, 0, SanitizeText(event.details, MAX_DETAILS_LENGTH), QStringLiteral("SecurityAudit"), 0, &time);
	message.SetLogTypeId(AuditLogTypes::s_security);
	message.SetEventId(event.eventId);
	message.SetFailure(event.outcome == O_FAILURE);
	message.SetActorId(event.actorId);
	message.SetSubjectId(event.subjectId);
	message.SetProductId(event.productId);
	message.SetTenantId(event.tenantId);
}


QString CSecurityAuditLogComp::SanitizeText(const QString& text, int maxLength)
{
	static const QRegularExpression s_tokenExpression(QStringLiteral("imt_(pat|ort|srv|stp)_[A-Za-z0-9._~+/=-]+"));
	static const QRegularExpression s_jwtExpression(QStringLiteral("eyJ[A-Za-z0-9_-]+\\.[A-Za-z0-9_-]+\\.[A-Za-z0-9_-]*"));
	static const QRegularExpression s_bearerExpression(QStringLiteral("(?i)bearer\\s+\\S+"));
	static const QRegularExpression s_kdfHashExpression(QStringLiteral("\\$pbkdf2-[A-Za-z0-9]+\\$[^\\s\"]*"));
	static const QRegularExpression s_hexHashExpression(QStringLiteral("\\b[0-9a-fA-F]{32,}\\b"));

	QString retVal = text;
	retVal.replace(s_tokenExpression, QStringLiteral("imt_\\1_***"));
	retVal.replace(s_jwtExpression, QStringLiteral("[jwt]"));
	retVal.replace(s_bearerExpression, QStringLiteral("Bearer ***"));
	retVal.replace(s_kdfHashExpression, QStringLiteral("[hash]"));
	retVal.replace(s_hexHashExpression, QStringLiteral("[hash]"));

	for (QChar& character : retVal){
		if (character.category() == QChar::Other_Control){
			character = QLatin1Char(' ');
		}
	}

	if (retVal.size() > maxLength){
		retVal = retVal.left(maxLength) + QStringLiteral("…");
	}

	return retVal;
}


// protected methods

// reimplemented (icomp::CComponentBase)

void CSecurityAuditLogComp::OnComponentDestroyed()
{
#ifdef Q_OS_UNIX
	if (m_isSyslogOpen){
		closelog();
		m_isSyslogOpen = false;
	}
#endif

	BaseClass::OnComponentDestroyed();
}


// private methods

bool CSecurityAuditLogComp::IsEnabled() const
{
	return !m_enabledParamCompPtr.IsValid() || m_enabledParamCompPtr->IsEnabled();
}


QString CSecurityAuditLogComp::GetFilePath() const
{
	if (m_fileNameParamCompPtr.IsValid()){
		const QString path = m_fileNameParamCompPtr->GetPath();
		if (!path.isEmpty()){
			return path;
		}
	}

	// Without a path set in the composition there is no file
	return m_filePathAttrPtr.IsValid() ? *m_filePathAttrPtr : QString();
}


bool CSecurityAuditLogComp::AppendLine(const QString& filePath, const QByteArray& line) const
{
	const QFileInfo fileInfo(filePath);
	if (!QDir().mkpath(fileInfo.absolutePath())){
		return false;
	}

	const qint64 maxFileSize = qMax(*m_maxFileSizeAttrPtr, s_minFileSize);
	if (fileInfo.exists() && fileInfo.size() + line.size() + 1 > maxFileSize){
		// Without rotation the file would grow without limit
		if (!RotateFiles(filePath)){
			return false;
		}
	}

	QFile file(filePath);
	if (!OpenOwnerOnly(file)){
		return false;
	}

	const bool isWritten = file.write(line + '\n') == line.size() + 1;

	return file.flush() && isWritten;
}


bool CSecurityAuditLogComp::OpenOwnerOnly(QFile& file)
{
	// Owner only: the trail names accounts and must not be readable or alterable by other local users
#ifdef Q_OS_UNIX
	// Created with its mode in one step, so the file is never readable by others, not even briefly
	const int descriptor = ::open(QFile::encodeName(file.fileName()).constData(), O_WRONLY | O_CREAT | O_APPEND | O_CLOEXEC, S_IRUSR | S_IWUSR);
	if (descriptor < 0){
		return false;
	}

	// An existing file with a wider mode is restricted too
	struct stat fileStatus;
	if (::fstat(descriptor, &fileStatus) != 0){
		::close(descriptor);
		return false;
	}

	if ((fileStatus.st_mode & (S_IRWXG | S_IRWXO)) != 0 && ::fchmod(descriptor, S_IRUSR | S_IWUSR) != 0){
		::close(descriptor);
		return false;
	}

	if (!file.open(descriptor, QIODevice::WriteOnly | QIODevice::Append, QFileDevice::AutoCloseHandle)){
		::close(descriptor);
		return false;
	}

	return true;
#else
	if (!file.open(QIODevice::WriteOnly | QIODevice::Append)){
		return false;
	}

	if (!file.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner)){
		file.close();
		return false;
	}

	return true;
#endif
}


bool CSecurityAuditLogComp::RotateFiles(const QString& filePath) const
{
	const int maxFileCount = qMax(*m_maxFileCountAttrPtr, 1);

	QFile currentFile(filePath);
	if (!OpenOwnerOnly(currentFile)){
		return false;
	}
	currentFile.close();

	const QString oldestFilePath = QStringLiteral("%1.%2").arg(filePath).arg(maxFileCount);
	if (QFile::exists(oldestFilePath) && !QFile::remove(oldestFilePath)){
		return false;
	}

	for (int index = maxFileCount - 1; index >= 1; --index){
		const QString source = QStringLiteral("%1.%2").arg(filePath).arg(index);
		if (QFile::exists(source)){
			QFile archivedFile(source);
			if (!OpenOwnerOnly(archivedFile)){
				return false;
			}
			archivedFile.close();

			if (!QFile::rename(source, QStringLiteral("%1.%2").arg(filePath).arg(index + 1))){
				return false;
			}
		}
	}

	return QFile::rename(filePath, filePath + QStringLiteral(".1"));
}


} // namespace imtauth
