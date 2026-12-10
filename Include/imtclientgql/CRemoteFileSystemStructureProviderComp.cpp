// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtclientgql/CRemoteFileSystemStructureProviderComp.h>
#include <GeneratedFiles/imtbasesdl/SDL/1.0/CPP/FileSystem.h>
#include <GeneratedFiles/imtbasesdl/SDL/1.0/CPP/FileSystemUpload.h>

// Qt includes
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QJsonArray>
#include <QtCore/QDateTime>

// STL includes
#include <utility>

// ImtCore includes
#include <imtgql/CGqlRequest.h>
#include <imtgql/CGqlFieldObject.h>
#include <imtgql/CGqlRequestContextManager.h>
#include <imtclientgql/TClientRequestManagerCompWrap.h>
#include <imtservergql/CFileUploadSdlTools.h>


namespace imtclientgql
{
namespace
{


// One more attempt after a refused token: the session signs in again for it
constexpr int s_sessionAttemptCount = 2;


// The root of the remote file service has no parent to look it up in
bool IsRootPath(const QString& path)
{
	return path.isEmpty() || path == QStringLiteral("/");
}


QString TrimTrailingSeparators(const QString& path)
{
	QString retVal = path;
	while (retVal.endsWith(QLatin1Char('/'))){
		retVal.chop(1);
	}

	return retVal;
}


/**
	A bare Windows drive prefix like "C:", the root of a drive without its separator. Another path that ends with ':' is no
	root: a name on Linux can end with it ("/data/report:").
*/
bool IsDrivePrefix(const QString& path)
{
	if (path.size() != 2 || path[1] != QLatin1Char(':')){
		return false;
	}

	const QChar driveLetter = path[0].toUpper();

	return driveLetter >= QLatin1Char('A') && driveLetter <= QLatin1Char('Z');
}


/**
	Parent of a path of the remote file service, found by '/' whatever the OS of this side:
	"/A/B" -> "/A", "/A" -> "/", "C:/A" -> "C:/", "C:/" -> "" (the drives root).
*/
QString GetParentPath(const QString& path)
{
	const QString trimmedPath = TrimTrailingSeparators(path);
	const qsizetype separatorIndex = trimmedPath.lastIndexOf(QLatin1Char('/'));
	if (separatorIndex < 0){
		return QString();
	}

	// A root keeps its separator: "/" and a drive root like "C:/"
	QString parentPath = trimmedPath.left(separatorIndex);
	if (parentPath.isEmpty() || IsDrivePrefix(parentPath)){
		return trimmedPath.left(separatorIndex + 1);
	}

	return parentPath;
}


/**
	A path in the form the listing gives it: without a trailing '/', except the one of a root ("/", "C:/").
	A name cannot contain '/', so the cut changes no path; '\\' is not converted: it is a character of a name on Linux.
*/
QString GetListedPath(const QString& path)
{
	QString trimmedPath = TrimTrailingSeparators(path);
	if (trimmedPath.isEmpty() || IsDrivePrefix(trimmedPath)){
		return trimmedPath + QLatin1Char('/');
	}

	return trimmedPath;
}


// Last segment of a path: "/A/B" -> "B", "C:/" -> "C:", "/" -> ""
QString GetPathName(const QString& path)
{
	const QString trimmedPath = TrimTrailingSeparators(path);

	return trimmedPath.mid(trimmedPath.lastIndexOf(QLatin1Char('/')) + 1);
}


// What the caller learns when the remote file service cannot be asked: the reason stays in the log
QString GetListingFailure(const QString& path)
{
	return IsRootPath(path)
				? QStringLiteral("Unable to get the entries of the root folder")
				: QStringLiteral("Unable to get the entries of '%1'").arg(path);
}


/**
	The fields of a payload of an upload operation: its status and its message, and the given ones.
*/
void AddStatusFields(imtgql::CGqlRequest& gqlRequest, const QStringList& fields = QStringList())
{
	using StatusFields = sdl::V1_0::imtbase::CCancelFileUploadPayload::CancelFileUploadPayloadFields;
	gqlRequest.AddSimpleField(StatusFields::Status.toUtf8());
	gqlRequest.AddSimpleField(StatusFields::Message.toUtf8());
	for (const QString& field : fields){
		gqlRequest.AddSimpleField(field.toUtf8());
	}
}


/**
	The ticket and the URLs of a payload (FileUploadDescriptor, FileUploadTicketPayload).
*/
template <class Payload>
imtfile::IFileUploadProvider::UploadTarget GetUploadTarget(const Payload& payload)
{
	imtfile::IFileUploadProvider::UploadTarget retVal;
	if (payload.ticket.has_value()){
		retVal.ticket = payload.ticket->toUtf8();
	}
	if (payload.url.has_value()){
		retVal.url = *payload.url;
	}
	if (payload.alternativeUrls.has_value()){
		retVal.alternativeUrls = payload.alternativeUrls->ToList();
	}
	if (payload.ticketExpiresAt.has_value()){
		retVal.ticketExpiresAt = QDateTime::fromString(*payload.ticketExpiresAt, Qt::ISODate);
	}

	return retVal;
}


} // namespace


// public methods

// reimplemented (imtfile::IFileSystemStructureProvider)

bool CRemoteFileSystemStructureProviderComp::GetEntries(
			const FileSystemQuery& query,
			FileSystemListing& result,
			QString& error) const
{
	return SendGetEntries(query, GetListingFailure(query.path), result, error);
}


bool CRemoteFileSystemStructureProviderComp::Stat(
			const QString& path,
			FileSystemEntry& entry,
			QString& error) const
{
	entry = FileSystemEntry();

	const QString listedPath = path.isEmpty() ? path : GetListedPath(path);

	// The root is a folder when it can be listed
	if (IsRootPath(listedPath)){
		FileSystemQuery query;
		query.path = listedPath;

		FileSystemListing listing;
		if (!SendGetEntries(query, GetListingFailure(path), listing, error)){
			return false;
		}

		entry.name = GetPathName(listing.resolvedPath);
		entry.path = listing.resolvedPath;
		entry.type = FileSystemEntry::Type::Dir;

		return true;
	}

	// Any other path is looked up in the listing of its parent. The parent is found by '/',
	// not by the rules of the local OS, and the entry only by its whole path as the listing gives it:
	// another spelling of the path (backslashes, letter case) is not found, see IFileSystemStructureProvider::Stat
	FileSystemQuery query;
	query.path = GetParentPath(listedPath);

	FileSystemListing listing;
	if (!SendGetEntries(query, QStringLiteral("Unable to get the entry '%1'").arg(path), listing, error)){
		return false;
	}

	for (const FileSystemEntry& candidate : std::as_const(listing.entries)){
		if (candidate.path == listedPath){
			entry = candidate;

			return true;
		}
	}

	error = QStringLiteral("Path '%1' was not found on the remote file service").arg(path);

	return false;
}


// reimplemented (imtfile::IFileDownloadLinkProvider)

bool CRemoteFileSystemStructureProviderComp::GetDownloadLink(
			const QString& path,
			DownloadLink& link,
			QString& error) const
{
	link = DownloadLink();
	error.clear();

	const QString failureMessage = QStringLiteral("Unable to get a download link for '%1'").arg(path);

	sdl::V1_0::imtbase::GetDownloadLinkRequestArguments arguments;
	arguments.input.emplace();
	arguments.input->path = path;

	imtgql::CGqlRequest gqlRequest;
	if (!sdl::V1_0::imtbase::CGetDownloadLinkGqlRequest::SetupGqlRequest(gqlRequest, arguments)){
		ReportFailure(QStringLiteral("Unable to build GetDownloadLink request"), failureMessage, error);

		return false;
	}

	// Every field of the link; the names come from the SDL types
	/// \todo Inspect this problem and use the SDL types, instead of manually specifying the fields(GQL).
	using PayloadFields = sdl::V1_0::imtbase::CGetDownloadLinkPayload::GetDownloadLinkPayloadFields;
	using DownloadLinkFields = sdl::V1_0::imtbase::CDownloadLink::DownloadLinkFields;
	imtgql::CGqlFieldObject linkFields;
	linkFields.InsertField(DownloadLinkFields::Url.toUtf8());
	linkFields.InsertField(DownloadLinkFields::AlternativeUrls.toUtf8());
	linkFields.InsertField(DownloadLinkFields::ExpiresAt.toUtf8());
	linkFields.InsertField(DownloadLinkFields::Size.toUtf8());
	linkFields.InsertField(DownloadLinkFields::Sha256.toUtf8());
	linkFields.InsertField(DownloadLinkFields::Etag.toUtf8());
	gqlRequest.AddField(PayloadFields::Link.toUtf8(), linkFields);

	QJsonObject commandData;
	if (!SendRequest(gqlRequest, failureMessage, commandData, error)){
		return false;
	}

	sdl::V1_0::imtbase::CGetDownloadLinkPayload payload;
	if (!payload.ReadFromJsonObject(commandData) || !payload.link.has_value()){
		ReportFailure(QStringLiteral("Unable to parse remote GetDownloadLink payload"), failureMessage, error);

		return false;
	}

	const sdl::V1_0::imtbase::CDownloadLink& sdlLink = *payload.link;
	if (sdlLink.url.has_value()){
		link.url = *sdlLink.url;
	}
	if (sdlLink.alternativeUrls.has_value()){
		link.alternativeUrls = sdlLink.alternativeUrls->ToList();
	}
	if (sdlLink.expiresAt.has_value()){
		link.expiresAt = QDateTime::fromString(*sdlLink.expiresAt, Qt::ISODate);
	}
	if (sdlLink.size.has_value()){
		link.size = *sdlLink.size;
	}
	if (sdlLink.sha256.has_value()){
		link.sha256 = *sdlLink.sha256;
	}
	if (sdlLink.etag.has_value()){
		link.etag = *sdlLink.etag;
	}

	return true;
}


// reimplemented (imtfile::IFileSystemFolderCreator)

bool CRemoteFileSystemStructureProviderComp::CreateFolder(const QString& path, QString& folderPath, QString& error)
{
	folderPath.clear();
	error.clear();

	const QString failureMessage = QStringLiteral("Unable to create the folder '%1'").arg(path);

	sdl::V1_0::imtbase::CreateFileSystemFolderRequestArguments arguments;
	arguments.input.emplace();
	arguments.input->path = path;

	// The schema declares the operation in Mutation; SetupGqlRequest() does not set the type
	imtgql::CGqlRequest gqlRequest(imtgql::IGqlRequest::RT_MUTATION);
	if (!sdl::V1_0::imtbase::CCreateFileSystemFolderGqlRequest::SetupGqlRequest(gqlRequest, arguments)){
		ReportFailure(QStringLiteral("Unable to build CreateFileSystemFolder request"), failureMessage, error);

		return false;
	}

	using PayloadFields = sdl::V1_0::imtbase::CCreateFileSystemFolderPayload::CreateFileSystemFolderPayloadFields;
	gqlRequest.AddSimpleField(PayloadFields::Path.toUtf8());

	QJsonObject commandData;
	if (!SendRequest(gqlRequest, failureMessage, commandData, error)){
		return false;
	}

	sdl::V1_0::imtbase::CCreateFileSystemFolderPayload payload;
	if (!payload.ReadFromJsonObject(commandData) || !payload.path.has_value()){
		ReportFailure(QStringLiteral("Unable to parse remote CreateFileSystemFolder payload"), failureMessage, error);

		return false;
	}

	folderPath = *payload.path;

	return true;
}


// reimplemented (imtfile::IFileUploadProvider)

imtfile::IFileUploadProvider::Status CRemoteFileSystemStructureProviderComp::BeginUpload(
			const UploadRequest& request,
			UploadDescriptor& upload,
			QString& message)
{
	upload = UploadDescriptor();
	message.clear();

	const QString failureMessage = QStringLiteral("Unable to begin the upload of '%1'").arg(request.path);

	// The optional fields go only when they are set: a remote side takes its defaults for the others
	sdl::V1_0::imtbase::BeginFileUploadRequestArguments arguments;
	arguments.input.emplace();
	arguments.input->path = request.path;
	arguments.input->size = request.size;
	if (request.isNewVersion){
		arguments.input->newVersion = true;
	}
	if (!request.sha256.isEmpty()){
		arguments.input->sha256 = request.sha256;
	}
	if (!request.mimeType.isEmpty()){
		arguments.input->mimeType = request.mimeType;
	}
	if (!request.description.isEmpty()){
		arguments.input->description = request.description;
	}
	if (!request.versionComment.isEmpty()){
		arguments.input->versionComment = request.versionComment;
	}
	if (request.isSameContentAllowed){
		arguments.input->allowSameContent = true;
	}
	if (!request.idempotencyKey.isEmpty()){
		arguments.input->idempotencyKey = request.idempotencyKey;
	}

	imtgql::CGqlRequest gqlRequest(imtgql::IGqlRequest::RT_MUTATION);
	if (!sdl::V1_0::imtbase::CBeginFileUploadGqlRequest::SetupGqlRequest(gqlRequest, arguments)){
		ReportFailure(QStringLiteral("Unable to build BeginFileUpload request"), failureMessage, message);

		return Status::InternalError;
	}

	// Every field of the descriptor; the names come from the SDL types
	using PayloadFields = sdl::V1_0::imtbase::CBeginFileUploadPayload::BeginFileUploadPayloadFields;
	using DescriptorFields = sdl::V1_0::imtbase::CFileUploadDescriptor::FileUploadDescriptorFields;
	AddStatusFields(gqlRequest);
	imtgql::CGqlFieldObject uploadFields;
	uploadFields.InsertField(DescriptorFields::UploadId.toUtf8());
	uploadFields.InsertField(DescriptorFields::VersionNumber.toUtf8());
	uploadFields.InsertField(DescriptorFields::Ticket.toUtf8());
	uploadFields.InsertField(DescriptorFields::Url.toUtf8());
	uploadFields.InsertField(DescriptorFields::AlternativeUrls.toUtf8());
	uploadFields.InsertField(DescriptorFields::ChunkSize.toUtf8());
	uploadFields.InsertField(DescriptorFields::MaxChunkSize.toUtf8());
	uploadFields.InsertField(DescriptorFields::ExpiresAt.toUtf8());
	uploadFields.InsertField(DescriptorFields::TicketExpiresAt.toUtf8());
	gqlRequest.AddField(PayloadFields::Upload.toUtf8(), uploadFields);

	QJsonObject commandData;
	if (!SendRequest(gqlRequest, failureMessage, commandData, message)){
		return Status::InternalError;
	}

	sdl::V1_0::imtbase::CBeginFileUploadPayload payload;
	if (!payload.ReadFromJsonObject(commandData) || !payload.status.has_value()){
		ReportFailure(QStringLiteral("Unable to parse remote BeginFileUpload payload"), failureMessage, message);

		return Status::InternalError;
	}

	if (payload.message.has_value()){
		message = *payload.message;
	}

	const Status status = imtservergql::CFileUploadSdlTools::FromSdlStatus(*payload.status);
	if (status != Status::Ok){
		return status;
	}

	if (!payload.upload.has_value()){
		ReportFailure(QStringLiteral("The remote BeginFileUpload payload has no descriptor"), failureMessage, message);

		return Status::InternalError;
	}

	const sdl::V1_0::imtbase::CFileUploadDescriptor& descriptor = *payload.upload;
	if (descriptor.uploadId.has_value()){
		upload.uploadId = *descriptor.uploadId;
	}
	if (descriptor.versionNumber.has_value()){
		upload.versionNumber = *descriptor.versionNumber;
	}
	upload.target = GetUploadTarget(descriptor);
	if (descriptor.chunkSize.has_value()){
		upload.chunkSize = *descriptor.chunkSize;
	}
	if (descriptor.maxChunkSize.has_value()){
		upload.maxChunkSize = *descriptor.maxChunkSize;
	}
	if (descriptor.expiresAt.has_value()){
		upload.expiresAt = QDateTime::fromString(*descriptor.expiresAt, Qt::ISODate);
	}

	return Status::Ok;
}


imtfile::IFileUploadProvider::Status CRemoteFileSystemStructureProviderComp::RenewUploadTicket(
			const QByteArray& uploadId,
			UploadTarget& target,
			QString& message)
{
	target = UploadTarget();
	message.clear();

	const QString failureMessage = QStringLiteral("Unable to renew the ticket of the upload '%1'").arg(QString::fromUtf8(uploadId));

	sdl::V1_0::imtbase::RenewFileUploadTicketRequestArguments arguments;
	arguments.input.emplace();
	arguments.input->uploadId = uploadId;

	imtgql::CGqlRequest gqlRequest(imtgql::IGqlRequest::RT_MUTATION);
	if (!sdl::V1_0::imtbase::CRenewFileUploadTicketGqlRequest::SetupGqlRequest(gqlRequest, arguments)){
		ReportFailure(QStringLiteral("Unable to build RenewFileUploadTicket request"), failureMessage, message);

		return Status::InternalError;
	}

	using PayloadFields = sdl::V1_0::imtbase::CFileUploadTicketPayload::FileUploadTicketPayloadFields;
	AddStatusFields(gqlRequest, {PayloadFields::Ticket, PayloadFields::Url, PayloadFields::AlternativeUrls, PayloadFields::TicketExpiresAt});

	QJsonObject commandData;
	if (!SendRequest(gqlRequest, failureMessage, commandData, message)){
		return Status::InternalError;
	}

	sdl::V1_0::imtbase::CFileUploadTicketPayload payload;
	if (!payload.ReadFromJsonObject(commandData) || !payload.status.has_value()){
		ReportFailure(QStringLiteral("Unable to parse remote RenewFileUploadTicket payload"), failureMessage, message);

		return Status::InternalError;
	}

	if (payload.message.has_value()){
		message = *payload.message;
	}

	const Status status = imtservergql::CFileUploadSdlTools::FromSdlStatus(*payload.status);
	if (status == Status::Ok){
		target = GetUploadTarget(payload);
	}

	return status;
}


imtfile::IFileUploadProvider::Status CRemoteFileSystemStructureProviderComp::CancelUpload(const QByteArray& uploadId, QString& message)
{
	message.clear();

	const QString failureMessage = QStringLiteral("Unable to cancel the upload '%1'").arg(QString::fromUtf8(uploadId));

	sdl::V1_0::imtbase::CancelFileUploadRequestArguments arguments;
	arguments.input.emplace();
	arguments.input->uploadId = uploadId;

	imtgql::CGqlRequest gqlRequest(imtgql::IGqlRequest::RT_MUTATION);
	if (!sdl::V1_0::imtbase::CCancelFileUploadGqlRequest::SetupGqlRequest(gqlRequest, arguments)){
		ReportFailure(QStringLiteral("Unable to build CancelFileUpload request"), failureMessage, message);

		return Status::InternalError;
	}

	AddStatusFields(gqlRequest);

	QJsonObject commandData;
	if (!SendRequest(gqlRequest, failureMessage, commandData, message)){
		return Status::InternalError;
	}

	sdl::V1_0::imtbase::CCancelFileUploadPayload payload;
	if (!payload.ReadFromJsonObject(commandData) || !payload.status.has_value()){
		ReportFailure(QStringLiteral("Unable to parse remote CancelFileUpload payload"), failureMessage, message);

		return Status::InternalError;
	}

	if (payload.message.has_value()){
		message = *payload.message;
	}

	return imtservergql::CFileUploadSdlTools::FromSdlStatus(*payload.status);
}


imtfile::IFileUploadProvider::Status CRemoteFileSystemStructureProviderComp::GetUploadStatus(
			const QByteArray& uploadId,
			UploadStatus& status,
			QString& message) const
{
	status = UploadStatus();
	message.clear();

	const QString failureMessage = QStringLiteral("Unable to get the state of the upload '%1'").arg(QString::fromUtf8(uploadId));

	sdl::V1_0::imtbase::GetFileUploadStatusRequestArguments arguments;
	arguments.input.emplace();
	arguments.input->uploadId = uploadId;

	imtgql::CGqlRequest gqlRequest;
	if (!sdl::V1_0::imtbase::CGetFileUploadStatusGqlRequest::SetupGqlRequest(gqlRequest, arguments)){
		ReportFailure(QStringLiteral("Unable to build GetFileUploadStatus request"), failureMessage, message);

		return Status::InternalError;
	}

	using PayloadFields = sdl::V1_0::imtbase::CFileUploadStatusPayload::FileUploadStatusPayloadFields;
	AddStatusFields(gqlRequest, {PayloadFields::UploadId, PayloadFields::UploadState, PayloadFields::ExpiresAt});

	QJsonObject commandData;
	if (!SendRequest(gqlRequest, failureMessage, commandData, message)){
		return Status::InternalError;
	}

	sdl::V1_0::imtbase::CFileUploadStatusPayload payload;
	if (!payload.ReadFromJsonObject(commandData) || !payload.status.has_value()){
		ReportFailure(QStringLiteral("Unable to parse remote GetFileUploadStatus payload"), failureMessage, message);

		return Status::InternalError;
	}

	if (payload.message.has_value()){
		message = *payload.message;
	}

	const Status requestStatus = imtservergql::CFileUploadSdlTools::FromSdlStatus(*payload.status);
	if (requestStatus != Status::Ok){
		return requestStatus;
	}

	if (!payload.uploadState.has_value()){
		ReportFailure(QStringLiteral("The remote GetFileUploadStatus payload has no state"), failureMessage, message);

		return Status::InternalError;
	}

	status.state = imtservergql::CFileUploadSdlTools::FromSdlState(*payload.uploadState);
	if (payload.expiresAt.has_value()){
		status.expiresAt = QDateTime::fromString(*payload.expiresAt, Qt::ISODate);
	}

	return Status::Ok;
}


// private methods

bool CRemoteFileSystemStructureProviderComp::SendGetEntries(
			const FileSystemQuery& query,
			const QString& failureMessage,
			FileSystemListing& result,
			QString& error) const
{
	result = FileSystemListing();
	error.clear();

	imtgql::CGqlRequest gqlRequest;

	sdl::V1_0::imtbase::GetFileSystemEntriesRequestArguments arguments;
	arguments.input.emplace();
	arguments.input->path = query.path;
	if (query.offset > 0){
		arguments.input->offset = query.offset;
	}
	if (query.limit > 0){
		arguments.input->limit = query.limit;
	}
	if (!query.nameFilter.isEmpty()){
		arguments.input->nameFilter = query.nameFilter;
	}
	if (!query.extensions.isEmpty()){
		// Forward as the same ';'-separated wire string the controller expects.
		arguments.input->extensionFilter = query.extensions.join(QLatin1Char(';'));
	}
	// Always send sort so the remote side does not fall back to its default while
	// the caller asked for Date/Size descending, etc.
	switch (query.sortBy){
	case imtfile::IFileSystemStructureProvider::SortBy::Date:
		arguments.input->sortBy = sdl::V1_0::imtbase::FileSystemSortBy::Date;
		break;
	case imtfile::IFileSystemStructureProvider::SortBy::Size:
		arguments.input->sortBy = sdl::V1_0::imtbase::FileSystemSortBy::Size;
		break;
	case imtfile::IFileSystemStructureProvider::SortBy::Name:
	default:
		arguments.input->sortBy = sdl::V1_0::imtbase::FileSystemSortBy::Name;
		break;
	}
	arguments.input->sortAscending = query.sortAscending;
	// Sent only when asked for: a remote side of a former version does not know the field.
	if (query.folderSizes){
		arguments.input->folderSizes = true;
	}

	if (!sdl::V1_0::imtbase::CGetFileSystemEntriesGqlRequest::SetupGqlRequest(gqlRequest, arguments)){
		ReportFailure(QStringLiteral("Unable to build GetFileSystemEntries request"), failureMessage, error);

		return false;
	}

	// Ensure selection set includes all payload fields; the names come from the SDL types.
	using PayloadFields = sdl::V1_0::imtbase::CGetFileSystemEntriesPayload::GetFileSystemEntriesPayloadFields;
	using EntryFields = sdl::V1_0::imtbase::CFileSystemEntry::FileSystemEntryFields;
	gqlRequest.AddSimpleField(PayloadFields::Path.toUtf8());
	gqlRequest.AddSimpleField(PayloadFields::ParentPath.toUtf8());
	gqlRequest.AddSimpleField(PayloadFields::TotalCount.toUtf8());
	gqlRequest.AddSimpleField(PayloadFields::HasMore.toUtf8());

	imtgql::CGqlFieldObject entriesFields;
	entriesFields.InsertField(EntryFields::Name.toUtf8());
	entriesFields.InsertField(EntryFields::Path.toUtf8());
	entriesFields.InsertField(EntryFields::EntryType.toUtf8());
	entriesFields.InsertField(EntryFields::Size.toUtf8());
	entriesFields.InsertField(EntryFields::LastModified.toUtf8());
	entriesFields.InsertField(EntryFields::TotalBytes.toUtf8());
	entriesFields.InsertField(EntryFields::FreeBytes.toUtf8());
	gqlRequest.AddField(PayloadFields::Entries.toUtf8(), entriesFields);

	QJsonObject commandData;
	if (!SendRequest(gqlRequest, failureMessage, commandData, error)){
		return false;
	}

	sdl::V1_0::imtbase::CGetFileSystemEntriesPayload payload;
	if (!payload.ReadFromJsonObject(commandData)){
		ReportFailure(QStringLiteral("Unable to parse remote GetFileSystemEntries payload"), failureMessage, error);

		return false;
	}

	if (payload.path.has_value()){
		result.resolvedPath = *payload.path;
	}
	// Presence, not emptiness, means "a parent exists" - an empty parentPath
	// addresses the virtual drives root that sits above "C:/".
	result.hasParent = payload.parentPath.has_value();
	if (payload.parentPath.has_value()){
		result.parentPath = *payload.parentPath;
	}
	if (payload.totalCount.has_value()){
		result.totalCount = *payload.totalCount;
	}
	if (payload.hasMore.has_value()){
		result.hasMore = *payload.hasMore;
	}

	if (payload.entries.has_value()){
		const QList<sdl::V1_0::imtbase::CFileSystemEntry> sdlEntries = payload.entries->ToList();
		for (const sdl::V1_0::imtbase::CFileSystemEntry& sdlEntry : sdlEntries){
			FileSystemEntry entry;
			if (sdlEntry.name.has_value()){
				entry.name = *sdlEntry.name;
			}
			if (sdlEntry.path.has_value()){
				entry.path = *sdlEntry.path;
			}
			if (sdlEntry.entryType.has_value()){
				entry.type = FromSdlEntryType(static_cast<int>(*sdlEntry.entryType));
			}
			if (sdlEntry.size.has_value()){
				entry.size = *sdlEntry.size;
			}
			if (sdlEntry.lastModified.has_value()){
				entry.lastModified = QDateTime::fromString(*sdlEntry.lastModified, Qt::ISODate);
			}
			if (sdlEntry.totalBytes.has_value()){
				entry.totalBytes = *sdlEntry.totalBytes;
			}
			if (sdlEntry.freeBytes.has_value()){
				entry.freeBytes = *sdlEntry.freeBytes;
			}
			result.entries.append(entry);
		}

		if (!payload.totalCount.has_value()){
			result.totalCount = result.entries.size();
		}
	}

	return true;
}


bool CRemoteFileSystemStructureProviderComp::SendRequest(
			const imtgql::CGqlRequest& gqlRequest,
			const QString& failureMessage,
			QJsonObject& commandData,
			QString& error) const
{
	const QString commandId = QString::fromUtf8(gqlRequest.GetCommandId());

	if (!m_apiClientCompPtr.IsValid()){
		ReportFailure(QStringLiteral("Unable to send %1 request. Error: Attribute 'ApiClient' was not set").arg(commandId), failureMessage, error);

		return false;
	}

	IGqlClient::GqlResult requestResult;
	if (m_sessionCompPtr.IsValid()){
		// After a refused token the session signs in again, and the request goes once more
		for (int attemptIndex = 0; attemptIndex < s_sessionAttemptCount; ++attemptIndex){
			QString sessionError;
			const imtgql::IGqlContextSharedPtr contextPtr = m_sessionCompPtr->CreateRequestContext(sessionError);
			if (!contextPtr.IsValid()){
				ReportFailure(QStringLiteral("Unable to send %1 request without a session: %2").arg(commandId, sessionError), failureMessage, error);

				return false;
			}

			requestResult = SendWithContext(gqlRequest, contextPtr, error);
			if (requestResult.errorCategory != IGqlClient::EC_ACCESS_DENIED){
				break;
			}

			// Also after the last attempt, on purpose: a token the server has just refused is of no use to the next
			// request either, which signs in again (see TokenRefusedAgainFailsTest)
			m_sessionCompPtr->OnTokenRejected(contextPtr->GetToken());
		}
	}
	else{
		requestResult = SendWithContext(gqlRequest, imtgql::IGqlContextSharedPtr(), error);
	}

	if (!requestResult){
		ReportFailure(QStringLiteral("Unable to send %1 request: %2").arg(commandId, requestResult.errorMessage), failureMessage, error);

		return false;
	}

	const QJsonDocument document = QJsonDocument::fromJson(requestResult.responsePtr->GetResponseData());
	if (!document.isObject()){
		ReportFailure(QStringLiteral("Remote file service returned an invalid response to %1 request").arg(commandId), failureMessage, error);

		return false;
	}

	QJsonObject object = document.object();

	const QJsonValue payloadValue = object.value(QStringLiteral("payload"));
	if (payloadValue.isObject()){
		object = payloadValue.toObject();
	}

	// The answer of the remote file service is for its clients, like "the folder does not exist": it goes on as it is
	const QJsonValue errorsValue = object.value(QStringLiteral("errors"));
	if (errorsValue.isArray() && !errorsValue.toArray().isEmpty()){
		const QJsonObject firstError = errorsValue.toArray().at(0).toObject();
		error = firstError.value(QStringLiteral("message")).toString();
		if (error.isEmpty()){
			error = failureMessage;
		}

		return false;
	}

	const QJsonValue dataValue = object.value(QStringLiteral("data"));
	if (dataValue.isObject()){
		object = dataValue.toObject();
		const QJsonValue commandValue = object.value(commandId);
		if (commandValue.isObject()){
			object = commandValue.toObject();
		}
	}

	commandData = object;

	return true;
}


void CRemoteFileSystemStructureProviderComp::ReportFailure(const QString& details, const QString& failureMessage, QString& error) const
{
	SendErrorMessage(0, details, "CRemoteFileSystemStructureProviderComp");
	error = failureMessage;
}


IGqlClient::GqlResult CRemoteFileSystemStructureProviderComp::SendWithContext(
			const imtgql::CGqlRequest& gqlRequest,
			const imtgql::IGqlContextSharedPtr& contextPtr,
			const QString& error) const
{
	IGqlClient::GqlRequestPtr requestPtr;
	requestPtr.MoveCastedPtr(gqlRequest.CloneMe());
	auto* sentRequestPtr = dynamic_cast<imtgql::CGqlRequest*>(requestPtr.GetPtr());
	if (sentRequestPtr == nullptr){
		return {{}, IGqlClient::EC_INTERNAL, QStringLiteral("Unable to clone %1 request").arg(QString::fromUtf8(gqlRequest.GetCommandId()))};
	}

	if (contextPtr.IsValid()){
		sentRequestPtr->SetGqlContext(contextPtr);
	}
	else{
		// Attach current request context when available (auth headers, clientid, etc.).
		CClientRequestModelHelpers::AttachMissingContext(requestPtr);
	}

	imtbase::IUrlParam* urlParamPtr = nullptr;
	if (m_urlParamCompPtr.IsValid()){
		urlParamPtr = m_urlParamCompPtr.GetPtr();
	}

	const IGqlClient::GqlResult requestResult = m_apiClientCompPtr->SendRequest(requestPtr, urlParamPtr);
	// An upstream 401 for the token of the request being handled reaches its client (see ForwardedErrorScope);
	// the token of a session is never that token
	imtgql::CGqlRequestContextManager::SetForwardedError(requestPtr->GetRequestContext(), error, requestResult.httpStatus);

	return requestResult;
}


imtfile::IFileSystemStructureProvider::FileSystemEntry::Type
CRemoteFileSystemStructureProviderComp::FromSdlEntryType(int sdlEntryType)
{
	using SdlType = sdl::V1_0::imtbase::FileSystemEntryType;
	using DomainType = imtfile::IFileSystemStructureProvider::FileSystemEntry::Type;

	switch (static_cast<SdlType>(sdlEntryType)){
	case SdlType::Dir:
		return DomainType::Dir;
	case SdlType::Symlink:
		return DomainType::Symlink;
	case SdlType::Drive:
		return DomainType::Drive;
	case SdlType::File:
	default:
		return DomainType::File;
	}
}


} // namespace imtclientgql
