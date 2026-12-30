// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QByteArray>
#include <QtCore/QDateTime>
#include <QtCore/QString>
#include <QtCore/QStringList>

// ACF includes
#include <istd/IPolymorphic.h>


namespace imtrest
{


/**
	Interface for uploading the files of a file system in two stages, the files addressed by the paths of imtfile::IFileSystemStructureProvider.
	BeginUpload opens an upload and gives its descriptor: the ticket and the URLs of the upload resource. The client then sends the
	content in chunks straight to the upload resource (the protocol of imtrest::FileUploadProtocol, the client imtrest::CFileUploader): the
	manager never gets the content. When the upload resource has the whole content and the source has confirmed it, the upload is
	Committed and the file is listed with its new content.
	The operations are for the user of the current request. A refusal is a status with a message: the message may reach a client of
	the server as it is, so it has no internal details (addresses, settings, accounts); the manager logs those itself.
	Separate from imtfile::IFileSystemFolderCreator and imtfile::IFileSystemStructureProvider: not every source can take uploads.
*/
class IFileUploadManager: virtual public istd::IPolymorphic
{
public:
	enum class Status
	{
		Ok,
		// The size, the SHA-256 or the path is not valid; a new version of a file whose first upload has not completed
		InvalidRequest,
		// The folder, the file or the upload is not found or not visible to the user
		NotFound,
		// The user may not create the file in the folder or write a new version of it
		AccessDenied,
		// The name is taken in the folder
		NameConflict,
		// The size is above the limit of the source for one file
		FileTooLarge,
		// A quota of the source would be exceeded: the space or the number of files allowed, e.g. to the user
		QuotaExceeded,
		// A new version has the content of a kept version of the file, and that is not allowed
		SameContent,
		// No storage takes the upload now, or none can be reached by the client
		NoStorageAvailable,
		// The upload is closed or has expired
		UploadExpired,
		// A failure of the source; the request may be repeated later
		InternalError
	};

	/**
		The state of an upload: Reserved, Receiving, Committing, Committed. Cancelled, Expired and Failed end an upload, and the file
		does not get its content. Committed, Cancelled, Expired and Failed are final.
	*/
	enum class UploadState
	{
		// Opened by BeginUpload; the upload resource has no content yet
		Reserved,
		// The upload resource has a part of the content
		Receiving,
		// The upload resource has the whole content; the source has not confirmed the file yet
		Committing,
		// The source has confirmed the file: it is listed with the content of the upload
		Committed,
		// Cancelled with CancelUpload or with DELETE at the upload resource
		Cancelled,
		// The upload stayed open or without new content for too long
		Expired,
		// The size or the SHA-256 of the content is not the one of the upload
		Failed
	};

	struct UploadRequest
	{
		// The path of an existing folder as imtfile::IFileSystemStructureProvider lists it, then '/' and the name of the file
		QString path;
		// true: a new version of the file at the path; false: a new file, refused with NameConflict when the name is taken
		bool isNewVersion = false;
		// The size of the content in bytes
		qint64 size = -1;
		// SHA-256 of the content, lowercase hex; empty if the content is not checked at the end of the upload
		QString sha256;
		QString mimeType;
		QString description;
		QString versionComment;
		// A new version may have the content of a kept version of the file
		bool isSameContentAllowed = false;
		/**
			A key of the client for repeating BeginUpload when its answer is lost, up to 128 characters; empty - none. With the key of an
			upload of the user that has not ended (also a committed one), BeginUpload gives that upload again, with a new ticket, if the
			path, isNewVersion, size and sha256 are the same, and InvalidRequest otherwise. An upload that has ended does not hold its key.
		*/
		QByteArray idempotencyKey;
	};

	/**
		Where the content goes and with what: the ticket and the URLs of the upload resource.
	*/
	struct UploadTarget
	{
		// The ticket of the transfer, sent as it is in Authorization: Bearer
		QByteArray ticket;
		// The URL of the upload resource
		QString url;
		// Other URLs of the same upload resource by priority
		QStringList alternativeUrls;
		// Until when the ticket is valid; invalid if unknown. A hint only: the clocks of the client and of the source may differ.
		QDateTime ticketExpiresAt;
	};

	struct UploadDescriptor
	{
		QByteArray uploadId;
		// The number of the version that the upload makes; 0 if the source has no versions
		int versionNumber = 0;
		UploadTarget target;
		// The recommended size of a chunk in bytes
		qint64 chunkSize = 0;
		// The largest chunk in bytes that the upload resource takes
		qint64 maxChunkSize = 0;
		// Until when the upload stays open; invalid if unknown
		QDateTime expiresAt;
		/**
			The key with which the upload is opened (UploadRequest::idempotencyKey). The manager does not set it: imtrest::CFileUploader
			keeps it here while the upload has no ID, so that a next call opens the upload with the same key and gets the upload that
			an answer lost on the way has opened.
		*/
		QByteArray idempotencyKey;
	};

	struct UploadStatus
	{
		UploadState state = UploadState::Reserved;
		// Until when the upload stays open; invalid if unknown
		QDateTime expiresAt;
	};

	/**
		\brief Opens an upload: a new file or a new version of a file. With the idempotency key of the request a repeated call gives the
			upload that the first one opened.
		\param request [INPUT] - the file and its content
		\param upload [OUTPUT] - the descriptor of the upload, with the status Ok
		\param message [OUTPUT] - why the upload is refused
		\return the status of the request
	*/
	virtual Status BeginUpload(const UploadRequest& request, UploadDescriptor& upload, QString& message) = 0;

	/**
		\brief Gives a new ticket of an open upload, for the user who opened it. The content that the upload resource has is kept.
		\param uploadId [INPUT] - the upload
		\param target [OUTPUT] - the new ticket and the URLs, with the status Ok
		\param message [OUTPUT] - why the ticket is refused: UploadExpired for an upload that is closed or has expired,
			NoStorageAvailable when the upload resource cannot be reached now (the upload stays open until it expires)
		\return the status of the request
	*/
	virtual Status RenewUploadTicket(const QByteArray& uploadId, UploadTarget& target, QString& message) = 0;

	/**
		\brief Cancels an upload. Ok also for an upload that was cancelled or failed before; InvalidRequest for a committed one.
		\return the status of the request
	*/
	virtual Status CancelUpload(const QByteArray& uploadId, QString& message) = 0;

	/**
		\brief Gives the state of an upload.
		\param uploadId [INPUT] - the upload
		\param status [OUTPUT] - the state of the upload, with the status Ok
		\param message [OUTPUT] - why the state is not given
		\return the status of the request
	*/
	virtual Status GetUploadStatus(const QByteArray& uploadId, UploadStatus& status, QString& message) const = 0;
};


} // namespace imtrest
