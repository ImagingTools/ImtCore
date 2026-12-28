// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// STL includes
#include <atomic>
#include <functional>

// Qt includes
#include <QtCore/QMap>
#include <QtCore/QMutex>
#include <QtCore/QSet>

// ACF includes
#include <icomp/CComponentBase.h>

// ImtCore includes
#include <imtbase/CObjectCollectionBase.h>
#include <imtbase/IComplexCollectionFilter.h>
#include <imtbase/TFilterableCollectionWrap.h>
#include <imtauth/ITenantEntityBindingManager.h>
#include <imtauth/ITenantRelationshipProvider.h>


/**
	In-memory collection of the organization data that selects like the SQL collections do:
	a field filter of the "ComplexFilter" parameter (and the "ParentTenantId" parameter) is applied to the column of the same name,
	FO_CONTAINS ignores the case like ILIKE.
	It counts the loaded documents, so a test sees whether a lookup reads only its candidates.
*/
class CTestCollectionComp:
			public icomp::CComponentBase,
			public imtbase::TFilterableCollectionWrap<imtbase::CObjectCollectionBase>
{
public:
	typedef icomp::CComponentBase BaseClass;
	typedef imtbase::TFilterableCollectionWrap<imtbase::CObjectCollectionBase> BaseClass2;

	I_BEGIN_COMPONENT(CTestCollectionComp);
		I_REGISTER_INTERFACE(imtbase::IObjectCollection);
		I_REGISTER_INTERFACE(imtbase::IObjectCollectionInfo);
		I_REGISTER_INTERFACE(imtbase::ICollectionInfo);
	I_END_COMPONENT;

	/**
		Insert a copy of the object under the given id.
	*/
	QByteArray AddObject(const QByteArray& typeId, const istd::IChangeable& object, const QByteArray& objectId);

	/**
		A collection of another kind ignores the field filters and returns every id.
	*/
	void SetFilterSupported(bool isSupported);

	/**
		Columns of the UUID type: like PostgreSQL, a selection comparing one with another value fails and returns nothing.
	*/
	void SetUuidFieldIds(const QSet<QByteArray>& fieldIds);

	int GetLoadCount() const;
	void ResetLoadCount();

	/**
		Number of the selections made without any field filter, i.e. reading every id.
	*/
	int GetUnfilteredSelectionCount() const;

	/**
		Number of the selections of ids made since the last ResetLoadCount(), filtered or not.
	*/
	int GetSelectionCount() const;

	/**
		Field ids the filters asked for that the collection does not know: an SQL table would refuse them.
	*/
	QSet<QByteArray> GetUnknownFieldIds() const;

	/**
		Text values the field filters asked for, in the order of the selections.
	*/
	QStringList GetRequestedFilterValues() const;

	/**
		Failures of the storage: a failing selection reports an error to the log of the caller and returns nothing.
	*/
	void SetSelectionFailing(bool isFailing);
	void SetLoadFailingIds(const QSet<QByteArray>& objectIds);
	void SetWrongTypeIds(const QSet<QByteArray>& objectIds);
	void SetRemovalFailing(bool isFailing);
	void SetStoreFailing(bool isFailing);

	/**
		The IDs of removed organizations the database keeps: a selection by "ReservedTenantId" finds them.
	*/
	void SetReservedIds(const QSet<QByteArray>& objectIds);

	/**
		Runs once, right after the next object is loaded: a change of another request between two reads of the caller.
	*/
	void SetAfterLoadHook(const std::function<void()>& hook);

	/**
		A unique index: like the database, the collection refuses to store a second object with the same key.
		Objects with an empty key are not in the index.
	*/
	typedef std::function<QString(const istd::IChangeable&)> UniqueKeyGetter;
	void SetUniqueKeyGetter(const UniqueKeyGetter& getter);

	// reimplemented (imtbase::IObjectCollection)
	virtual Id InsertNewObject(
				const QByteArray& typeId,
				const QString& name,
				const QString& description,
				const istd::IChangeable* defaultValuePtr = nullptr,
				const Id& proposedElementId = Id(),
				const idoc::IDocumentMetaInfo* dataMetaInfoPtr = nullptr,
				const idoc::IDocumentMetaInfo* elementMetaInfoPtr = nullptr,
				const imtbase::IOperationContext* operationContextPtr = nullptr) override;
	virtual bool GetObjectData(const Id& objectId, DataPtr& dataPtr, const iprm::IParamsSet* dataConfigurationPtr = nullptr) const override;
	virtual bool RemoveElements(const Ids& elementIds, const imtbase::IOperationContext* operationContextPtr = nullptr) override;
	virtual bool SetObjectData(
				const Id& objectId,
				const istd::IChangeable& object,
				CompatibilityMode mode = CM_WITHOUT_REFS,
				const imtbase::IOperationContext* operationContextPtr = nullptr) override;

	// reimplemented (imtbase::ICollectionInfo)
	virtual int GetElementsCount(const iprm::IParamsSet* selectionParamPtr = nullptr, ilog::IMessageConsumer* logPtr = nullptr) const override;
	virtual Ids GetElementIds(
				int offset = 0,
				int count = -1,
				const iprm::IParamsSet* selectionParamsPtr = nullptr,
				ilog::IMessageConsumer* logPtr = nullptr) const override;

protected:
	// reimplemented (imtbase::CObjectCollectionBase)
	virtual istd::IChangeableUniquePtr CreateObjectInstance(const QByteArray& typeId) const override;

private:
	bool IsSelected(const QByteArray& objectId, const iprm::IParamsSet& selectionParams) const;
	bool Matches(const istd::IChangeable& object, const imtbase::IComplexCollectionFilter::FilterExpression& expression) const;
	bool IsUnique(const istd::IChangeable& object, const QByteArray& objectId) const;
	bool HasInvalidUuid(const imtbase::IComplexCollectionFilter::FilterExpression& expression) const;
	bool GetFieldValue(const istd::IChangeable& object, const QByteArray& fieldId, QString& value) const;

	bool m_isFilterSupported = true;
	QSet<QByteArray> m_uuidFieldIds;
	// The verification controller reads from its own thread
	mutable std::atomic<int> m_loadCount{0};
	mutable std::atomic<int> m_unfilteredSelectionCount{0};
	mutable std::atomic<int> m_selectionCount{0};
	// The concurrency tests select from several threads
	mutable QMutex m_recordMutex;
	mutable QSet<QByteArray> m_unknownFieldIds;
	mutable QStringList m_requestedFilterValues;
	bool m_isSelectionFailing = false;
	QSet<QByteArray> m_loadFailingIds;
	QSet<QByteArray> m_wrongTypeIds;
	bool m_isRemovalFailing = false;
	bool m_isStoreFailing = false;
	QSet<QByteArray> m_reservedIds;
	mutable std::function<void()> m_afterLoadHook;
	UniqueKeyGetter m_uniqueKeyGetter;
};


