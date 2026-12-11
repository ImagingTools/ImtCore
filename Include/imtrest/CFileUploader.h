// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// STL includes
#include <atomic>
#include <functional>

// Qt includes
#include <QtCore/QString>

// ACF includes
#include <istd/IPolymorphic.h>

// ImtCore includes
#include <imtrest/IFileUploadManager.h>


namespace imtrest
{


/**
	Uploads a local file into a remote file system through its imtrest::IFileUploadManager and goes on where an interrupted upload
	stopped.

	An upload goes in two stages. The upload manager opens it (BeginUpload) with the size and the SHA-256 of the file and gives its
	descriptor: the ticket and the URLs of the upload resource, the sizes of the chunks. Then the content goes in chunks straight to
	the upload resource: PUT with Content-Range, the ticket in Authorization: Bearer and the SHA-256 of the chunk
	(imtrest::FileUploadProtocol). The upload resource tells how many bytes it has (HEAD and the answers to PUT): the upload goes on from
	there after a broken connection, and in a next call with the same descriptor, also after a restart of the application. The answer
	to the last chunk is 201 when the source has confirmed the file, and 202 when it confirms it later: then the state of the upload is
	asked (GetUploadStatus) until it is Committed or has ended, for not longer than the commit timeout.

	A new upload is opened with an idempotency key: the key of the request, or a new one when the request has none. Until the upload has
	its ID the key stays in the descriptor (UploadDescriptor::idempotencyKey). When the answer of the source is lost on the way
	(BeginUpload gives InternalError), the call fails, and a next call with that descriptor gets the upload that the lost answer has
	opened, instead of NameConflict for its own file. A caller that saves its own key with its task before the first call gets the
	upload also when the descriptor was not saved, e.g. after a crash of the application. Another refusal of the source opens no upload,
	and the key is dropped from the descriptor.

	A ticket the upload resource refuses (401, 403) is renewed (RenewUploadTicket), not more than 'maxTicketRenewals' times per call.
	When the source gives no new ticket because the upload is closed, the state of the upload tells whether it was committed (the
	answer to its last chunk may have been lost).
	A connection that fails, an error of the server (also 503 of a proxy on the way), or a connection without progress for the idle
	timeout, is tried with the next URL; when no URL is left, the call fails and the upload stays open for a next call. A resource
	that takes no uploads for a while (503 with X-Storage-Error: agent-read-only) fails the call at once. There are no retries in
	time: when and how often to call again is decided by the caller.

	After the call the descriptor tells what is left. After Completed it has no upload ID. After Canceled and Failed it is the open
	upload that a next call goes on with, or it has no upload ID when the upload has ended (it failed or expired, the local file is
	not the one of the upload, the upload resource refused it): a next call opens a new upload. An upload that cannot be completed
	is cancelled; while the source cannot be reached for that, the descriptor keeps it, and a next call cancels it if it still
	cannot be completed. An open upload that the caller gives up is ended with IFileUploadManager::CancelUpload; otherwise it stays
	open until it expires, and a new file keeps its name meanwhile.

	Upload() blocks the calling thread for the whole upload. Each request to the upload resource runs in a thread of its own, so no
	event loop of the calling thread runs while the bytes go. The upload manager is called in the calling thread (with its request
	context): a manager that asks a remote server synchronously, e.g. through imtclientgql::CApiClientComp, waits in a nested event
	loop of the calling thread, where the queued calls and the timers of that thread run. Call it from a worker thread.
	The progress is reported from the thread of a request while the calling thread waits for that request: the progress function
	must not wait for the calling thread (e.g. a Qt::BlockingQueuedConnection into it is a deadlock).
	The local file must not change during the upload: the upload resource checks the SHA-256 of the whole content at the end.
*/
class CFileUploader: virtual public istd::IPolymorphic
{
public:
	enum class Result
	{
		Completed,
		Canceled,
		Failed
	};

	using UploadRequest = imtrest::IFileUploadManager::UploadRequest;
	using UploadDescriptor = imtrest::IFileUploadManager::UploadDescriptor;

	/**
		\param sentBytes - the bytes of the file that the upload resource has, those of the request in progress included
		\param totalBytes - the size of the file
	*/
	using ProgressFunction = std::function<void(qint64 sentBytes, qint64 totalBytes)>;

	static constexpr int s_defaultIdleTimeoutMs = 30 * 1000;
	static constexpr int s_defaultMaxTicketRenewals = 3;
	static constexpr int s_defaultProgressIntervalMs = 250;
	static constexpr int s_defaultCommitTimeoutMs = 60 * 1000;

	explicit CFileUploader(imtrest::IFileUploadManager& uploadManager);

	/**
		Time without progress after which a request is given up, ms; 0 or less waits as long as the connection lasts.
	*/
	void SetIdleTimeout(int idleTimeoutMs);
	/**
		How many new tickets an upload may take per call.
	*/
	void SetMaxTicketRenewals(int maxTicketRenewals);
	/**
		Time between two reports of the progress, ms.
	*/
	void SetProgressInterval(int progressIntervalMs);
	/**
		How long the confirmation of the source is waited for after the whole content is sent, ms.
	*/
	void SetCommitTimeout(int commitTimeoutMs);

	/**
		\param filePath [INPUT] - the local file
		\param request [INPUT] - the remote path and the properties of the file, for a new upload. The size is the one of the local file;
			an empty SHA-256 is computed from the local file; an empty idempotency key is made anew.
		\param upload [INPUT, OUTPUT] - the upload to go on with; without an upload ID a new upload is opened, with the idempotency key of
			the descriptor if it has one. After the call: the open upload that a next call goes on with, or a descriptor without an
			upload ID when there is none; then it may keep the key of an upload that a lost answer has opened.
		\param isCanceled [INPUT] - set by another thread to stop the upload; the upload stays open for a next call
		\param progress [INPUT] - optional
		\param error [OUTPUT] - why the upload failed; empty when it is completed
	*/
	Result Upload(
				const QString& filePath,
				const UploadRequest& request,
				UploadDescriptor& upload,
				const std::atomic<bool>& isCanceled,
				const ProgressFunction& progress,
				QString& error) const;

private:
	imtrest::IFileUploadManager& m_uploadManager;
	int m_idleTimeoutMs = s_defaultIdleTimeoutMs;
	int m_maxTicketRenewals = s_defaultMaxTicketRenewals;
	int m_progressIntervalMs = s_defaultProgressIntervalMs;
	int m_commitTimeoutMs = s_defaultCommitTimeoutMs;
};


} // namespace imtrest
