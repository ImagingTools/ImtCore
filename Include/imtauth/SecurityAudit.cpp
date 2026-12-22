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
	UserAuditChanges changes{previousUser, currentUser, previousIsAdmin};
	changes.originalPermissions.insert(permissionsProductId, previousPermissions);
	return CreateUserChangeAuditEvents(previousUser, previousPermissions, currentUser, permissionsProductId,
				rolesProductIds, previousIsAdmin, actorId, changes);
}


QList<ISecurityAuditLog::Event> CreateUserChangeAuditEvents(
			const IUserInfo& previousUser,
			const QByteArrayList& previousPermissions,
			const IUserInfo& currentUser,
			const QByteArray& permissionsProductId,
			const QByteArrayList& rolesProductIds,
			bool previousIsAdmin,
			const QByteArray& actorId,
			UserAuditChanges& changes)
{
	QList<ISecurityAuditLog::Event> retVal;

	auto addEvent = [&](const QByteArray& eventId, const QString& details, const QByteArray& productId){
		ISecurityAuditLog::Event event;
		event.eventId = eventId;
		event.outcome = ISecurityAuditLog::O_SUCCESS;
		event.actorId = actorId;
		event.subjectId = changes.saved.GetId();
		event.productId = productId;
		event.details = details;
		retVal.append(event);
	};

	auto describeChange = [](const QString& name, const QByteArrayList& previous, const QByteArrayList& current,
				const QByteArrayList& original, const QByteArrayList& saved, QSet<QByteArray>& reported) -> QString {
		const QSet<QByteArray> previousSet(previous.cbegin(), previous.cend());
		const QSet<QByteArray> currentSet(current.cbegin(), current.cend());
		if (previousSet == currentSet){
			return QString();
		}

		const QSet<QByteArray> originalSet(original.cbegin(), original.cend());
		const QSet<QByteArray> savedSet(saved.cbegin(), saved.cend());
		const auto additions = ((currentSet - previousSet) & (savedSet - originalSet)) - reported;
		const auto removals = ((previousSet - currentSet) & (originalSet - savedSet)) - reported;
		if (additions.isEmpty() && removals.isEmpty()){
			return QString();
		}

		reported.unite(additions).unite(removals);
		QByteArrayList added = additions.values();
		QByteArrayList removed = removals.values();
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
	if (isNewUser && !changes.created && changes.original.GetId().isEmpty() && !changes.saved.GetId().isEmpty()){
		changes.created = true;
		addEvent(SecurityAuditEvents::s_userCreated, QStringLiteral("User editor"), firstProductId);
	}

	// A new password of an existing user, also the first local one: the hash and the change time differ
	// (a renewed hash of the same password keeps the time)
	if (!isNewUser && !changes.password && !changes.original.GetId().isEmpty()
				&& changes.original.GetPasswordHash() != changes.saved.GetPasswordHash()
				&& changes.original.GetPasswordChangedAt() != changes.saved.GetPasswordChangedAt()
				&& previousUser.GetPasswordHash() != currentUser.GetPasswordHash()
				&& previousUser.GetPasswordChangedAt() != currentUser.GetPasswordChangedAt()){
		changes.password = true;
		addEvent(SecurityAuditEvents::s_passwordReset, QStringLiteral("Set in the user editor"), firstProductId);
	}

	QStringList commonRightsChanges;
	if (!changes.admin && changes.originalAdmin != changes.saved.IsAdmin() && previousIsAdmin != currentUser.IsAdmin()){
		changes.admin = true;
		commonRightsChanges << (currentUser.IsAdmin() ? QStringLiteral("administrator flag set") : QStringLiteral("administrator flag removed"));
	}

	if (!changes.enabled && changes.original.IsEnabled() != changes.saved.IsEnabled() && previousUser.IsEnabled() != currentUser.IsEnabled()){
		changes.enabled = true;
		commonRightsChanges << (currentUser.IsEnabled() ? QStringLiteral("account enabled") : QStringLiteral("account disabled"));
	}

	const QString groupsChange = describeChange(QStringLiteral("groups"), previousUser.GetGroups(), currentUser.GetGroups(),
			changes.original.GetGroups(), changes.saved.GetGroups(), changes.groups);
	if (!groupsChange.isEmpty()){
		commonRightsChanges << groupsChange;
	}

	const QString permissionsChange = describeChange(QStringLiteral("permissions"), previousPermissions, currentUser.GetPermissions(permissionsProductId),
			changes.originalPermissions.value(permissionsProductId), changes.saved.GetPermissions(permissionsProductId), changes.permissions[permissionsProductId]);
	if (!permissionsChange.isEmpty()){
		commonRightsChanges << permissionsChange;
	}

	bool commonRightsReported = false;
	for (const QByteArray& rolesProductId : effectiveRolesProductIds){
		const QString rolesChange = describeChange(QStringLiteral("roles"), previousUser.GetRoles(rolesProductId), currentUser.GetRoles(rolesProductId),
				changes.original.GetRoles(rolesProductId), changes.saved.GetRoles(rolesProductId), changes.roles[rolesProductId]);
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

