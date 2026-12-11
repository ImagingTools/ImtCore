// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtservergql/CFileSystemUploadControllerComp.h>


// ImtCore includes
#include <imtgql/CGqlRequestContextManager.h>
#include <imtservergql/CFileUploadSdlTools.h>
#include <GeneratedFiles/imtbasesdl/SDL/1.0/CPP/FileSystemUpload.h>


namespace imtservergql
{
namespace
{


using Status = imtfile::IFileUploadProvider::Status;


// The refusal of the operations of the uploads without a provider of the uploads
QString GetUploadsNotSupportedMessage()
{
	return QStringLiteral("Uploads are not supported");
}


/**
	The upload of an input of the operations of an upload; empty when it is not given.
*/
QByteArray GetUploadId(const istd::TNullableValue<sdl::V1_0::imtbase::CFileUploadIdInput>& input)
{
	if (input.has_value() && input->uploadId.has_value()){
		return *input->uploadId;
	}

	return {};
}


/**
	Moves the message of a provider from the error output of the handler into the payload: a refusal of an upload is the status of
	the payload, not an error of the request. The provider writes its message into the error output itself, so that a provider
	that sends the request on to another server reports a 401 of that server for the token of the request
	(imtgql::CGqlRequestContextManager::SetForwardedError). Such a 401 stays an error of the request: the servlet answers 401, and
	the client renews its credentials.
	\return \c false when the request is not authorized: the error output stays
*/
bool MoveMessageToPayload(QString& errorMessage, istd::TNullableValue<QString>& payloadMessage)
{
	if (imtgql::CGqlRequestContextManager::IsForwardedUnauthorized(errorMessage)){
		return false;
	}

	if (!errorMessage.isEmpty()){
		payloadMessage = errorMessage;
		errorMessage.clear();
	}

	return true;
}


// In UTC, as the schema says: a provider may give the local time of its machine
QString ToUtcText(const QDateTime& dateTime)
{
	return dateTime.toUTC().toString(Qt::ISODate);
}


// Like the entries of an empty folder in FileSystem.sdl, an empty list is not sent at all
void SetAlternativeUrls(const QStringList& urls, istd::TNullableValue<imtsdl::TElementList<QString>>& alternativeUrls)
{
	if (!urls.isEmpty()){
		imtsdl::TElementList<QString> urlList;
		urlList.FromList(urls);
		alternativeUrls = urlList;
	}
}


} // namespace


// protected methods

imtfile::IFileSystemFolderCreator* CFileSystemUploadControllerComp::GetFolderCreator() const
{
	return m_folderCreatorCompPtr.IsValid() ? m_folderCreatorCompPtr.GetPtr() : nullptr;
}


imtfile::IFileUploadProvider* CFileSystemUploadControllerComp::GetUploadProvider() const
{
	return m_uploadProviderCompPtr.IsValid() ? m_uploadProviderCompPtr.GetPtr() : nullptr;
}


// reimplemented (sdl::V1_0::imtbase::CFileSystemUploadGqlHandlerCompBase)

sdl::V1_0::imtbase::CFileUploadStatusPayload CFileSystemUploadControllerComp::OnGetFileUploadStatus(
			const sdl::V1_0::imtbase::CGetFileUploadStatusGqlRequest& getFileUploadStatusRequest,
			const ::imtgql::CGqlRequest& /*gqlRequest*/,
			QString& errorMessage) const
{
	sdl::V1_0::imtbase::CFileUploadStatusPayload response;

	const imtfile::IFileUploadProvider* providerPtr = GetUploadProvider();
	if (providerPtr == nullptr){
		errorMessage = GetUploadsNotSupportedMessage();

		return response;
	}

	const QByteArray uploadId = GetUploadId(getFileUploadStatusRequest.GetRequestedArguments().input);

	imtfile::IFileUploadProvider::UploadStatus uploadStatus;
	const Status status = providerPtr->GetUploadStatus(uploadId, uploadStatus, errorMessage);
	if (!MoveMessageToPayload(errorMessage, response.message)){
		return response;
	}

	response.status = CFileUploadSdlTools::ToSdlStatus(status);
	response.uploadId = uploadId;
	if (status == Status::Ok){
		response.uploadState = CFileUploadSdlTools::ToSdlState(uploadStatus.state);
		if (uploadStatus.expiresAt.isValid()){
			response.expiresAt = ToUtcText(uploadStatus.expiresAt);
		}
	}

	return response;
}


sdl::V1_0::imtbase::CCreateFileSystemFolderPayload CFileSystemUploadControllerComp::OnCreateFileSystemFolder(
			const sdl::V1_0::imtbase::CCreateFileSystemFolderGqlRequest& createFileSystemFolderRequest,
			const ::imtgql::CGqlRequest& /*gqlRequest*/,
			QString& errorMessage) const
{
	sdl::V1_0::imtbase::CCreateFileSystemFolderPayload response;

	imtfile::IFileSystemFolderCreator* creatorPtr = GetFolderCreator();
	if (creatorPtr == nullptr){
		errorMessage = QStringLiteral("Creating folders is not supported");

		return response;
	}

	QString path;
	const sdl::V1_0::imtbase::CreateFileSystemFolderRequestArguments& arguments = createFileSystemFolderRequest.GetRequestedArguments();
	if (arguments.input && arguments.input->path){
		path = *arguments.input->path;
	}

	// The message of the creator is meant for the client, see IFileSystemFolderCreator
	QString folderPath;
	if (!creatorPtr->CreateFolder(path, folderPath, errorMessage)){
		// Without a message the answer would pass for a success without a path
		if (errorMessage.isEmpty()){
			errorMessage = QStringLiteral("Unable to create the folder '%1'").arg(path);
		}

		return response;
	}

	response.path = folderPath;

	return response;
}


sdl::V1_0::imtbase::CBeginFileUploadPayload CFileSystemUploadControllerComp::OnBeginFileUpload(
			const sdl::V1_0::imtbase::CBeginFileUploadGqlRequest& beginFileUploadRequest,
			const ::imtgql::CGqlRequest& /*gqlRequest*/,
			QString& errorMessage) const
{
	sdl::V1_0::imtbase::CBeginFileUploadPayload response;

	imtfile::IFileUploadProvider* providerPtr = GetUploadProvider();
	if (providerPtr == nullptr){
		errorMessage = GetUploadsNotSupportedMessage();

		return response;
	}

	imtfile::IFileUploadProvider::UploadRequest request;
	const sdl::V1_0::imtbase::BeginFileUploadRequestArguments& arguments = beginFileUploadRequest.GetRequestedArguments();
	if (arguments.input.has_value()){
		const sdl::V1_0::imtbase::CBeginFileUploadInput& input = *arguments.input;
		if (input.path.has_value()){
			request.path = *input.path;
		}
		if (input.newVersion.has_value()){
			request.isNewVersion = *input.newVersion;
		}
		if (input.size.has_value()){
			request.size = *input.size;
		}
		if (input.sha256.has_value()){
			request.sha256 = *input.sha256;
		}
		if (input.mimeType.has_value()){
			request.mimeType = *input.mimeType;
		}
		if (input.description.has_value()){
			request.description = *input.description;
		}
		if (input.versionComment.has_value()){
			request.versionComment = *input.versionComment;
		}
		if (input.allowSameContent.has_value()){
			request.isSameContentAllowed = *input.allowSameContent;
		}
		if (input.idempotencyKey.has_value()){
			request.idempotencyKey = *input.idempotencyKey;
		}
	}

	imtfile::IFileUploadProvider::UploadDescriptor upload;
	const Status status = providerPtr->BeginUpload(request, upload, errorMessage);
	if (!MoveMessageToPayload(errorMessage, response.message)){
		return response;
	}

	response.status = CFileUploadSdlTools::ToSdlStatus(status);
	if (status == Status::Ok){
		sdl::V1_0::imtbase::CFileUploadDescriptor descriptor;
		descriptor.uploadId = upload.uploadId;
		if (upload.versionNumber > 0){
			descriptor.versionNumber = upload.versionNumber;
		}
		descriptor.ticket = QString::fromUtf8(upload.target.ticket);
		descriptor.url = upload.target.url;
		SetAlternativeUrls(upload.target.alternativeUrls, descriptor.alternativeUrls);
		descriptor.chunkSize = upload.chunkSize;
		descriptor.maxChunkSize = upload.maxChunkSize;
		if (upload.expiresAt.isValid()){
			descriptor.expiresAt = ToUtcText(upload.expiresAt);
		}
		if (upload.target.ticketExpiresAt.isValid()){
			descriptor.ticketExpiresAt = ToUtcText(upload.target.ticketExpiresAt);
		}
		response.upload = descriptor;
	}

	return response;
}


sdl::V1_0::imtbase::CFileUploadTicketPayload CFileSystemUploadControllerComp::OnRenewFileUploadTicket(
			const sdl::V1_0::imtbase::CRenewFileUploadTicketGqlRequest& renewFileUploadTicketRequest,
			const ::imtgql::CGqlRequest& /*gqlRequest*/,
			QString& errorMessage) const
{
	sdl::V1_0::imtbase::CFileUploadTicketPayload response;

	imtfile::IFileUploadProvider* providerPtr = GetUploadProvider();
	if (providerPtr == nullptr){
		errorMessage = GetUploadsNotSupportedMessage();

		return response;
	}

	const QByteArray uploadId = GetUploadId(renewFileUploadTicketRequest.GetRequestedArguments().input);

	imtfile::IFileUploadProvider::UploadTarget target;
	const Status status = providerPtr->RenewUploadTicket(uploadId, target, errorMessage);
	if (!MoveMessageToPayload(errorMessage, response.message)){
		return response;
	}

	response.status = CFileUploadSdlTools::ToSdlStatus(status);
	if (status == Status::Ok){
		response.ticket = QString::fromUtf8(target.ticket);
		response.url = target.url;
		SetAlternativeUrls(target.alternativeUrls, response.alternativeUrls);
		if (target.ticketExpiresAt.isValid()){
			response.ticketExpiresAt = ToUtcText(target.ticketExpiresAt);
		}
	}

	return response;
}


sdl::V1_0::imtbase::CCancelFileUploadPayload CFileSystemUploadControllerComp::OnCancelFileUpload(
			const sdl::V1_0::imtbase::CCancelFileUploadGqlRequest& cancelFileUploadRequest,
			const ::imtgql::CGqlRequest& /*gqlRequest*/,
			QString& errorMessage) const
{
	sdl::V1_0::imtbase::CCancelFileUploadPayload response;

	imtfile::IFileUploadProvider* providerPtr = GetUploadProvider();
	if (providerPtr == nullptr){
		errorMessage = GetUploadsNotSupportedMessage();

		return response;
	}

	const QByteArray uploadId = GetUploadId(cancelFileUploadRequest.GetRequestedArguments().input);

	const Status status = providerPtr->CancelUpload(uploadId, errorMessage);
	if (!MoveMessageToPayload(errorMessage, response.message)){
		return response;
	}

	response.status = CFileUploadSdlTools::ToSdlStatus(status);

	return response;
}


} // namespace imtservergql
