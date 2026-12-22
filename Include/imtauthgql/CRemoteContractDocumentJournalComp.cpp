// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauthgql/CRemoteContractDocumentJournalComp.h>


// Qt includes
#include <QtCore/QDeadlineTimer>
#include <QtCore/QMutexLocker>
#include <QtCore/QUuid>

// ImtCore includes
#include <imtgql/CGqlContext.h>
#include <imtsdl/imtsdl.h>
#include <GeneratedFiles/imtauthsdl/SDL/1.0/CPP/Contracts.h>


namespace imtauthgql
{


namespace
{


const int s_maxQueueSize = 1000;
const int s_maxAttemptCount = 5;
const int s_retryDelay = 30000;


} // anonymous namespace


// reimplemented (imtauth::IContractDocumentJournal)

void CRemoteContractDocumentJournalComp::RecordDocumentEvents(const QByteArray& productId, const imtauth::ContractDocumentEvents& events)
{
	if (events.isEmpty()){
		return;
	}

	QMutexLocker locker(&m_queueMutex);

	if (m_isStopping){
		return;
	}

	if (m_queue.size() >= s_maxQueueSize){
		SendWarningMessage(0, QStringLiteral("Too many events of the shared documents wait for the authorization server, new ones are dropped"), "CRemoteContractDocumentJournalComp");

		return;
	}

	// Each event gets its ID once: a batch sent again after a failure is recorded once
	imtauth::ContractDocumentEvents identifiedEvents = events;
	for (imtauth::ContractDocumentEvent& event : identifiedEvents){
		if (event.eventId.isEmpty()){
			event.eventId = QUuid::createUuid().toByteArray(QUuid::WithoutBraces);
		}
	}

	m_queue.append({productId, identifiedEvents});
	m_queueCondition.wakeAll();
}


// protected methods

// reimplemented (icomp::CComponentBase)

void CRemoteContractDocumentJournalComp::OnComponentCreated()
{
	BaseClass::OnComponentCreated();

	m_queueThreadPtr = QThread::create([this](){ RunQueue(); });
	m_queueThreadPtr->setObjectName(QStringLiteral("RemoteContractDocumentJournal"));
	m_queueThreadPtr->start();
}


void CRemoteContractDocumentJournalComp::OnComponentDestroyed()
{
	{
		QMutexLocker locker(&m_queueMutex);
		m_isStopping = true;
		m_queueCondition.wakeAll();
	}

	if (m_queueThreadPtr != nullptr){
		m_queueThreadPtr->wait();
		delete m_queueThreadPtr;
		m_queueThreadPtr = nullptr;
	}

	BaseClass::OnComponentDestroyed();
}


// private methods

void CRemoteContractDocumentJournalComp::RunQueue()
{
	QMutexLocker locker(&m_queueMutex);

	int attemptCount = 0;
	while (!m_isStopping){
		if (m_queue.isEmpty()){
			m_queueCondition.wait(&m_queueMutex);

			continue;
		}

		// Only this thread removes from the queue, the head stays the same while it is delivered
		const Batch batch = m_queue.first();
		locker.unlock();
		const DeliveryResult result = Deliver(batch);
		locker.relock();

		if (result == DR_NOT_ANSWERED && ++attemptCount < s_maxAttemptCount){
			const QDeadlineTimer retryDeadline(s_retryDelay);
			while (!m_isStopping && !retryDeadline.hasExpired()){
				m_queueCondition.wait(&m_queueMutex, retryDeadline);
			}

			continue;
		}

		if (result == DR_NOT_ANSWERED){
			SendErrorMessage(0, QStringLiteral("The authorization server did not answer, %1 events of the shared documents are dropped").arg(batch.events.size()), "CRemoteContractDocumentJournalComp");
		}

		attemptCount = 0;
		m_queue.removeFirst();
	}
}


CRemoteContractDocumentJournalComp::DeliveryResult CRemoteContractDocumentJournalComp::Deliver(const Batch& batch) const
{
	namespace sdlauth = sdl::V1_0::imtauth;

	const QByteArray serverToken = m_serverCredentialCompPtr->GetServerToken();
	if (!HasApiClient() || serverToken.isEmpty()){
		SendWarningMessage(0, QStringLiteral("This server has no token, the events of the shared documents are not recorded"), "CRemoteContractDocumentJournalComp");

		return DR_REFUSED;
	}

	imtgql::IGqlContextUniquePtr contextPtr(new imtgql::CGqlContext);
	contextPtr->SetToken(serverToken);
	contextPtr->SetProductId(batch.productId);

	imtgql::CGqlRequest gqlRequest;
	gqlRequest.SetGqlContext(imtgql::IGqlContextSharedPtr::CreateFromUnique(std::move(contextPtr)));

	sdlauth::AddContractDocumentEventsRequestArguments arguments;
	arguments.input.emplace();
	arguments.input->events.Emplace();
	for (const imtauth::ContractDocumentEvent& event : batch.events){
		sdlauth::CContractDocumentEventInput eventData;
		eventData.eventId = event.eventId;
		eventData.contractId = event.contractId;
		eventData.eventType = imtsdl::ConvertEnum<sdlauth::ContractEventType>(event.eventType);
		eventData.tenantId = event.tenantId;
		eventData.peerTenantId = event.peerTenantId;
		eventData.userId = event.userId;
		eventData.userName = event.userName;
		eventData.comment = event.comment;
		arguments.input->events->push_back(eventData);
	}

	if (!sdlauth::CAddContractDocumentEventsGqlRequest::SetupGqlRequest(gqlRequest, arguments)){
		return DR_REFUSED;
	}

	imtclientgql::IGqlClient::GqlRequestPtr requestPtr;
	requestPtr.MoveCastedPtr(gqlRequest.CloneMe());
	if (!requestPtr.IsValid()){
		return DR_REFUSED;
	}

	const auto requestResult = m_apiClientCompPtr->SendRequest(requestPtr);
	if (!requestResult){
		SendErrorMessage(0, requestResult.errorMessage, "CRemoteContractDocumentJournalComp");

		return requestResult.errorCategory == imtclientgql::IGqlClient::EC_ACCESS_DENIED ? DR_REFUSED : DR_NOT_ANSWERED;
	}

	QString errorMessage;
	imtclientgql::CClientRequestModelHelpers::ParseError parseError = imtclientgql::CClientRequestModelHelpers::PE_NONE;
	const sdlauth::CContractCommandPayload payload = imtclientgql::CClientRequestModelHelpers::ParseModelResponse<sdlauth::CContractCommandPayload>(
				requestResult.responsePtr->GetResponseData(),
				gqlRequest.GetCommandId(),
				errorMessage,
				&parseError);
	if (parseError == imtclientgql::CClientRequestModelHelpers::PE_INVALID_RESPONSE){
		return DR_NOT_ANSWERED;
	}

	// Valid events not all stored: the same batch is sent again, the stored ones are skipped by their IDs
	if (parseError == imtclientgql::CClientRequestModelHelpers::PE_NONE && payload.success && !*payload.success && payload.isRetryable && *payload.isRetryable){
		SendWarningMessage(0, QStringLiteral("The authorization server could not store all events of the shared documents, they are sent again: %1")
					.arg(payload.errorMessage.value_or(QString())), "CRemoteContractDocumentJournalComp");

		return DR_NOT_ANSWERED;
	}

	if (parseError == imtclientgql::CClientRequestModelHelpers::PE_SERVER_ERROR || !payload.success || !*payload.success){
		SendErrorMessage(0, QStringLiteral("The authorization server refused the events of the shared documents: %1")
					.arg(errorMessage.isEmpty() ? payload.errorMessage.value_or(QString()) : errorMessage), "CRemoteContractDocumentJournalComp");

		return DR_REFUSED;
	}

	return DR_DELIVERED;
}


} // namespace imtauthgql


