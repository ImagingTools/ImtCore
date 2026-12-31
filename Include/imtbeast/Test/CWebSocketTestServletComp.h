// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// STL includes
#include <atomic>
#include <memory>
#include <stdexcept>

// Qt includes
#include <QtCore/QByteArrayList>
#include <QtCore/QMutex>
#include <QtCore/QPointer>
#include <QtCore/QSet>
#include <QtCore/QThread>

// ACF includes
#include <icomp/CComponentBase.h>

// ImtCore includes
#include <imthttp/CHttpRequest.h>
#include <imthttp/CWebSocketRequest.h>
#include <imthttp/IRequestServlet.h>
#include <imthttp/IResponseDispatcher.h>


/**
	Servlet that remembers the subscriptions as the publishers do, until their requests are destroyed: by raw pointers under its mutex. So
	a request that is destroyed without telling it, or used after that, is an access to freed memory here as in a real publisher.
*/
class CWebSocketTestServletComp:
			public icomp::CComponentBase,
			virtual public imthttp::IRequestServlet,
			virtual public imthttp::IRequestEventHandler
{
public:
	typedef icomp::CComponentBase BaseClass;

	I_BEGIN_COMPONENT(CWebSocketTestServletComp);
		I_REGISTER_INTERFACE(imthttp::IRequestServlet);
	I_END_COMPONENT;

	~CWebSocketTestServletComp()
	{
		qDeleteAll(m_takenQueries);
	}

	// reimplemented (imthttp::IRequestServlet)
	bool IsCommandSupported(const QByteArray& /*commandId*/) const override
	{
		return true;
	}

	imthttp::ConstResponsePtr ProcessRequest(const imthttp::IRequest& request, const QByteArray& /*subCommandId*/) const override
	{
		auto* requestPtr = const_cast<imthttp::CWebSocketRequest*>(dynamic_cast<const imthttp::CWebSocketRequest*>(&request));
		if (requestPtr == nullptr){
			// A query that came over WebSocket
			if (request.GetBody() == "throw"){
				failedQuery = dynamic_cast<const imthttp::CHttpRequest*>(&request);
				throw std::runtime_error("test");
			}

			QMutexLocker locker(&m_mutex);

			if (const auto* httpRequestPtr = dynamic_cast<const imthttp::CHttpRequest*>(&request)){
				m_forwardedFor = httpRequestPtr->GetHeaderValue("x-forwarded-for");
			}

			if (areQueriesTaken){
				// As a worker manager does
				m_takenQueries.append(&request);

				return {};
			}

			return imthttp::ConstResponsePtr(request.GetProtocolEngine().CreateResponse(
						request, imthttp::IProtocolEngine::SC_OK, "{\"data\":\"" + request.GetBody() + "\"}", "application/json").PopInterfacePtr());
		}

		if (processingMs > 0){
			QThread::msleep(processingMs);
		}

		if (requestPtr->GetBody().contains("\"throw\"")){
			throw std::runtime_error("test");
		}

		QMutexLocker locker(&m_mutex);

		m_messages.append(requestPtr->GetQueryId());
		m_threads.insert(QThread::currentThread());

		switch (requestPtr->GetMethodType()){
		case imthttp::CWebSocketRequest::MT_CONNECTION_INIT:
			m_clientIds.append(requestPtr->GetClientId());
			return imthttp::ConstResponsePtr(request.GetProtocolEngine().CreateResponse(
						request, imthttp::IProtocolEngine::SC_OK, R"({"type":"connection_ack","payload":"ack"})", QByteArray()).PopInterfacePtr());
		case imthttp::CWebSocketRequest::MT_START:
		case imthttp::CWebSocketRequest::MT_SUBSCRIBE:
			requestPtr->RegisterRequestEventHandler(const_cast<CWebSocketTestServletComp*>(this));
			m_subscriptions.append(requestPtr);
			break;
		default:
			break;
		}

		return {};
	}

	// reimplemented (imthttp::IRequestEventHandler)
	void OnRequestDestroyed(imthttp::IRequest* requestPtr) override
	{
		QMutexLocker locker(&m_mutex);

		m_subscriptions.removeIf([requestPtr](const imthttp::CWebSocketRequest* subscriptionPtr){
			return static_cast<const imthttp::IRequest*>(subscriptionPtr) == requestPtr;
		});
	}

	int GetSubscriptionCount() const
	{
		QMutexLocker locker(&m_mutex);

		return int(m_subscriptions.size());
	}

	QByteArray GetRequestId(int index) const
	{
		QMutexLocker locker(&m_mutex);

		return index < m_subscriptions.size() ? m_subscriptions[index]->GetRequestId() : QByteArray();
	}

	bool IsClientKnown(const QByteArray& clientId) const
	{
		QMutexLocker locker(&m_mutex);

		return m_clientIds.contains(clientId);
	}

	QByteArrayList GetMessages() const
	{
		QMutexLocker locker(&m_mutex);

		return m_messages;
	}

	QByteArray GetForwardedFor() const
	{
		QMutexLocker locker(&m_mutex);

		return m_forwardedFor;
	}

	int GetTakenQueryCount() const
	{
		QMutexLocker locker(&m_mutex);

		return int(m_takenQueries.size());
	}

	/** Answer the first of the queries that were taken. */
	bool AnswerTakenQuery(const imthttp::IResponseDispatcher& dispatcher)
	{
		std::unique_ptr<const imthttp::IRequest> requestPtr;
		{
			QMutexLocker locker(&m_mutex);

			if (m_takenQueries.isEmpty()){
				return false;
			}

			requestPtr.reset(m_takenQueries.takeFirst());
		}

		imthttp::ConstResponsePtr responsePtr(requestPtr->GetProtocolEngine().CreateResponse(
					*requestPtr, imthttp::IProtocolEngine::SC_OK, "{}", "application/json").PopInterfacePtr());

		return dispatcher.SendResponse(requestPtr->GetRequestId(), responsePtr);
	}

	int GetThreadCount() const
	{
		QMutexLocker locker(&m_mutex);

		return int(m_threads.size());
	}

	/** Send data to the subscriptions as the publishers do: under the mutex. */
	int Publish(const imthttp::IResponseDispatcher& dispatcher, const QByteArray& data, int index = -1) const
	{
		QMutexLocker locker(&m_mutex);

		int retVal = 0;
		for (int i = 0; i < m_subscriptions.size(); ++i){
			if ((index >= 0) && (index != i)){
				continue;
			}

			const imthttp::CWebSocketRequest& request = *m_subscriptions[i];
			const QByteArray body = "{\"type\":\"next\",\"id\":\"" + request.GetQueryId() + "\",\"payload\":\"" + data + "\"}";
			imthttp::ConstResponsePtr responsePtr(request.GetProtocolEngine().CreateResponse(
						request, imthttp::IProtocolEngine::SC_OK, body, QByteArray()).PopInterfacePtr());
			if (dispatcher.SendResponse(request.GetRequestId(), responsePtr)){
				++retVal;
			}
		}

		return retVal;
	}

	std::atomic<int> processingMs{0};
	mutable QPointer<const imthttp::CHttpRequest> failedQuery;
	std::atomic<bool> areQueriesTaken{false};

private:
	mutable QMutex m_mutex;
	mutable QList<const imthttp::CWebSocketRequest*> m_subscriptions;
	mutable QByteArrayList m_clientIds;
	mutable QByteArrayList m_messages;
	mutable QSet<QThread*> m_threads;
	mutable QByteArray m_forwardedFor;
	mutable QList<const imthttp::IRequest*> m_takenQueries;
};


