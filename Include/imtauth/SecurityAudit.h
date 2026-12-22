// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QList>
#include <QtCore/QHash>
#include <QtCore/QSet>

// ImtCore includes
#include <imtauth/ISecurityAuditLog.h>
#include <imtauth/IUserInfo.h>


namespace imtauth
{


/**
	IDs of the security audit events.
*/
namespace SecurityAuditEvents
{

/// A password was checked: success or failure (every sign-in and every check of an old password)
static const inline QByteArray s_passwordVerification = QByteArrayLiteral("PasswordVerification");
/// A sign-in was refused after the password check: locked, disabled, expired password
static const inline QByteArray s_signInDenied = QByteArrayLiteral("SignInDenied");
/// A sign-in succeeded and a session was started
static const inline QByteArray s_signIn = QByteArrayLiteral("SignIn");
/// A session was ended by the user
static const inline QByteArray s_signOut = QByteArrayLiteral("SignOut");
static const inline QByteArray s_accountLocked = QByteArrayLiteral("AccountLocked");
static const inline QByteArray s_accountUnlocked = QByteArrayLiteral("AccountUnlocked");
static const inline QByteArray s_tokenIssued = QByteArrayLiteral("TokenIssued");
static const inline QByteArray s_tokenRevoked = QByteArrayLiteral("TokenRevoked");
/// A user changed his own password
static const inline QByteArray s_passwordChanged = QByteArrayLiteral("PasswordChanged");
/// A password was set for a user by an administrator or by an account recovery
static const inline QByteArray s_passwordReset = QByteArrayLiteral("PasswordReset");
static const inline QByteArray s_userCreated = QByteArrayLiteral("UserCreated");
/// Administrator flag, roles, groups, permissions or account state of a user changed
static const inline QByteArray s_userRightsChanged = QByteArrayLiteral("UserRightsChanged");
static const inline QByteArray s_configurationChanged = QByteArrayLiteral("ConfigurationChanged");
/// A code of the second factor was checked: a wrong one (failure) or a used recovery code (success)
static const inline QByteArray s_secondFactorVerification = QByteArrayLiteral("SecondFactorVerification");
static const inline QByteArray s_secondFactorEnrolled = QByteArrayLiteral("SecondFactorEnrolled");
/// The second factor was removed by its user or reset by an administrator
static const inline QByteArray s_secondFactorRemoved = QByteArrayLiteral("SecondFactorRemoved");
static const inline QByteArray s_recoveryCodesRenewed = QByteArrayLiteral("RecoveryCodesRenewed");
/// A session ended otherwise than by its own sign-out; the reason is the details, one of SessionEndReasons
static const inline QByteArray s_sessionEnded = QByteArrayLiteral("SessionEnded");
/// The server has no superuser yet, so the first one can be created; reported once until it exists
static const inline QByteArray s_setupRequired = QByteArrayLiteral("SetupRequired");
/// The superuser was to be created at setup: a refused attempt is a failure (success is UserCreated)
static const inline QByteArray s_superuserSetup = QByteArrayLiteral("SuperuserSetup");
/// A setup token was written for the creation of the superuser; the details name the file, never the token
static const inline QByteArray s_setupTokenIssued = QByteArrayLiteral("SetupTokenIssued");

} // namespace SecurityAuditEvents


/**
	Reasons of SecurityAuditEvents::s_sessionEnded, written as its details.
*/
namespace SessionEndReasons
{

/// The session was not refreshed within its lifetime
static const inline QString s_expired = QStringLiteral("Expired");
/// Removed through RemoveSession: by its user from another client, or by the superuser
static const inline QString s_removed = QStringLiteral("Removed");
/// A refresh was refused because the password has expired or must be changed
static const inline QString s_passwordExpired = QStringLiteral("PasswordExpired");
/// A refresh token was used again after its successor had been used: a copy of it is held by somebody else
static const inline QString s_refreshTokenReuse = QStringLiteral("RefreshTokenReuse");

} // namespace SessionEndReasons


/**
	Severity of an event: the one it was reported with, otherwise taken from the event and its outcome.
	A failure is a warning, a success is information, except a lockout and the removal of a second factor, which are
	warnings, and the reuse of a refresh token, which is critical.
*/
ISecurityAuditLog::Severity GetSecurityEventSeverity(const ISecurityAuditLog::Event& event);


/**
	Report a security event if an audit log is set.
	\param tenantId	Organization the event happened in; empty for an event of a user or of the server.
*/
inline void ReportSecurityEvent(
			const ISecurityAuditLog* auditLogPtr,
			const QByteArray& eventId,
			ISecurityAuditLog::Outcome outcome,
			const QByteArray& actorId,
			const QByteArray& subjectId,
			const QString& details = QString(),
			const QByteArray& productId = QByteArray(),
			ISecurityAuditLog::Severity severity = ISecurityAuditLog::S_DEFAULT,
			const QByteArray& tenantId = QByteArray())
{
	if (auditLogPtr == nullptr){
		return;
	}

	ISecurityAuditLog::Event event;
	event.eventId = eventId;
	event.outcome = outcome;
	event.severity = severity;
	event.actorId = actorId;
	event.subjectId = subjectId;
	event.productId = productId;
	event.details = details;
	event.tenantId = tenantId;

	auditLogPtr->ReportSecurityEvent(event);
}


/**
	Security events of a change of a user: a created user, a new password set for him, changed rights (administrator
	flag, account state, groups, roles of a product, permissions of a product). The events name added and removed IDs,
	never a password or a hash.

	\param previousPermissions	Permissions of the user before the change, for permissionsProductId.
	\param actorId				Who made the change.
*/
QList<ISecurityAuditLog::Event> CreateUserChangeAuditEvents(
			const IUserInfo& previousUser,
			const QByteArrayList& previousPermissions,
			const IUserInfo& currentUser,
			const QByteArray& permissionsProductId,
			const QByteArray& rolesProductId,
			const QByteArray& actorId);

QList<ISecurityAuditLog::Event> CreateUserChangeAuditEvents(
			const IUserInfo& previousUser,
			const QByteArrayList& previousPermissions,
			const IUserInfo& currentUser,
			const QByteArray& permissionsProductId,
			const QByteArrayList& rolesProductIds,
			bool previousIsAdmin,
			const QByteArray& actorId);


// Shared by the edits of a single save, visited newest first. Each surviving change belongs to its last editor.
struct UserAuditChanges
{
	UserAuditChanges(const IUserInfo& initialUser, const IUserInfo& savedUser, bool initialAdmin)
		:original(initialUser),
		saved(savedUser),
		originalAdmin(initialAdmin)
	{
	}

	const IUserInfo& original;
	const IUserInfo& saved;
	bool originalAdmin;
	QHash<QByteArray, QByteArrayList> originalPermissions;
	QSet<QByteArray> groups;
	QHash<QByteArray, QSet<QByteArray>> permissions;
	QHash<QByteArray, QSet<QByteArray>> roles;
	bool admin = false;
	bool enabled = false;
	bool password = false;
	bool created = false;
};

QList<ISecurityAuditLog::Event> CreateUserChangeAuditEvents(
			const IUserInfo& previousUser,
			const QByteArrayList& previousPermissions,
			const IUserInfo& currentUser,
			const QByteArray& permissionsProductId,
			const QByteArrayList& rolesProductIds,
			bool previousIsAdmin,
			const QByteArray& actorId,
			UserAuditChanges& changes);


} // namespace imtauth

