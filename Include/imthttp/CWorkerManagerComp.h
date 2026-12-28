// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QMutex>

// ACF includes
#include <ilog/TLoggerCompWrap.h>

// ImtCore includes
#include <imthttp/IRequestServlet.h>
#include <imthttp/IResponseDispatcher.h>
#include <imthttp/CWorkerThread.h>


namespace imthttp
{


class CWorkerManagerComp:
			public QObject,
			public ilog::CLoggerComponentBase,
			public imthttp::IRequestServlet
{
	Q_OBJECT
public:
	typedef ilog::CLoggerComponentBase BaseClass;

	I_BEGIN_COMPONENT(CWorkerManagerComp);
		I_REGISTER_INTERFACE(IRequestServlet)
		I_ASSIGN(m_requestHandlerCompPtr, "RequestHandler", "Request handler registered for the server", true, "RequestHandler");
		I_ASSIGN(m_requestManagerCompPtr, "RequestManager", "Request manager registered for the server", true, "RequestManager");
		I_ASSIGN(m_threadsLimitAttrPtr, "ThreadsLimit", "Limit of threads", true, 5);
	I_END_COMPONENT

	CWorkerManagerComp();

	IRequestServletPtr CreateServlet() const;
	bool SendResponse(const QByteArray& requestId, ConstResponsePtr& response);

	// reimplemented (imthttp::IRequestServlet)
	virtual bool IsCommandSupported(const QByteArray& commandId) const override;
	virtual ConstResponsePtr ProcessRequest(const IRequest& request, const QByteArray& subCommandId = QByteArray()) const override;

	// Called (via a queued lambda) by CWorkerThread when a request finishes: frees the
	// request and dispatches the next queued one. Runs on this component's thread.
	void OnFinish(const IRequest* request);

protected Q_SLOTS:
	void AboutToQuit();

private:
	/**
		Answer a request that cannot be processed with \c 500, so the client does not wait for the response.
	*/
	void RespondWithInternalError(const IRequest& request) const;

private:
	struct QueuedRequest
	{
		const IRequest* requestPtr = nullptr;
		QByteArray subCommandId;
	};

	I_FACT(imthttp::IRequestServlet, m_requestHandlerCompPtr);
	I_REF(imthttp::IResponseDispatcher, m_requestManagerCompPtr);
	I_ATTR(int, m_threadsLimitAttrPtr);

	mutable QList<CWorkerThread*> m_workerList;
	mutable QList<QueuedRequest> m_requestList;
	mutable QMutex m_requestListMutex;
};


} // namespace imthttp


