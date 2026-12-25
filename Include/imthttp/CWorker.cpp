// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imthttp/CWorker.h>


// ImtCore includes
#include <imtbase/CThreadWorkScope.h>
#include <imthttp/ITransport.h>
#include <imthttp/CWorkerThread.h>
#include <imthttp/CWebSocketRequest.h>
#include <imthttp/IProtocolEngine.h>

// Qt includes
#include <QtCore/QDebug>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>

// STL includes
#include <exception>


namespace imthttp
{


CWorker::CWorker(imthttp::IRequestServletPtr&& requestServletPtr, CWorkerThread* workerThread)
	:m_requestServletPtr(std::move(requestServletPtr)),
	m_workerThread(workerThread)
{
}


void CWorker::ProcessRequest(const IRequest* request, const QByteArray& subCommandId)
{
	m_workerThread->SetStatus(CWorkerThread::ST_PROCESS);

	if (request != nullptr){
		ConstResponsePtr responsePtr;

		{
			QMutexLocker lock(&m_processMutex);

			qDebug() << "Start process " << request->GetCommandId();

			// What the servlet has taken for the request is given back before the response is sent
			imtbase::CThreadWorkScope workScope;

			responsePtr = ExecuteServlet(m_requestServletPtr.GetPtr(), *request, subCommandId);
		}

		if (responsePtr.IsValid()){
			m_workerThread->SendResponse(request->GetRequestId(), responsePtr);
		}
	}

	// The worker is free again whatever the servlet did
	m_workerThread->SetStatus(CWorkerThread::ST_CLOSE);

	m_workerThread->NotifyFinished(request);
}


// public static methods

ConstResponsePtr CWorker::ExecuteServlet(const IRequestServlet* servletPtr, const IRequest& request, const QByteArray& subCommandId)
{
	if (servletPtr == nullptr){
		qWarning() << "There is no servlet for the request" << request.GetCommandId();

		return CreateInternalErrorResponse(request);
	}

	try{
		ConstResponsePtr responsePtr = servletPtr->ProcessRequest(request, subCommandId);
		if (responsePtr.IsValid()){
			return responsePtr;
		}

		qWarning() << "The servlet returned no response for the request" << request.GetCommandId();
	}
	catch (const std::exception& error){
		qWarning() << "The servlet failed on the request" << request.GetCommandId() << error.what();
	}
	catch (...){
		qWarning() << "The servlet failed on the request" << request.GetCommandId();
	}

	return CreateInternalErrorResponse(request);
}


ConstResponsePtr CWorker::CreateInternalErrorResponse(const IRequest& request)
{
	const IProtocolEngine& engine = request.GetProtocolEngine();

	// Messages of a channel (TCP, WebSocket) can have no response or many, only a request of HTTP always has one
	if (engine.GetProtocolPattern() != IProtocolEngine::PP_REQUEST_RESPONSE){
		return {};
	}

	return ConstResponsePtr(engine.CreateResponse(request, IProtocolEngine::SC_INTERNAL_SERVER_ERROR, QByteArray(), QByteArray()).PopInterfacePtr());
}


} // namespace imthttp