/**
	Relationship provider answering from a fixed list; an unreadable answer simulates a failed request to the authorization server.
*/
class CTestRelationshipProviderComp:
			public icomp::CComponentBase,
			virtual public imtauth::ITenantRelationshipProvider
{
public:
	typedef icomp::CComponentBase BaseClass;

	I_BEGIN_COMPONENT(CTestRelationshipProviderComp);
		I_REGISTER_INTERFACE(imtauth::ITenantRelationshipProvider);
	I_END_COMPONENT;

	// The relationships are kept for this product only, as the contracts are
	static const inline QByteArray s_productId = QByteArrayLiteral("ProLife");

	/**
		Link the two by a contract. Several contracts of the same two are told as one related organization, as the contracts are.
		\param contractId [optional] The contract; ContractOf(tenantId, otherTenantId) if empty.
	*/
	void AddRelationship(
				const QByteArray& tenantId,
				const QByteArray& otherTenantId,
				const QDateTime& relatedSince = QDateTime(),
				bool isEffective = true,
				const QByteArray& contractId = QByteArray());
	static QByteArray ContractOf(const QByteArray& tenantId, const QByteArray& otherTenantId);
	/**
		The decision of the tenant about the documents shared with it under the contract; a mode below 0 takes it back.
	*/
	void SetDistribution(const QByteArray& tenantId, const QByteArray& contractId, int distributionMode, const QByteArrayList& groupIds = QByteArrayList());
	void SetReadable(bool isReadable);
	/**
		A contract with people of the tenant: in force, its users give the tenant their personal documents under it.
	*/
	void SetAudienceContract(const QByteArray& tenantId, const QByteArray& contractId, bool isInForce = true);
	/**
		Bind the user by the contract with people, or not (taken out of the list, refused): the revision of the list grows.
	*/
	void SetBoundUser(const QByteArray& contractId, const QByteArray& userId, bool isBound);
	/// The questions about the users of the lists, as FilterBoundAudience got them
	int GetBoundAudienceReadCount() const;
	/// The relationships are answered, but the read is reported incomplete, e.g. part of their history is missing.
	void SetPartialRead(bool isPartial);
	int GetReadCount() const;

	// reimplemented (imtauth::ITenantRelationshipProvider)
	virtual imtauth::RelatedTenantInfos GetRelatedTenants(const QByteArray& tenantId, const QByteArray& productId, QString* tenantNamePtr = nullptr, bool* isReadPtr = nullptr) const override;
	virtual imtauth::AudienceSharingContracts GetAudienceSharingContracts(const QByteArray& tenantId, const QByteArray& productId, bool* isReadPtr = nullptr) const override;
	virtual imtauth::RelatedTenantInfos GetPersonalShareTargets(
				const QByteArray& userId,
				const QByteArray& productId,
				const QByteArray& contractId = QByteArray(),
				bool* isReadPtr = nullptr) const override;
	virtual bool FilterBoundAudience(
				const QByteArray& tenantId,
				const QByteArray& productId,
				const QByteArray& contractId,
				const QByteArrayList& userIds,
				QByteArrayList& boundUserIds) const override;

private:
	struct AudienceContract
	{
		QByteArray tenantId;
		bool isInForce = true;
		qint64 revision = 0;
		QSet<QByteArray> boundUserIds;
	};

	struct Relationship
	{
		QByteArray tenantId;
		QByteArray otherTenantId;
		QDateTime relatedSince;
		bool isEffective = true;
		QByteArray contractId;
	};

	QList<Relationship> m_relationships;
	QHash<QByteArray, imtauth::ContractShareDistribution> m_distributions;
	QMap<QByteArray, AudienceContract> m_audienceContracts;
	mutable int m_boundAudienceReadCount = 0;
	bool m_isReadable = true;
	bool m_isPartialRead = false;
	mutable int m_readCount = 0;
};


