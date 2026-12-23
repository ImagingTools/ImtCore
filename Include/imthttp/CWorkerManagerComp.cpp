// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imthttp/CWorkerManagerComp.h>

// Qt includes
#include <QtCore/QCoreApplication>
#include <QtCore/QDebug>

// ImtCore includes
#include <imtcom/CRequestSender.h>


namespace imthttp
{


CWorkerManagerComp::CWorkerManagerComp()
{
	// Prime Qt network/SSL globals on the application thread before any
	// CWorkerThread runs CreateGqlContext / DoSyncPost. Otherwise the first
	// worker request owns that one-shot init and Qt logs:
	//   QObject: Cannot create children for a parent that is in a different thread
	//   (Parent is QCoreApplication..., current thread is CWorkerThread...)
	imtcom::CRequestSender::InitializeNetworkBackend();

	connect(
				QCoreApplication::instance(),
				&QCoreApplication::aboutToQuit,
				this,
				&CWorkerManagerComp::AboutToQuit,
				Qt::DirectConnection);
}


IRequestServletPtr CWorkerManagerComp::CreateServlet() const
{
	if (m_requestHandlerCompPtr.IsValid()){
		return m_requestHandlerCompPtr.CreateInstance();
	}

	return nullptr;
}


bool CWorkerManagerComp::SendResponse(const QByteArray& requestId, ConstResponsePtr& response)
{
	if (!m_requestManagerCompPtr.IsValid()){
		return false;
	}

	return m_requestManagerCompPtr->SendResponse(requestId, response);
}


// reimplemented (IRequestHandler)

ConstResponsePtr CWorkerManagerComp::ProcessRequest(const IRequest& request, const QByteArray& subCommandId) const
{
	QMutexLocker loc(&m_requestListMutex);

	ConstResponsePtr retVal;

	m_requestList.append({&request, subCommandId});

	for (CWorkerThread* workerPtr: m_workerList){
		if (workerPtr->GetStatus() == CWorkerThread::ST_CLOSE){
			const QueuedRequest queuedRequest = m_requestList.takeFirst();

			workerPtr->SetStatus(CWorkerThread::ST_PROCESS);

			workerPtr->PostRequest(queuedRequest.requestPtr, queuedRequest.subCommandId);

			return retVal;
		}
	}

	if (m_workerList.count() < *m_threadsLimitAttrPtr){
		// Re-prime if constructor ran before QCoreApplication was fully up
		// (defensive); no-op when already initialized on main.
		imtcom::CRequestSender::InitializeNetworkBackend();

		const QueuedRequest queuedRequest = m_requestList.takeFirst();
		const IRequest* requestPtr = queuedRequest.requestPtr;

		CWorkerThread* workerPtr = new CWorkerThread(this, queuedRequest.subCommandId);
		// The worker notifies completion by calling OnFinish via a queued lambda
		// (CWorkerThread::NotifyFinished) - no FinishProcess signal / raw-pointer
		// queued metatype involved.
		m_workerList.append(workerPtr);

		// Create servlet on THIS (manager/app) thread — not inside CWorkerThread::run().
		IRequestServletPtr servletPtr = CreateServlet();
		if (!servletPtr.IsValid()){
			SendErrorMessage(0, QStringLiteral("Unable to create a servlet for the worker"));

			m_workerList.removeOne(workerPtr);
			delete workerPtr;

			// The request is answered and freed: nobody else would do it
			RespondWithInternalError(*requestPtr);
			delete requestPtr;

			return retVal;
		}
		workerPtr->SetServlet(std::move(servletPtr));

		// Set popped request to the worker thread:
		workerPtr->SetRequestPtr(requestPtr);

		// Start processing of the request:
		workerPtr->start();
	}

	return retVal;
}


bool CWorkerManagerComp::IsCommandSupported(const QByteArray& /*commandId*/) const
{
	return true;
}


void CWorkerManagerComp::OnFinish(const IRequest* request)
{
	QMutexLocker loc(&m_requestListMutex);

	delete request;

	if (m_requestList.isEmpty()){
		return;
	}

	for (CWorkerThread* workerPtr : m_workerList){
		if (workerPtr->GetStatus() == CWorkerThread::ST_CLOSE){
			const QueuedRequest queuedRequest = m_requestList.takeFirst();

			workerPtr->SetStatus(CWorkerThread::ST_PROCESS);
			workerPtr->PostRequest(queuedRequest.requestPtr, queuedRequest.subCommandId);

			return;
		}
	}
}


void CWorkerManagerComp::AboutToQuit()
{
	for (CWorkerThread* workerPtr : m_workerList){
		workerPtr->quit();
	}

	for (CWorkerThread* workerPtr : m_workerList){
		workerPtr->wait(1000);
		workerPtr->deleteLater();
	}

	for (const QueuedRequest& queuedRequest : std::as_const(m_requestList)){
		delete queuedRequest.requestPtr;
	}
	m_requestList.clear();
}


// private methods

void CWorkerManagerComp::RespondWithInternalError(const IRequest& request) const
{
	ConstResponsePtr responsePtr = CWorker::CreateInternalErrorResponse(request);
	if (responsePtr.IsValid() && m_requestManagerCompPtr.IsValid()){
		m_requestManagerCompPtr->SendResponse(request.GetRequestId(), responsePtr);
	}
}


} // namespace imthttp


