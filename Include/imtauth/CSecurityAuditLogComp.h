// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QDateTime>
#include <QtCore/QFile>
#include <QtCore/QMutex>

// ACF includes
#include <ilog/TLoggerCompWrap.h>
#include <ifile/IFileNameParam.h>
#include <iprm/IEnableableParam.h>

// ImtCore includes
#include <imtauth/IAuditLog.h>
#include <imtauth/ISecurityAuditLog.h>


namespace imtauth
{


class CAuditMessage;


/**
	Security audit trail written as JSON lines to its own file, separate from the application log.

	- The file is created readable and writable by the owner only (on Windows the folder ACL applies); on Unix an existing
	  file with a wider mode is restricted, and a line is not written if this fails.
	- It is rotated by size: when the next line would exceed MaxFileSize, the file becomes <name>.1, older files move
	  one number up and the oldest beyond MaxFileCount is removed. If the rotation fails, the line is not written and the
	  write error is reported, so the file does not grow without limit.
	- Each event is also sent to the application log (Log) and, on Unix, optionally to syslog (facility authpriv).
	- Tokens, JWTs and password hashes that slip into a text are masked; fields are cut to a fixed length.
	- Each event of an organization is also written to the audit log of the database (AuditLog) as a message of the log
	  type Security, so that it is shown in the audit log of the organization. An event without an organization is
	  kept in the file only.
	- Each event is also given to the notifier of the security officer (SecurityAlertNotifier), which has its own switch.
	- An administrator can switch the trail off (EnabledParam): the opt-out required by the CRA.

	\ingroup Authentication
*/
class CSecurityAuditLogComp:
			public ilog::CLoggerComponentBase,
			virtual public ISecurityAuditLog
{
public:
	typedef ilog::CLoggerComponentBase BaseClass;

	enum
	{
		MAX_FIELD_LENGTH = 256,
		MAX_DETAILS_LENGTH = 1024
	};

	I_BEGIN_COMPONENT(CSecurityAuditLogComp);
		I_REGISTER_INTERFACE(ISecurityAuditLog);
		I_ASSIGN(m_filePathAttrPtr, "FilePath", "Path of the audit file; FileNameParam takes precedence. Empty: no file", false, "");
		I_ASSIGN(m_fileNameParamCompPtr, "FileNameParam", "Path of the audit file, a setting of the server", false, "FileNameParam");
		I_ASSIGN(m_maxFileSizeAttrPtr, "MaxFileSize", "Size in bytes at which the audit file is rotated (at least 64 KiB)", true, 10 * 1024 * 1024);
		I_ASSIGN(m_maxFileCountAttrPtr, "MaxFileCount", "Number of rotated audit files kept besides the current one (retention)", true, 10);
		I_ASSIGN(m_enabledParamCompPtr, "EnabledParam", "Switches the audit trail on or off; on when not set", false, "EnabledParam");
		I_ASSIGN(m_forwardToLogAttrPtr, "ForwardToLog", "Also send each event to the application log", true, true);
		I_ASSIGN(m_useSyslogAttrPtr, "UseSyslog", "Also send each event to syslog (facility authpriv; Unix only)", true, false);
		I_ASSIGN(m_alertNotifierCompPtr, "SecurityAlertNotifier", "Gets every event, also with the trail switched off, and tells the security officer about signs of an attack", false, "SecurityAlertNotifier");
		I_ASSIGN(m_auditLogCompPtr, "AuditLog", "Audit log of the database each event is also written to, as the log type Security", false, "AuditLog");
	I_END_COMPONENT;

	CSecurityAuditLogComp();

	// reimplemented (ISecurityAuditLog)
	virtual void ReportSecurityEvent(const Event& event) const override;

	/**
		The JSON line of an event, with masked and shortened fields.
	*/
	static QByteArray CreateEventLine(const Event& event, const QDateTime& time);

	/**
		The message of an event in the audit log of the database: the log type Security, the category of its severity.
	*/
	static void CreateAuditMessage(const Event& event, const QDateTime& time, CAuditMessage& message);

	/**
		Text with tokens, JWTs and password hashes masked, control characters replaced and cut to a length.
	*/
	static QString SanitizeText(const QString& text, int maxLength);

protected:
	// reimplemented (icomp::CComponentBase)
	virtual void OnComponentDestroyed() override;

private:
	bool IsEnabled() const;
	QString GetFilePath() const;
	/**
		Append a line, rotating the file first if needed. Fails if the file cannot be rotated or protected.
	*/
	bool AppendLine(const QString& filePath, const QByteArray& line) const;
	/**
		Open the file for appending, created or restricted to be readable and writable by the owner only.
	*/
	static bool OpenOwnerOnly(QFile& file);
	/**
		\return \c false if a file could not be removed or renamed.
	*/
	bool RotateFiles(const QString& filePath) const;

	I_ATTR(QString, m_filePathAttrPtr);
	I_REF(ifile::IFileNameParam, m_fileNameParamCompPtr);
	I_ATTR(int, m_maxFileSizeAttrPtr);
	I_ATTR(int, m_maxFileCountAttrPtr);
	I_REF(iprm::IEnableableParam, m_enabledParamCompPtr);
	I_ATTR(bool, m_forwardToLogAttrPtr);
	I_ATTR(bool, m_useSyslogAttrPtr);
	I_REF(IAuditLog, m_auditLogCompPtr);
	I_REF(ISecurityAuditLog, m_alertNotifierCompPtr);

	mutable QMutex m_mutex;
	mutable bool m_isWriteErrorReported;
	mutable bool m_isSyslogOpen;
};


} // namespace imtauth


