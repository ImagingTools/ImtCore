// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once

// ImtCore includes
#include <imtdesk/ISupportTicket.h>
#include <imtdb/CSqlDatabaseObjectDelegateCompBase.h>
#include <imtbase/IObjectCollection.h>
#include <imtgql/IGqlContext.h>


namespace imtdeskdb
{


class CSupportTicketDbDelegateComp: public imtdb::CSqlDatabaseObjectDelegateCompBase
{
public:
	typedef imtdb::CSqlDatabaseObjectDelegateCompBase BaseClass;

	I_BEGIN_COMPONENT(CSupportTicketDbDelegateComp)
		I_ASSIGN(m_ticketFactCompPtr, "TicketFactory", "Factory used for creation of new ticket instances", true, "TicketFactory");
	I_END_COMPONENT

	// reimplemented (imtdb::ISqlDatabaseObjectDelegate)
	virtual istd::IChangeableUniquePtr CreateObjectFromRecord(
				const QSqlRecord& record,
				const iprm::IParamsSet* dataConfigurationPtr = nullptr) const override;
	virtual NewObjectQuery CreateNewObjectQuery(
				const QByteArray& typeId,
				const QByteArray& proposedObjectId,
				const QString& objectName,
				const QString& objectDescription,
				const istd::IChangeable* valuePtr,
				const imtbase::IOperationContext* operationContextPtr) const override;
	virtual QByteArray CreateUpdateObjectQuery(
				const imtbase::IObjectCollection& collection,
				const QByteArray& objectId,
				const istd::IChangeable& object,
				const imtbase::IOperationContext* operationContextPtr,
				bool useExternDelegate = true) const override;
	virtual QByteArray CreateDeleteObjectsQuery(
				const imtbase::IObjectCollection& collection,
				const QByteArrayList& objectIds,
				const imtbase::IOperationContext* operationContextPtr) const override;
	virtual QByteArray CreateRenameObjectQuery(
				const imtbase::IObjectCollection& collection,
				const QByteArray& objectId,
				const QString& newObjectName,
				const imtbase::IOperationContext* operationContextPtr) const override;
	virtual QByteArray CreateDescriptionObjectQuery(
				const imtbase::IObjectCollection& collection,
				const QByteArray& objectId,
				const QString& description,
				const imtbase::IOperationContext* operationContextPtr) const override;
	virtual bool SetCollectionItemMetaInfoFromRecord(
				const QSqlRecord& record,
				idoc::IDocumentMetaInfo& metaInfo) const override;
	
	// reimplemented (icomp::CComponentBase)
	virtual void OnComponentCreated() override;

protected:
	// reimplemented (imtdb::CSqlDatabaseObjectDelegateCompBase)
	virtual QString GetCreationTimeColumn() const override;
	virtual bool CreateCustomFilterConditions(const iprm::IParamsSet& filterParams, QStringList& conditions) const override;

private:
	/// The tickets the user or a member of the groups reported or is assigned to
	QString CreateVisibilityCondition(const QByteArray& userId, const QByteArrayList& currentUserGroups) const;
	/// The rows of the assignees of the ticket, each with its values in brackets
	static QStringList CreateAssigneeRows(const QString& ticketId, const QByteArrayList& assigneeIds);
	/// Insert the rows; empty without them
	static QString CreateAssigneeInsert(const QStringList& rows);
	/// Replace the rows of the assignees of the ticket
	static QString CreateAssigneesQuery(const QString& ticketId, const QByteArrayList& assigneeIds);
	/// The rows of the assignees of the tickets stored before the table are added once, together with it
	bool EnsureAssigneesTable();
	QString CreateExtendedFieldsUpdateQuery(const imtdesk::ISupportTicket& ticket, const QString& ticketId) const;
	void EnsureExtendedColumns() const;

private:
	I_FACT(imtdesk::ISupportTicket, m_ticketFactCompPtr);
};


} // namespace imtdeskdb
