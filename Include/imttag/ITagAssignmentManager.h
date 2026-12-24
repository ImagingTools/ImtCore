// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QMap>
#include <QtCore/QVector>

// ACF includes
#include <istd/IChangeable.h>


namespace imtbase
{
	class IObjectCollection;
	class IOperationContext;
}


namespace imttag
{


/**
	Manages assignments of tags to entities.

	Every mutating call is scoped by the tenant of the operation context: a tag must be
	a system tag or belong to that tenant, and every entity must be visible in that tenant.
	Entities shared with the tenant are visible only through a CTagOperationContext carrying the tenant filter of the request.
	Tags are never created implicitly. Each effective change is recorded as a tag event
	and announced with CF_ASSIGNMENTS_CHANGED.
	\ingroup imttag
*/
class ITagAssignmentManager: virtual public istd::IChangeable
{
public:
	enum ChangeFlags
	{
		/**
			Assignments changed. The change set carries the info keys
			"EntityType" (QByteArray), "TenantId" (QByteArray) and
			"Changes" (QVariantList of QVariantMap with "EntityId", "AddedTagIds", "RemovedTagIds").
		*/
		CF_ASSIGNMENTS_CHANGED = 0x7a61e1
	};

	struct EntityTagChange
	{
		QByteArray entityId;
		QByteArrayList addedTagIds;
		QByteArrayList removedTagIds;
	};

	typedef QVector<EntityTagChange> EntityTagChanges;

	/**
		Map of entity ID to the IDs of its active tags.
	*/
	typedef QMap<QByteArray, QByteArrayList> EntityTagIds;

	/**
		Add tags to entities, keeping the tags they already have.
	*/
	virtual bool AddTags(
				const QByteArray& entityType,
				const QByteArrayList& entityIds,
				const QByteArrayList& tagIds,
				const imtbase::IOperationContext* operationContextPtr,
				EntityTagChanges* changesPtr = nullptr,
				QString* errorMessagePtr = nullptr) = 0;

	/**
		Remove the given tags from entities.
	*/
	virtual bool RemoveTags(
				const QByteArray& entityType,
				const QByteArrayList& entityIds,
				const QByteArrayList& tagIds,
				const imtbase::IOperationContext* operationContextPtr,
				EntityTagChanges* changesPtr = nullptr,
				QString* errorMessagePtr = nullptr) = 0;

	/**
		Replace the whole tag set of an entity.
	*/
	virtual bool SetTags(
				const QByteArray& entityType,
				const QByteArray& entityId,
				const QByteArrayList& tagIds,
				const imtbase::IOperationContext* operationContextPtr,
				EntityTagChanges* changesPtr = nullptr,
				QString* errorMessagePtr = nullptr) = 0;

	/**
		Remove all tags from entities.
	*/
	virtual bool ClearTags(
				const QByteArray& entityType,
				const QByteArrayList& entityIds,
				const imtbase::IOperationContext* operationContextPtr,
				EntityTagChanges* changesPtr = nullptr,
				QString* errorMessagePtr = nullptr) = 0;

	/**
		Get the active tags of entities visible in the tenant of the operation context.
		Assignments of deleted tags are not returned.
	*/
	virtual EntityTagIds GetTagIds(
				const QByteArray& entityType,
				const QByteArrayList& entityIds,
				const imtbase::IOperationContext* operationContextPtr) const = 0;

	/**
		Get the number of entities each tag is assigned to.
		\param operationContextPtr	With a tenant only the entities of this tenant are counted: a system tag is used
									by every tenant and must not tell one of them about the others. All entities otherwise.
	*/
	virtual QMap<QByteArray, int> GetUsageCounts(
				const QByteArrayList& tagIds,
				const imtbase::IOperationContext* operationContextPtr = nullptr) const = 0;

	/**
		Get the types of the entities at least one of the tags is assigned to.
	*/
	virtual QByteArrayList GetTaggedEntityTypes(const QByteArrayList& tagIds) const = 0;

	/**
		Announce to the collections of the entity types that the tags of their entities changed
		without a call of this manager: a tag was renamed, recolored or removed together with its assignments.
	*/
	virtual void NotifyEntityTagsChanged(const QByteArrayList& entityTypes) const = 0;

	/**
		Check whether tags can be assigned to entities of the given type.
	*/
	virtual bool IsTaggableEntityType(const QByteArray& entityType) const = 0;

	/**
		Get the collection that stores entities of the given type.
	*/
	virtual const imtbase::IObjectCollection* GetEntityCollection(const QByteArray& entityType) const = 0;
};


} // namespace imttag


