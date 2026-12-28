// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QByteArrayList>
#include <QtCore/QHash>
#include <QtCore/QList>
#include <QtCore/QString>

// ACF includes
#include <istd/TNullableValue.h>

// ImtCore includes
#include <imtauth/IRole.h>
#include <imtauth/IRoleInfoProvider.h>
#include <imtauth/ITenantEntityBindingManager.h>
#include <imtauth/IUserGroupInfo.h>
#include <imtauth/IUserGroupInfoProvider.h>
#include <imtauth/IUserInfo.h>
#include <imtsdl/TElementList.h>

// Generated includes
#include <GeneratedFiles/imtauthsdl/SDL/1.0/CPP/Assignments.h>


namespace imtauthgql
{


/**
	Roles, groups, users and permissions linked to a user, group or role: the direct assignments
	and the inherited ones together with every path they are inherited through.
*/
class CAssignmentCollector
{
public:
	typedef imtsdl::TElementList<sdl::V1_0::imtauth::CAssignment> Assignments;

	enum StepKind
	{
		SK_GROUP,
		SK_PARENT_GROUP,
		SK_ROLE,
		SK_PARENT_ROLE,
		SK_DELEGATED_ROLE,
		SK_REQUIREMENT
	};

	struct Step
	{
		StepKind kind;
		QByteArray id;
		QString name;

		bool operator==(const Step& other) const
		{
			return (kind == other.kind) && (id == other.id);
		}
	};

	typedef QList<Step> Path;

	struct Item
	{
		QByteArray id;
		QString name;
		bool direct = false;
		QList<Path> sources;
	};

	struct Warning
	{
		QByteArray code;
		QByteArrayList ids;
		QString message;
	};

	/**
		Walk only the group roles, parent groups and parent roles bound to the tenant, as GetTenantUserRoles does.
		An empty tenant or no binding manager keeps everything.
	*/
	void SetTenantScope(imtauth::ITenantEntityBindingManager* bindingManagerPtr, const QByteArray& tenantId);

	/**
		Collect a user: the given roles (those not in \c directRoleIds are delegated) and the user's groups.
	*/
	void CollectUser(
				const imtauth::IUserInfo& userInfo,
				const imtauth::IPrincipal::RoleIds& roleIds,
				const imtauth::IPrincipal::RoleIds& directRoleIds,
				const QByteArray& productId);

	/**
		Collect a group: its members (only if \c collectUsers is set), its roles and the roles of its parent groups.
	*/
	void CollectGroup(const imtauth::IUserGroupInfo& group, const QByteArray& groupId, const QByteArray& productId, bool collectUsers = true);

	/**
		Collect a role: its own permissions and those of its parent roles.
	*/
	void CollectRole(const imtauth::IRole& role, const QByteArray& roleId, const imtauth::IRoleInfoProvider* roleProviderPtr);

	/**
		Fill roles, groups, permissions and accessWarnings of a user representation.
	*/
	template<class Representation>
	void FillUser(Representation& representation) const;

	/**
		Fill roles, users, parentGroups, permissions and accessWarnings of a group representation.
	*/
	template<class Representation>
	void FillGroup(Representation& representation) const;

	/**
		Fill parentRoles, permissions and accessWarnings of a role representation.
	*/
	template<class Representation>
	void FillRole(Representation& representation) const;

	/**
		Ids of the direct assignments, the only ones stored on update.
	*/
	static QByteArrayList GetDirectIds(const istd::TNullableValue<Assignments>& assignments);

	/**
		Direct assignments for the given ids, e.g. to send an update.
	*/
	static Assignments CreateDirectAssignments(const QByteArrayList& ids);

	/**
		Direct assignments of \a assignments with \a ids added (\a add is true) or removed.
	*/
	static Assignments ChangeDirectIds(const istd::TNullableValue<Assignments>& assignments, const QByteArrayList& ids, bool add);

	/**
		Add the permissions the listed ones require, transitively, each with every path it is required
		through, and name the permissions after the feature tree.
		\param requirements		Leaf permissions every permission requires directly.
		\param names			Display names of the permissions; others keep their names.
		\param availablePermissions	Permissions the organization may hold; empty sets no limit.
	*/
	static void AddRequiredPermissions(
				Assignments& permissions,
				const QHash<QByteArray, QByteArrayList>& requirements,
				const QHash<QByteArray, QString>& names,
				const QByteArrayList& availablePermissions);

private:
	static Assignments CreateAssignmentList(const QList<Item>& items);
	static QList<Item> CreateItemList(const Assignments& assignments);
	static sdl::V1_0::imtauth::AssignmentSourceKind GetSdlKind(StepKind kind);
	static StepKind GetStepKind(sdl::V1_0::imtauth::AssignmentSourceKind kind);
	imtsdl::TElementList<sdl::V1_0::imtauth::CAccessWarning> CreateAccessWarningList() const;

	static void AddItem(QList<Item>& items, const QByteArray& id, const QString& name, const Path& path);
	void AddWarning(const QByteArray& code, const QByteArrayList& ids, const QString& message);
	void AddPermissions(const QByteArrayList& permissionIds, const Path& path);
	void AddRole(
				const imtauth::IRoleInfoProvider* roleProviderPtr,
				const QByteArray& roleId,
				StepKind kind,
				const Path& path,
				QByteArrayList chain);
	void AddGroup(
				const imtauth::IUserGroupInfoProvider* groupProviderPtr,
				const QByteArray& groupId,
				StepKind kind,
				const QByteArray& productId,
				const Path& path,
				QByteArrayList chain);
	void AddGroupContents(
				const imtauth::IUserGroupInfo& group,
				const QByteArray& productId,
				const Path& groupPath,
				const QByteArrayList& chain,
				const imtauth::IUserGroupInfoProvider* fallbackGroupProviderPtr);
	/// The entities visible in the tenant, all at once
	QSet<QByteArray> SelectInTenantScope(const QByteArray& entityType, const QByteArrayList& entityIds) const;

private:
	imtauth::ITenantEntityBindingManager* m_bindingManagerPtr = nullptr;
	QByteArray m_tenantId;

	QList<Item> m_roles;
	QList<Item> m_groups;
	QList<Item> m_users;
	QList<Item> m_permissions;
	QList<Warning> m_warnings;

	// Names of the visited roles and groups, for readable warnings.
	QHash<QByteArray, QString> m_names;
};


// public template methods

template<class Representation>
void CAssignmentCollector::FillUser(Representation& representation) const
{
	representation.roles = CreateAssignmentList(m_roles);
	representation.groups = CreateAssignmentList(m_groups);
	representation.permissions = CreateAssignmentList(m_permissions);
	representation.accessWarnings = CreateAccessWarningList();
}


template<class Representation>
void CAssignmentCollector::FillGroup(Representation& representation) const
{
	representation.roles = CreateAssignmentList(m_roles);
	representation.users = CreateAssignmentList(m_users);
	representation.parentGroups = CreateAssignmentList(m_groups);
	representation.permissions = CreateAssignmentList(m_permissions);
	representation.accessWarnings = CreateAccessWarningList();
}


template<class Representation>
void CAssignmentCollector::FillRole(Representation& representation) const
{
	representation.parentRoles = CreateAssignmentList(m_roles);
	representation.permissions = CreateAssignmentList(m_permissions);
	representation.accessWarnings = CreateAccessWarningList();
}


} // namespace imtauthgql


