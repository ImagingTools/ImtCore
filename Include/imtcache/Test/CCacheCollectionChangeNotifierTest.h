// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// STL includes
#include <memory>

// Qt includes
#include <QtCore/QObject>
#include <QtTest/QtTest>

// ACF includes
#include <icomp/CComponentBase.h>
#include <icomp/TSimComponentWrap.h>

// ImtCore includes
#include <imtcache/CCacheCollectionChangeNotifierComp.h>
#include <imtcache/ICacheUpdateController.h>
#include <imthttp/CWebSocketRequest.h>
#include <imthttp/IProtocolEngine.h>


/**
	Protocol engine that creates nothing: a web socket request only needs one to exist.
*/
class CSimProtocolEngine: virtual public imthttp::IProtocolEngine
{
public:
	// reimplemented (imthttp::IProtocolEngine)
	virtual QByteArray GetProtocolTypeId() const override
	{
		return QByteArrayLiteral("websocket");
	}

	virtual imthttp::IProtocolEngine::ProtocolPattern GetProtocolPattern() const override
	{
		return imthttp::IProtocolEngine::PP_STREAMING;
	}

	virtual const iser::IVersionInfo* GetProtocolVersion() const override
	{
		return nullptr;
	}

	virtual bool GetProtocolStatusCode(int /*statusCode*/, int& /*protocolStatusCode*/, QByteArray& /*statusCodeLiteral*/) const override
	{
		return false;
	}

	virtual imthttp::IRequestUniquePtr CreateRequest(const imthttp::IRequestServlet& /*requestHandler*/) const override
	{
		return nullptr;
	}

	virtual imthttp::IRequestUniquePtr CreateRequestForSend(
				const imthttp::IRequestServlet& /*requestHandler*/,
				int /*statusCode*/,
				const QByteArray& /*data*/,
				const QByteArray& /*dataTypeId*/) const override
	{
		return nullptr;
	}

	virtual imthttp::IResponseUniquePtr CreateResponse(
				const imthttp::IRequest& /*request*/,
				int /*statusCode*/,
				const QByteArray& /*data*/,
				const QByteArray& /*dataTypeId*/) const override
	{
		return nullptr;
	}
};


/**
	Cache update controller that only counts the requested updates.
*/
class CSimCacheUpdateController: public icomp::CComponentBase, virtual public imtcache::ICacheUpdateController
{
public:
	using BaseClass = icomp::CComponentBase;

	I_BEGIN_COMPONENT(CSimCacheUpdateController);
		I_REGISTER_INTERFACE(imtcache::ICacheUpdateController);
	I_END_COMPONENT;

	int requestCount = 0;

	// reimplemented (imtcache::ICacheUpdateController)
	virtual UpdateResult Update(UpdateMode /*mode*/) override
	{
		return UpdateResult();
	}

	virtual bool RequestUpdate(UpdateMode /*mode*/) override
	{
		++requestCount;

		return true;
	}

	virtual bool IsUpdateRunning() const override
	{
		return false;
	}

	virtual void SuspendUpdates() override
	{
	}

	virtual void ResumeUpdates() override
	{
	}

	virtual void AttachObserver(IObserver* /*observerPtr*/) override
	{
	}

	virtual void DetachObserver(IObserver* /*observerPtr*/) override
	{
	}
};


/**
	Notifier that keeps the messages it would push to its subscribers, and lets a test call what the cache and the
	publishing code call.
*/
class CTestableCacheCollectionChangeNotifier: public imtcache::CCacheCollectionChangeNotifierComp
{
public:
	using BaseClass = imtcache::CCacheCollectionChangeNotifierComp;

	I_BEGIN_COMPONENT(CTestableCacheCollectionChangeNotifier);
	I_END_COMPONENT;

	struct PushedData
	{
		QByteArray subscriptionId;
		QByteArray commandId;
		QByteArray data;
	};

	void AddSubscriber(
				const QByteArray& subscriptionId,
				const QByteArray& commandId,
				const imthttp::IRequest& networkRequest,
				imtgql::IGqlContextSharedPtr contextPtr);

	QList<PushedData> m_pushedData;

	using BaseClass::OnCacheUpdated;
	using BaseClass::PublishData;
	using BaseClass::PublishDataFiltered;

protected:
	// reimplemented (imtservergql::CGqlPublisherCompBase)
	virtual bool PushDataToSubscriber(
				const QByteArray& subscriptionId,
				const QByteArray& commandId,
				const QByteArray& data,
				const imthttp::IRequest& networkRequest,
				const bool useAwsStyle = true) const override;
};


/**
	Tests of the messages CCacheCollectionChangeNotifierComp holds back until the cache has caught up with the change.
	Every way to publish has to be held back, with or without a predicate of the subscribers, and a held message
	keeps its predicate.
*/
class CCacheCollectionChangeNotifierTest: public QObject
{
	Q_OBJECT

private slots:
	void init();
	void cleanup();

	void PublishDataIsHeldUntilCacheUpdatedTest();
	void PublishDataFilteredKeepsPredicateTest();
	void FailedUpdateKeepsMessagesTest();
	void ChangeAfterUpdateStartWaitsForNextUpdateTest();

private:
	/**
		Subscribes a session of the organization \a tenantId to the changes.
	*/
	void AddSubscriber(const QByteArray& subscriptionId, const QByteArray& tenantId);

private:
	std::unique_ptr<CSimProtocolEngine> m_enginePtr;
	std::unique_ptr<imthttp::CWebSocketRequest> m_requestPtr;
	icomp::TSimSharedComponentPtr<CSimCacheUpdateController> m_controllerPtr;
	icomp::TSimSharedComponentPtr<CTestableCacheCollectionChangeNotifier> m_notifierPtr;
};

