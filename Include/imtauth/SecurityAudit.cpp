// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauth/SecurityAudit.h>


// std includes
#include <algorithm>

// Qt includes
#include <QtCore/QSet>
#include <QtCore/QStringList>


namespace imtauth
{


ISecurityAuditLog::Severity GetSecurityEventSeverity(const ISecurityAuditLog::Event& event)
{
	if (event.severity != ISecurityAuditLog::S_DEFAULT){
		return event.severity;
	}

	if (event.eventId == SecurityAuditEvents::s_sessionEnded && event.details == SessionEndReasons::s_refreshTokenReuse){
		return ISecurityAuditLog::S_CRITICAL;
	}

	if (event.outcome == ISecurityAuditLog::O_FAILURE){
		return ISecurityAuditLog::S_WARNING;
	}

	// Successful, but protective or weakening the protection of an account
	if (event.eventId == SecurityAuditEvents::s_accountLocked || event.eventId == SecurityAuditEvents::s_secondFactorRemoved){
		return ISecurityAuditLog::S_WARNING;
	}

	return ISecurityAuditLog::S_INFO;
}


QList<ISecurityAuditLog::Event> CreateUserChangeAuditEvents(
			const IUserInfo& previousUser,
			const QByteArrayList& previousPermissions,
			const IUserInfo& currentUser,
			const QByteArray& permissionsProductId,
			const QByteArray& rolesProductId,
			const QByteArray& actorId)
{
	return CreateUserChangeAuditEvents(
				previousUser,
				previousPermissions,
				currentUser,
				permissionsProductId,
				QByteArrayList{rolesProductId},
				previousUser.IsAdmin(),
				actorId);
}


QList<ISecurityAuditLog::Event> CreateUserChangeAuditEvents(
			const IUserInfo& previousUser,
			const QByteArrayList& previousPermissions,
			const IUserInfo& currentUser,
			const QByteArray& permissionsProductId,
			const QByteArrayList& rolesProductIds,
			bool previousIsAdmin,
			const QByteArray& actorId)
{
	QList<ISecurityAuditLog::Event> retVal;

	auto addEvent = [&](const QByteArray& eventId, const QString& details, const QByteArray& productId){
		ISecurityAuditLog::Event event;
		event.eventId = eventId;
		event.outcome = ISecurityAuditLog::O_SUCCESS;
		event.actorId = actorId;
		event.subjectId = currentUser.GetId();
		event.productId = productId;
		event.details = details;
		retVal.append(event);
	};

	auto describeChange = [](const QString& name, const QByteArrayList& previous, const QByteArrayList& current) -> QString {
		const QSet<QByteArray> previousSet(previous.cbegin(), previous.cend());
		const QSet<QByteArray> currentSet(current.cbegin(), current.cend());
		if (previousSet == currentSet){
			return QString();
		}

		QByteArrayList added = (currentSet - previousSet).values();
		QByteArrayList removed = (previousSet - currentSet).values();
		std::sort(added.begin(), added.end());
		std::sort(removed.begin(), removed.end());

		QStringList parts;
		if (!added.isEmpty()){
			parts << QStringLiteral("added %1").arg(QString::fromUtf8(added.join(", ")));
		}
		if (!removed.isEmpty()){
			parts << QStringLiteral("removed %1").arg(QString::fromUtf8(removed.join(", ")));
		}

		return QStringLiteral("%1: %2").arg(name, parts.join("; "));
	};

	const QByteArrayList effectiveRolesProductIds = rolesProductIds.isEmpty() ? QByteArrayList{QByteArray()} : rolesProductIds;
	const QByteArray firstProductId = effectiveRolesProductIds.first();
	const bool isNewUser = previousUser.GetId().isEmpty();
	if (isNewUser){
		addEvent(SecurityAuditEvents::s_userCreated, QStringLiteral("User editor"), firstProductId);
	}

	// A new password of an existing user, also the first local one: the hash and the change time differ
	// (a renewed hash of the same password keeps the time)
	if (!isNewUser && previousUser.GetPasswordHash() != currentUser.GetPasswordHash()
				&& previousUser.GetPasswordChangedAt() != currentUser.GetPasswordChangedAt()){
		addEvent(SecurityAuditEvents::s_passwordReset, QStringLiteral("Set in the user editor"), firstProductId);
	}

	QStringList commonRightsChanges;
	if (previousIsAdmin != currentUser.IsAdmin()){
		commonRightsChanges << (currentUser.IsAdmin() ? QStringLiteral("administrator flag set") : QStringLiteral("administrator flag removed"));
	}

	if (previousUser.IsEnabled() != currentUser.IsEnabled()){
		commonRightsChanges << (currentUser.IsEnabled() ? QStringLiteral("account enabled") : QStringLiteral("account disabled"));
	}

	const QString groupsChange = describeChange(QStringLiteral("groups"), previousUser.GetGroups(), currentUser.GetGroups());
	if (!groupsChange.isEmpty()){
		commonRightsChanges << groupsChange;
	}

	const QString permissionsChange = describeChange(QStringLiteral("permissions"), previousPermissions, currentUser.GetPermissions(permissionsProductId));
	if (!permissionsChange.isEmpty()){
		commonRightsChanges << permissionsChange;
	}

	bool commonRightsReported = false;
	for (const QByteArray& rolesProductId : effectiveRolesProductIds){
		const QString rolesChange = describeChange(QStringLiteral("roles"), previousUser.GetRoles(rolesProductId), currentUser.GetRoles(rolesProductId));
		if (rolesChange.isEmpty() && (commonRightsReported || commonRightsChanges.isEmpty())){
			continue;
		}

		QStringList rightsChanges;
		if (!commonRightsReported){
			rightsChanges = commonRightsChanges;
			commonRightsReported = true;
		}
		if (!rolesChange.isEmpty()){
			rightsChanges << rolesChange;
		}

		if (!rightsChanges.isEmpty()){
			addEvent(SecurityAuditEvents::s_userRightsChanged, rightsChanges.join(QStringLiteral(" | ")), rolesProductId);
		}
	}

	if (!commonRightsReported && !commonRightsChanges.isEmpty()){
		addEvent(SecurityAuditEvents::s_userRightsChanged, commonRightsChanges.join(QStringLiteral(" | ")), firstProductId);
	}

	return retVal;
}


} // namespace imtauth

