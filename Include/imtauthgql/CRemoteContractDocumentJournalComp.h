// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QMutex>
#include <QtCore/QThread>
#include <QtCore/QWaitCondition>

// ACF includes
#include <ilog/TLoggerCompWrap.h>

// ImtCore includes
#include <imtauth/IContractDocumentJournal.h>
#include <imtclientgql/IServerCredentialProvider.h>
#include <imtclientgql/TClientRequestManagerCompWrap.h>


namespace imtauthgql
{


/**
	Journal of a product server: tells the authorization server what happened to the documents shared under the contracts.
	It sends with the token of this server, the authorization server accepts the events of the contracts of this product only.
	Sending is queued: RecordDocumentEvents returns at once and an own thread delivers the events one batch after another.
	A batch the authorization server did not answer is repeated a few times, then dropped; a refused one is dropped at once.
*/
class CRemoteContractDocumentJournalComp:
			public imtclientgql::TClientRequestManagerCompWrap<ilog::CLoggerComponentBase>,
			virtual public imtauth::IContractDocumentJournal
{
public:
	typedef imtclientgql::TClientRequestManagerCompWrap<ilog::CLoggerComponentBase> BaseClass;

	I_BEGIN_COMPONENT(CRemoteContractDocumentJournalComp);
		I_REGISTER_INTERFACE(imtauth::IContractDocumentJournal);
		I_ASSIGN(m_serverCredentialCompPtr, "ServerCredentialProvider", "Token of this server at the authorization server", true, "ServerCredentialProvider");
	I_END_COMPONENT;

	// reimplemented (imtauth::IContractDocumentJournal)
	virtual void RecordDocumentEvents(const QByteArray& productId, const imtauth::ContractDocumentEvents& events) override;

protected:
	// reimplemented (icomp::CComponentBase)
	virtual void OnComponentCreated() override;
	virtual void OnComponentDestroyed() override;

private:
	struct Batch
	{
		QByteArray productId;
		imtauth::ContractDocumentEvents events;
	};

	enum DeliveryResult
	{
		DR_DELIVERED,
		DR_NOT_ANSWERED,
		DR_REFUSED
	};

	void RunQueue();
	DeliveryResult Deliver(const Batch& batch) const;

private:
	I_REF(imtclientgql::IServerCredentialProvider, m_serverCredentialCompPtr);

private:
	QMutex m_queueMutex;
	QWaitCondition m_queueCondition;
	QList<Batch> m_queue;
	bool m_isStopping = false;
	QThread* m_queueThreadPtr = nullptr;
};


} // namespace imtauthgql


