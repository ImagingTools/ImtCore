// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QList>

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

} // namespace SecurityAuditEvents


/**
	Report a security event if an audit log is set.
*/
inline void ReportSecurityEvent(
			const ISecurityAuditLog* auditLogPtr,
			const QByteArray& eventId,
			ISecurityAuditLog::Outcome outcome,
			const QByteArray& actorId,
			const QByteArray& subjectId,
			const QString& details = QString(),
			const QByteArray& productId = QByteArray())
{
	if (auditLogPtr == nullptr){
		return;
	}

	ISecurityAuditLog::Event event;
	event.eventId = eventId;
	event.outcome = outcome;
	event.actorId = actorId;
	event.subjectId = subjectId;
	event.productId = productId;
	event.details = details;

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


} // namespace imtauth

