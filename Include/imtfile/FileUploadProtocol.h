// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QByteArray>


namespace imtfile
{


/**
	The protocol of an upload resource of imtrest::IFileUploadManager (UploadTarget::url): the names of the headers and the codes of the
	refusals that no standard defines. The standard parts are the ticket in Authorization: Bearer (RFC 6750) and the chunks as
	PUT with Content-Range (RFC 9110, section 14.5); HEAD tells the offset, DELETE cancels the upload.
	The values are a part of the wire format: the client (imtrest::CFileUploader) and the upload resources of the sources take them
	from here. They must not be changed.
*/
namespace FileUploadProtocol
{


/**
	How many bytes of the upload the resource has: in the answers to HEAD and to PUT (204; 409 after a gap; 422 of a chunk).
*/
inline const QByteArray s_uploadOffsetHeader = QByteArrayLiteral("X-Storage-Upload-Offset");

/**
	The size of the upload in bytes, in the answer to HEAD.
*/
inline const QByteArray s_uploadLengthHeader = QByteArrayLiteral("X-Storage-Upload-Length");

/**
	Until when the upload is open, Unix time in ms, in the answer to HEAD.
*/
inline const QByteArray s_uploadExpiresHeader = QByteArrayLiteral("X-Storage-Upload-Expires");

/**
	SHA-256 of the body of a PUT, hex; optional. A chunk whose bytes have another hash is not written.
*/
inline const QByteArray s_chunkSha256Header = QByteArrayLiteral("X-Storage-Chunk-Sha256");

/**
	The code of a refusal, one of the s_error... values.
*/
inline const QByteArray s_errorHeader = QByteArrayLiteral("X-Storage-Error");

/**
	The type of the body of a chunk.
*/
inline const QByteArray s_chunkContentType = QByteArrayLiteral("application/octet-stream");

// The codes of the refusals (s_errorHeader)
/**
	401: no ticket in the request
*/
inline const QByteArray s_errorTicketMissing = QByteArrayLiteral("ticket-missing");

/**
	401: the ticket is not accepted
*/
inline const QByteArray s_errorTicketInvalid = QByteArrayLiteral("ticket-invalid");

/**
	401: the ticket has expired; a new one keeps the bytes of the upload
*/
inline const QByteArray s_errorTicketExpired = QByteArrayLiteral("ticket-expired");

/**
	503 with Retry-After: the resource takes no uploads for a while
*/
inline const QByteArray s_errorReadOnly = QByteArrayLiteral("agent-read-only");

/**
	422: the bytes of a chunk do not have the hash of s_chunkSha256Header; the chunk is not written and may be sent again
*/
inline const QByteArray s_errorChunkChecksum = QByteArrayLiteral("chunk-checksum");

/**
	422: the content does not have the SHA-256 of the upload; the upload has failed
*/
inline const QByteArray s_errorFileChecksum = QByteArrayLiteral("file-checksum");


} // namespace FileUploadProtocol


} // namespace imtfile