/**
	In-memory bindings of the roles and groups to the organizations.
*/
class CTestBindingManagerComp: public icomp::CComponentBase, virtual public imtauth::ITenantEntityBindingManager
{
public:
	typedef icomp::CComponentBase BaseClass;

	I_BEGIN_COMPONENT(CTestBindingManagerComp);
		I_REGISTER_INTERFACE(imtauth::ITenantEntityBindingManager);
	I_END_COMPONENT;

	void SetReadable(bool isReadable)
	{
		m_isReadable = isReadable;
	}

	void SetUnreadableEntity(const QByteArray& entityId)
	{
		m_unreadableEntityId = entityId;
	}

	// reimplemented (imtauth::ITenantEntityBindingManager)
	virtual bool AddBinding(const QByteArray& tenantId, const QByteArray& entityType, const QByteArray& entityId) override
	{
		if (!HasBinding(tenantId, entityType, entityId)){
			m_bindings.append({tenantId, entityType, entityId});
		}

		return true;
	}

	virtual bool RemoveBinding(const QByteArray& tenantId, const QByteArray& entityType, const QByteArray& entityId) override
	{
		m_bindings.removeAll(QByteArrayList({tenantId, entityType, entityId}));

		return true;
	}

	virtual bool RemoveAllBindingsForEntity(const QByteArray& entityType, const QByteArray& entityId) override
	{
		for (const QByteArray& tenantId : GetTenantIds(entityType, entityId)){
			RemoveBinding(tenantId, entityType, entityId);
		}

		return true;
	}

	virtual bool RemoveAllBindingsForTenant(const QByteArray& tenantId, const QByteArray& entityType) override
	{
		for (const QByteArray& entityId : GetEntityIds(tenantId, entityType)){
			RemoveBinding(tenantId, entityType, entityId);
		}

		return true;
	}

	virtual bool HasBinding(const QByteArray& tenantId, const QByteArray& entityType, const QByteArray& entityId, bool* isReadPtr = nullptr) const override
	{
		if (isReadPtr != nullptr){
			*isReadPtr = m_isReadable && entityId != m_unreadableEntityId;
		}

		return m_isReadable && entityId != m_unreadableEntityId && m_bindings.contains(QByteArrayList({tenantId, entityType, entityId}));
	}

	virtual QByteArrayList GetEntityIds(const QByteArray& tenantId, const QByteArray& entityType) const override
	{
		QByteArrayList retVal;
		for (const QByteArrayList& binding : m_bindings){
			if (binding[0] == tenantId && binding[1] == entityType){
				retVal.append(binding[2]);
			}
		}

		return retVal;
	}

	virtual QByteArrayList GetTenantIds(const QByteArray& entityType, const QByteArray& entityId) const override
	{
		QByteArrayList retVal;
		for (const QByteArrayList& binding : m_bindings){
			if (binding[1] == entityType && binding[2] == entityId){
				retVal.append(binding[0]);
			}
		}

		return retVal;
	}

	virtual bool HasOrganizationBinding(const QByteArray& entityType, const QByteArray& entityId, bool* isReadPtr = nullptr) const override
	{
		if (isReadPtr != nullptr){
			*isReadPtr = true;
		}

		return !GetTenantIds(entityType, entityId).isEmpty();
	}

private:
	QList<QByteArrayList> m_bindings;
	QByteArray m_unreadableEntityId;
	bool m_isReadable = true;
};

