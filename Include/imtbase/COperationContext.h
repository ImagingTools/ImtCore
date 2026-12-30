// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ImtCore includes
#include <imtbase/IDocumentActionContext.h>
#include <imtbase/IOperationContext.h>
#include <imtbase/IUpdateRevisionBase.h>
#include <imtbase/CObjectCollection.h>


namespace imtbase
{


class COperationContext:
			virtual public imtbase::IOperationContext,
			virtual public imtbase::IDocumentActionContext,
			virtual public imtbase::IUpdateRevisionBase
{
public:
	COperationContext();

	void SetOperationOwnerId(const imtbase::IOperationContext::IdentifableObjectInfo& operationOwnerId);
	void SetTenantId(const QByteArray& tenantId, TenantType tenantType = TT_ORGANIZATION);
	void SetOperationDescription(const QString& operationDescription);
	void SetDocumentActionId(const QByteArray& documentActionId);
	void SetExpectedRevision(const QByteArray& documentId, qint64 revision);

	/**
		Set the revisions of the document that the write with this context is prepared against: the write is refused if
		the document is not in this state any more. A state that is not valid (the default) writes without the check.
		\sa IUpdateRevisionBase, SetUpdateRevisionBase() in imtbase/UpdateRevisionBase.h
	*/
	void SetUpdateRevisionBase(const RevisionState& revisionBase);

	// reimplemented (imtbase::IOperationContext)
	virtual IdentifableObjectInfo GetOperationOwnerId() const override;
	virtual QByteArray GetTenantId() const override;
	virtual TenantType GetTenantType() const override;
	virtual QString GetOperationDescription() const override;
	virtual imtbase::IObjectCollection* GetChangesCollection() override;

	// reimplemented (imtbase::IDocumentActionContext)
	virtual QByteArray GetDocumentActionId() const override;
	virtual qint64 GetExpectedRevision(const QByteArray& documentId) const override;

	// reimplemented (imtbase::IUpdateRevisionBase)
	virtual RevisionState GetUpdateRevisionBase() const override;

private:
	IdentifableObjectInfo m_operationOwnerId;
	QByteArray m_tenantId;
	TenantType m_tenantType;
	QString m_operationDescription;
	QByteArray m_documentActionId;
	QMap<QByteArray, qint64> m_expectedRevisions;
	imtbase::CObjectCollection m_changesCollection;
	RevisionState m_updateRevisionBase;
};


} // namespace imtbase


