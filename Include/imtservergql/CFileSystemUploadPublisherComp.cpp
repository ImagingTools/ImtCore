// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtservergql/CFileSystemUploadPublisherComp.h>


// Qt includes
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>

// ImtCore includes
#include <imtservergql/CFileUploadSdlTools.h>
#include <GeneratedFiles/imtbasesdl/SDL/1.0/CPP/FileSystemUpload.h>


namespace imtservergql
{
namespace
{


/**
	The upload of a subscription request; empty when it is not given.
*/
QByteArray GetSubscribedUploadId(const sdl::V1_0::imtbase::COnFileUploadStateChangedGqlRequest& subscriptionRequest)
{
	const sdl::V1_0::imtbase::OnFileUploadStateChangedRequestArguments& arguments = subscriptionRequest.GetRequestedArguments();
	if (arguments.input.has_value() && arguments.input->uploadId.has_value()){
		return *arguments.input->uploadId;
	}

	return QByteArray();
}


} // namespace


// public methods

// reimplemented (imtgql::IGqlSubscriberController)

bool CFileSystemUploadPublisherComp::RegisterSubscription(
			const QByteArray& subscriptionId,
			const imtgql::CGqlRequest& gqlRequest,
			const imtrest::IRequest& networkRequest,
			QString& errorMessage)
{
	if (!m_stateNotifierCompPtr.IsValid()){
		errorMessage = QStringLiteral("Changes of the uploads are not published");
		SendErrorMessage(0, QStringLiteral("Attribute 'StateNotifier' was not set"), "CFileSystemUploadPublisherComp");

		return false;
	}

	const sdl::V1_0::imtbase::COnFileUploadStateChangedGqlRequest subscriptionRequest(gqlRequest, false);
	if (!subscriptionRequest.IsValid() || GetSubscribedUploadId(subscriptionRequest).isEmpty()){
		errorMessage = QStringLiteral("The subscription request is invalid");

		return false;
	}

	return BaseClass::RegisterSubscription(subscriptionId, gqlRequest, networkRequest, errorMessage);
}


// reimplemented (imtfile::IFileUploadStateListener)

void CFileSystemUploadPublisherComp::OnFileUploadStateChanged(
			const QByteArray& watchId,
			const QByteArray& uploadId,
			imtfile::IFileUploadProvider::UploadState state,
			const QString& message)
{
	sdl::V1_0::imtbase::CFileUploadStateEvent event;
	event.uploadId = uploadId;
	event.uploadState = CFileUploadSdlTools::ToSdlState(state);
	if (!message.isEmpty()){
		event.message = message;
	}

	QJsonObject eventObject;
	if (!event.WriteToJsonObject(eventObject)){
		SendErrorMessage(0, QStringLiteral("Unable to write the change of the upload '%1'").arg(QString::fromUtf8(uploadId)), "CFileSystemUploadPublisherComp");

		return;
	}

	PublishWatchEvent(
				watchId,
				sdl::V1_0::imtbase::COnFileUploadStateChangedGqlRequest::GetCommandId(),
				QJsonDocument(eventObject).toJson(QJsonDocument::Compact));
}


// protected methods

// reimplemented (imtservergql::CGqlWatchPublisherCompBase)

bool CFileSystemUploadPublisherComp::AddWatch(const imtgql::CGqlRequest& gqlRequest, QByteArray& watchId, QString& errorMessage)
{
	// The notifier finds the upload of the user of this subscription request
	const sdl::V1_0::imtbase::COnFileUploadStateChangedGqlRequest subscriptionRequest(gqlRequest, false);

	return m_stateNotifierCompPtr->AddUploadWatch(GetSubscribedUploadId(subscriptionRequest), *this, watchId, errorMessage);
}


void CFileSystemUploadPublisherComp::RemoveWatch(const QByteArray& watchId)
{
	if (m_stateNotifierCompPtr.IsValid()){
		m_stateNotifierCompPtr->RemoveUploadWatch(watchId);
	}
}


} // namespace imtservergql
