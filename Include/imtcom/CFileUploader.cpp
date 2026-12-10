// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtcom/CFileUploader.h>


// Qt includes
#include <QtCore/QCryptographicHash>
#include <QtCore/QElapsedTimer>
#include <QtCore/QEventLoop>
#include <QtCore/QFile>
#include <QtCore/QPair>
#include <QtCore/QThread>
#include <QtCore/QTimer>
#include <QtCore/QUuid>
#include <QtNetwork/QNetworkAccessManager>
#include <QtNetwork/QNetworkReply>
#include <QtNetwork/QNetworkRequest>

// STL includes
#include <memory>

// ImtCore includes
#include <imtcom/CRequestSender.h>
#include <imtfile/FileUploadProtocol.h>
#include <imtrest/CHttpRangeTools.h>
#include <imtrest/HttpHeaderIds.h>


namespace imtcom
{
namespace
{


using Status = imtfile::IFileUploadProvider::Status;
using UploadState = imtfile::IFileUploadProvider::UploadState;
using UploadDescriptor = imtfile::IFileUploadProvider::UploadDescriptor;
using UploadRequest = imtfile::IFileUploadProvider::UploadRequest;
using Headers = QList<QPair<QByteArray, QByteArray>>;


// The size of a chunk when the descriptor gives none
const qint64 s_defaultChunkSize = Q_INT64_C(8) * 1024 * 1024;
const qint64 s_hashBlockSize = Q_INT64_C(1024) * 1024;
const int s_cancelCheckIntervalMs = 100;
const int s_pauseSliceMs = 50;
// Chunks refused in a row for their hash: the bytes are damaged on the way
const int s_maxChunkChecksumFailures = 3;
// Answers 409 in a row: another connection writes the upload, or the offset does not settle
const int s_maxConflicts = 3;
const int s_firstCommitPollMs = 500;
const int s_maxCommitPollMs = 5000;
const int s_millisecondsPerSecond = 1000;


enum class Step
{
	// The upload goes on
	Continue,
	Completed,
	Canceled,
	Failed
};


/**
	One request to the upload resource.
*/
struct ExchangeSettings
{
	QByteArray method;
	QString url;
	QByteArray ticket;
	Headers headers;
	QByteArray body;
	int idleTimeoutMs = 0;
	int progressIntervalMs = 0;
	// The bytes of the file before the body and the size of the file, for the progress
	qint64 progressOffset = 0;
	qint64 fileSize = 0;
};


struct ExchangeResult
{
	// The status of the answer; 0 when no answer came
	int status = 0;
	bool isCanceled = false;
	// Why no answer came
	QString error;
	QByteArray uploadOffset;
	QByteArray uploadLength;
	QByteArray errorCode;
	QByteArray retryAfter;
};


/**
	A number of a header; -1 if there is none.
*/
qint64 ParseNumber(const QByteArray& value)
{
	bool isNumber = false;
	const qint64 number = value.trimmed().toLongLong(&isNumber);

	return (isNumber && number >= 0) ? number : -1;
}


/**
	One request to the upload resource. It runs in a thread of its own with a local event loop.
*/
class CExchange
{
public:
	CExchange(const ExchangeSettings& settings, const std::atomic<bool>& isCanceled, const CFileUploader::ProgressFunction& progress)
		:m_settings(settings),
		m_isCanceled(isCanceled),
		m_progress(progress)
	{
	}

	ExchangeResult Run()
	{
		QNetworkRequest request{QUrl(m_settings.url)};
		request.setRawHeader(imtrest::HttpHeaderIds::s_authorization, QByteArrayLiteral("Bearer ") + m_settings.ticket);
		for (const QPair<QByteArray, QByteArray>& header : m_settings.headers){
			request.setRawHeader(header.first, header.second);
		}

		// HEAD goes as HEAD: as another method Qt would wait for a body that the answer to HEAD does not have
		const bool isHead = (m_settings.method == QByteArrayLiteral("HEAD"));
		if (!isHead){
			// Also for an empty body: the upload resource needs the length of every chunk
			request.setHeader(QNetworkRequest::ContentLengthHeader, m_settings.body.size());
		}

		QNetworkAccessManager manager;
		QEventLoop loop;
		const std::unique_ptr<QNetworkReply> replyPtr(
					isHead ? manager.head(request) : manager.sendCustomRequest(request, m_settings.method, m_settings.body));
		m_replyPtr = replyPtr.get();

		// Without a positive idle timeout a request is waited for as long as the connection lasts
		const bool hasIdleTimeout = m_settings.idleTimeoutMs > 0;
		QTimer idleTimer;
		idleTimer.setSingleShot(true);
		idleTimer.setInterval(m_settings.idleTimeoutMs);
		QObject::connect(&idleTimer, &QTimer::timeout, &loop, [this](){
			Stop(QStringLiteral("No progress with '%1' for %2 s").arg(m_settings.url).arg(m_settings.idleTimeoutMs / s_millisecondsPerSecond));
		});

		const auto restartIdleTimer = [&idleTimer, hasIdleTimeout](){
			if (hasIdleTimeout){
				idleTimer.start();
			}
		};

		QTimer checkTimer;
		checkTimer.setInterval(s_cancelCheckIntervalMs);
		QObject::connect(&checkTimer, &QTimer::timeout, &loop, [this](){
			if (m_isCanceled){
				m_result.isCanceled = true;
				Stop(QString());
			}
			else{
				ReportProgress();
			}
		});

		QObject::connect(m_replyPtr, &QNetworkReply::uploadProgress, &loop, [this, restartIdleTimer](qint64 bytesSent, qint64 /*bytesTotal*/){
			restartIdleTimer();
			m_sentBytes = bytesSent;
		});
		QObject::connect(m_replyPtr, &QNetworkReply::metaDataChanged, &loop, restartIdleTimer);
		QObject::connect(m_replyPtr, &QNetworkReply::readyRead, &loop, restartIdleTimer);
		QObject::connect(m_replyPtr, &QNetworkReply::finished, &loop, &QEventLoop::quit);

		m_progressTimer.start();
		restartIdleTimer();
		checkTimer.start();
		if (!m_replyPtr->isFinished()){
			loop.exec();
		}

		if (!m_isStopped){
			m_result.status = m_replyPtr->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
			if (m_result.status == 0){
				m_result.error = QStringLiteral("Unable to reach '%1': %2").arg(m_settings.url, m_replyPtr->errorString());
			}
			else{
				m_result.uploadOffset = m_replyPtr->rawHeader(imtfile::FileUploadProtocol::s_uploadOffsetHeader);
				m_result.uploadLength = m_replyPtr->rawHeader(imtfile::FileUploadProtocol::s_uploadLengthHeader);
				m_result.errorCode = m_replyPtr->rawHeader(imtfile::FileUploadProtocol::s_errorHeader).trimmed();
				m_result.retryAfter = m_replyPtr->rawHeader(imtrest::HttpHeaderIds::s_retryAfter).trimmed();
			}
		}

		return m_result;
	}

private:
	void Stop(const QString& error)
	{
		if (m_isStopped){
			return;
		}

		m_isStopped = true;
		m_result.error = error;
		m_replyPtr->abort();
	}

	// The bytes of the body sent so far; the session reports what the upload resource has once it answers
	void ReportProgress()
	{
		if (!m_progress || m_sentBytes == m_reportedBytes || m_progressTimer.elapsed() < m_settings.progressIntervalMs){
			return;
		}

		m_reportedBytes = m_sentBytes;
		m_progressTimer.restart();
		m_progress(m_settings.progressOffset + m_sentBytes, m_settings.fileSize);
	}

private:
	const ExchangeSettings& m_settings;
	const std::atomic<bool>& m_isCanceled;
	const CFileUploader::ProgressFunction& m_progress;

	QNetworkReply* m_replyPtr = nullptr;
	ExchangeResult m_result;
	bool m_isStopped = false;
	QElapsedTimer m_progressTimer;
	qint64 m_sentBytes = 0;
	qint64 m_reportedBytes = 0;
};


/**
	Runs the request in a thread of its own and waits for it: the calling thread runs no event loop, so its queued calls do not run
	meanwhile.
*/
ExchangeResult RunExchange(const ExchangeSettings& settings, const std::atomic<bool>& isCanceled, const CFileUploader::ProgressFunction& progress)
{
	ExchangeResult result;
	const std::unique_ptr<QThread> threadPtr(QThread::create([&settings, &isCanceled, &progress, &result](){
		CExchange exchange(settings, isCanceled, progress);
		result = exchange.Run();
	}));
	threadPtr->start();
	threadPtr->wait();

	return result;
}


QString GetEndedMessage(UploadState state)
{
	switch (state){
	case UploadState::Cancelled:
		return QStringLiteral("The upload has been cancelled");
	case UploadState::Expired:
		return QStringLiteral("The upload has expired");
	default:
		return QStringLiteral("The upload has failed: the content is not the one of the upload");
	}
}


bool IsEnded(UploadState state)
{
	return state == UploadState::Cancelled || state == UploadState::Expired || state == UploadState::Failed;
}


/**
	One call of CFileUploader::Upload(): the upload of a file from the opening, or from where it stopped, to its end.
*/
class CUploadSession
{
public:
	struct Settings
	{
		int idleTimeoutMs = 0;
		int maxTicketRenewals = 0;
		int progressIntervalMs = 0;
		int commitTimeoutMs = 0;
	};

	CUploadSession(
				imtfile::IFileUploadProvider& provider,
				const Settings& settings,
				QFile& file,
				UploadDescriptor& upload,
				const std::atomic<bool>& isCanceled,
				const CFileUploader::ProgressFunction& progress,
				QString& error)
		:m_provider(provider),
		m_settings(settings),
		m_file(file),
		m_fileSize(file.size()),
		m_upload(upload),
		m_isCanceled(isCanceled),
		m_progress(progress),
		m_error(error)
	{
	}

	CFileUploader::Result Run(const UploadRequest& request)
	{
		Step step = Step::Continue;
		if (m_upload.uploadId.isEmpty()){
			step = Begin(request);
		}
		else if (m_upload.target.url.isEmpty()){
			// An upload without its resource that a call before could not cancel
			step = GiveUp(QStringLiteral("The upload '%1' has no upload resource").arg(QString::fromUtf8(m_upload.uploadId)));
		}

		if (step == Step::Continue){
			// The network objects of the process are made in the thread of the application, see CRequestSender
			CRequestSender::InitializeNetworkBackend();

			step = Transfer();
		}

		switch (step){
		case Step::Completed:
			// An error of an attempt before, e.g. of a URL that did not answer, is no error of a completed upload
			m_error.clear();

			return CFileUploader::Result::Completed;
		case Step::Canceled:
			return CFileUploader::Result::Canceled;
		case Step::Continue:
		case Step::Failed:
			break;
		}

		return CFileUploader::Result::Failed;
	}

private:
	Step Begin(const UploadRequest& request)
	{
		UploadRequest fileRequest = request;
		fileRequest.size = m_fileSize;
		if (fileRequest.sha256.isEmpty()){
			const Step step = ComputeSha256(fileRequest.sha256);
			if (step != Step::Continue){
				return step;
			}
		}

		// The key stays in the descriptor until the upload has its ID: a next call asks for the upload that a lost answer has opened
		if (m_upload.idempotencyKey.isEmpty()){
			m_upload.idempotencyKey = request.idempotencyKey.isEmpty() ? QUuid::createUuid().toByteArray(QUuid::WithoutBraces) : request.idempotencyKey;
		}
		fileRequest.idempotencyKey = m_upload.idempotencyKey;

		UploadDescriptor upload;
		QString message;
		const Status status = m_provider.BeginUpload(fileRequest, upload, message);
		if (status != Status::Ok){
			// Only an internal error, e.g. an answer lost on the way, may hide an opened upload; another refusal opens none
			if (status != Status::InternalError){
				m_upload.idempotencyKey.clear();
			}

			m_error = message.isEmpty() ? QStringLiteral("The upload of '%1' is refused").arg(request.path) : message;

			return Step::Failed;
		}

		m_upload = upload;
		if (m_upload.uploadId.isEmpty() || m_upload.target.url.isEmpty()){
			return GiveUp(QStringLiteral("The upload of '%1' has no upload resource").arg(request.path));
		}

		return Step::Continue;
	}

	Step ComputeSha256(QString& sha256)
	{
		QCryptographicHash hash(QCryptographicHash::Sha256);
		if (!m_file.seek(0)){
			m_error = QStringLiteral("The file '%1' cannot be read: %2").arg(m_file.fileName(), m_file.errorString());

			return Step::Failed;
		}

		while (!m_file.atEnd()){
			if (m_isCanceled){
				return Step::Canceled;
			}

			const QByteArray block = m_file.read(s_hashBlockSize);
			if (block.isEmpty()){
				m_error = QStringLiteral("The file '%1' cannot be read: %2").arg(m_file.fileName(), m_file.errorString());

				return Step::Failed;
			}

			hash.addData(block);
		}

		sha256 = QString::fromLatin1(hash.result().toHex());

		return Step::Continue;
	}

	Step Transfer()
	{
		// The offset of the upload resource: -1 until HEAD tells it, after a connection that broke and after an answer without it
		qint64 offset = -1;
		int chunkChecksumFailures = 0;
		int conflicts = 0;

		for (;;){
			if (m_isCanceled){
				return Step::Canceled;
			}

			if (offset < 0){
				const ExchangeResult answer = Exchange(QByteArrayLiteral("HEAD"), Headers(), QByteArray(), 0);
				if (answer.isCanceled){
					return Step::Canceled;
				}

				Step step = Step::Continue;
				switch (answer.status){
				case 200:
				case 204:
					step = ReadOffset(answer, offset);
					break;
				case 401:
				case 403:
					step = RenewTicket(answer.status);
					break;
				case 404:
				case 410:
					return CheckUploadState(QStringLiteral("The upload resource does not have the upload any more"));
				case 503:
					// The resource itself takes no uploads for a while; a 503 without its code comes from a proxy on the way
					if (answer.errorCode == imtfile::FileUploadProtocol::s_errorReadOnly){
						return RefuseForNow(answer);
					}

					step = UseNextUrl(GetAnswerError(answer));
					break;
				default:
					step = UseNextUrl(GetAnswerError(answer));
					break;
				}

				if (step != Step::Continue){
					return step;
				}

				if (offset < 0){
					continue;
				}
			}

			// The upload resource has the whole content, the answer to the last chunk was lost: the source confirms the file
			if (m_fileSize > 0 && offset >= m_fileSize){
				return CheckUploadState(QString());
			}

			Headers headers{{imtrest::HttpHeaderIds::s_contentType, imtfile::FileUploadProtocol::s_chunkContentType}};
			QByteArray body;
			qint64 end = -1;

			// An empty file is one empty chunk without Content-Range
			if (m_fileSize > 0){
				end = qMin(offset + GetChunkSize(), m_fileSize) - 1;
				if (!m_file.seek(offset)){
					m_error = QStringLiteral("The file '%1' cannot be read: %2").arg(m_file.fileName(), m_file.errorString());

					return Step::Failed;
				}

				body = m_file.read(end - offset + 1);
				if (body.size() != end - offset + 1){
					return GiveUp(QStringLiteral("The file '%1' changed during the upload: it is shorter than the upload").arg(m_file.fileName()));
				}

				headers.append({imtrest::HttpHeaderIds::s_contentRange, imtrest::CHttpRangeTools::CreateContentRange(offset, body.size(), m_fileSize)});
				headers.append({imtfile::FileUploadProtocol::s_chunkSha256Header, QCryptographicHash::hash(body, QCryptographicHash::Sha256).toHex()});
			}

			const ExchangeResult answer = Exchange(QByteArrayLiteral("PUT"), headers, body, offset);
			if (answer.isCanceled){
				return Step::Canceled;
			}

			Step step = Step::Continue;
			switch (answer.status){
			case 204:{
				const qint64 newOffset = ParseNumber(answer.uploadOffset);
				offset = (newOffset >= 0) ? newOffset : end + 1;
				chunkChecksumFailures = 0;
				conflicts = 0;
				ReportProgress(offset);
				break;
			}

			case 201:
				ReportProgress(m_fileSize);
				m_upload = UploadDescriptor();

				return Step::Completed;

			case 202:
				return WaitCommitted();

			case 401:
			case 403:
				// The chunk is not written: it goes again with the new ticket
				step = RenewTicket(answer.status);
				break;

			case 409:
				// A gap before the chunk (the answer tells the offset), or another connection writes the upload
				offset = ParseNumber(answer.uploadOffset);
				if (++conflicts > s_maxConflicts){
					m_error = QStringLiteral("The upload of '%1' is written by another connection").arg(m_file.fileName());

					return Step::Failed;
				}
				break;

			case 422:
				if (answer.errorCode == imtfile::FileUploadProtocol::s_errorFileChecksum){
					return EndUpload(QStringLiteral("The content of '%1' does not have the SHA-256 of the upload: the file changed during the upload").arg(m_file.fileName()));
				}

				// The chunk is not written: it goes again
				if (answer.errorCode == imtfile::FileUploadProtocol::s_errorChunkChecksum && ++chunkChecksumFailures <= s_maxChunkChecksumFailures){
					break;
				}

				return GiveUp(QStringLiteral("The upload resource refused the content of '%1' (HTTP 422)").arg(m_file.fileName()));

			case 404:
			case 410:
				return CheckUploadState(QStringLiteral("The upload resource does not have the upload any more"));

			case 503:
				// The resource itself takes no uploads for a while; a 503 without its code comes from a proxy on the way, and HEAD tells
				// what the resource has of the chunk
				if (answer.errorCode == imtfile::FileUploadProtocol::s_errorReadOnly){
					return RefuseForNow(answer);
				}

				offset = -1;
				step = UseNextUrl(GetAnswerError(answer));
				break;

			case 507:
				return GiveUp(QStringLiteral("The upload resource has no space for '%1'").arg(m_file.fileName()));

			case 400:
			case 411:
			case 413:
				return GiveUp(QStringLiteral("The upload resource refused a chunk of '%1' (HTTP %2)").arg(m_file.fileName()).arg(answer.status));

			default:
				// No answer, a connection that broke, or an error of the server: the upload resource keeps the bytes that came, and HEAD
				// tells where to go on
				offset = -1;
				step = UseNextUrl(GetAnswerError(answer));
				break;
			}

			if (step != Step::Continue){
				return step;
			}
		}
	}

	Step ReadOffset(const ExchangeResult& answer, qint64& offset)
	{
		const qint64 uploadLength = ParseNumber(answer.uploadLength);
		if (uploadLength >= 0 && uploadLength != m_fileSize){
			return GiveUp(QStringLiteral("The file '%1' is not the one of the upload: it has %2 bytes, the upload %3")
						.arg(m_file.fileName())
						.arg(m_fileSize)
						.arg(uploadLength));
		}

		offset = ParseNumber(answer.uploadOffset);
		if (offset < 0 || offset > m_fileSize){
			m_error = QStringLiteral("The upload resource '%1' does not tell the offset of the upload").arg(GetUrl());

			return Step::Failed;
		}

		ReportProgress(offset);

		return Step::Continue;
	}

	/**
		A new ticket after the upload resource refused the ticket.
	*/
	Step RenewTicket(int httpStatus)
	{
		if (++m_ticketRenewals > m_settings.maxTicketRenewals){
			m_error = QStringLiteral("The upload resource accepts no ticket of the upload (HTTP %1)").arg(httpStatus);

			return Step::Failed;
		}

		imtfile::IFileUploadProvider::UploadTarget target;
		QString message;
		const Status status = m_provider.RenewUploadTicket(m_upload.uploadId, target, message);
		if (status == Status::Ok && !target.url.isEmpty()){
			m_upload.target = target;
			m_urlIndex = 0;

			return Step::Continue;
		}

		// The upload stays open while its resource cannot be reached
		if (status == Status::Ok || status == Status::NoStorageAvailable || status == Status::InternalError){
			m_error = message.isEmpty() ? QStringLiteral("No new ticket of the upload is given now") : message;

			return Step::Failed;
		}

		// A closed upload may be a committed one whose last answer was lost: its state tells how it ended
		if (status == Status::UploadExpired){
			return CheckUploadState(message.isEmpty() ? QStringLiteral("No new ticket of the upload is given") : message);
		}

		return EndUpload(message.isEmpty() ? QStringLiteral("The upload has ended") : message);
	}

	/**
		The state of the upload at the source: after its resource does not know it (404, 410), after the source gives no new ticket
		for it, or when the resource has the whole content.
		\param openUploadError - why an open upload cannot go on, it is then cancelled; empty when the resource has the whole content
			and the source is to confirm it
	*/
	Step CheckUploadState(const QString& openUploadError)
	{
		imtfile::IFileUploadProvider::UploadStatus uploadStatus;
		QString message;
		const Status status = m_provider.GetUploadStatus(m_upload.uploadId, uploadStatus, message);
		if (status == Status::NotFound || status == Status::UploadExpired){
			return EndUpload(message.isEmpty() ? QStringLiteral("The upload is not known any more") : message);
		}

		if (status != Status::Ok){
			m_error = message.isEmpty() ? QStringLiteral("The state of the upload is not known now") : message;

			return Step::Failed;
		}

		if (uploadStatus.state == UploadState::Committed){
			ReportProgress(m_fileSize);
			m_upload = UploadDescriptor();

			return Step::Completed;
		}

		if (IsEnded(uploadStatus.state)){
			return EndUpload(GetEndedMessage(uploadStatus.state));
		}

		// An open upload that cannot go on: the content cannot go anywhere
		if (!openUploadError.isEmpty() && uploadStatus.state != UploadState::Committing){
			return GiveUp(openUploadError);
		}

		return WaitCommitted();
	}

	/**
		The upload resource has the whole content; the source confirms the file.
	*/
	Step WaitCommitted()
	{
		ReportProgress(m_fileSize);

		QElapsedTimer waitTimer;
		waitTimer.start();
		int pollMs = s_firstCommitPollMs;
		for (;;){
			// The last pause ends with the commit timeout: the last state is asked for then, not a whole interval later
			const qint64 remainingMs = qMax<qint64>(0, m_settings.commitTimeoutMs - waitTimer.elapsed());
			if (!Pause(static_cast<int>(qMin<qint64>(pollMs, remainingMs)))){
				return Step::Canceled;
			}

			pollMs = qMin(pollMs * 2, s_maxCommitPollMs);

			imtfile::IFileUploadProvider::UploadStatus uploadStatus;
			QString message;
			const Status status = m_provider.GetUploadStatus(m_upload.uploadId, uploadStatus, message);
			if (status == Status::NotFound || status == Status::UploadExpired){
				return EndUpload(message.isEmpty() ? QStringLiteral("The upload is not known any more") : message);
			}

			if (status == Status::Ok){
				if (uploadStatus.state == UploadState::Committed){
					m_upload = UploadDescriptor();

					return Step::Completed;
				}

				if (IsEnded(uploadStatus.state)){
					return EndUpload(GetEndedMessage(uploadStatus.state));
				}
			}

			if (waitTimer.elapsed() >= m_settings.commitTimeoutMs){
				m_error = (status == Status::Ok || message.isEmpty())
							? QStringLiteral("The source has not confirmed the upload within %1 s").arg(m_settings.commitTimeoutMs / s_millisecondsPerSecond)
							: message;

				return Step::Failed;
			}
		}
	}

	Step RefuseForNow(const ExchangeResult& answer)
	{
		m_error = answer.retryAfter.isEmpty()
					? QStringLiteral("The upload resource takes no uploads now")
					: QStringLiteral("The upload resource takes no uploads now; it asks to try again after %1 s").arg(QString::fromLatin1(answer.retryAfter));

		return Step::Failed;
	}

	/**
		The next URL of the upload resource; without one the call fails and the upload stays open.
	*/
	Step UseNextUrl(const QString& error)
	{
		m_error = error;

		return (++m_urlIndex <= m_upload.target.alternativeUrls.size()) ? Step::Continue : Step::Failed;
	}

	/**
		Ends the upload at the source: it cannot be completed. While the source cannot be asked, the upload stays in the descriptor, so
		that a next call goes on with it and cancels it if it still cannot be completed.
	*/
	Step GiveUp(const QString& error)
	{
		if (!m_upload.uploadId.isEmpty()){
			QString message;
			const Status status = m_provider.CancelUpload(m_upload.uploadId, message);
			// Another refusal: the upload has ended already, or the user may not end it
			if (status == Status::InternalError || status == Status::NoStorageAvailable){
				m_error = QStringLiteral("%1; the upload is not cancelled: %2")
							.arg(error, message.isEmpty() ? QStringLiteral("the source cannot be reached now") : message);

				return Step::Failed;
			}
		}

		return EndUpload(error);
	}

	/**
		The upload has ended: a next call opens a new one.
	*/
	Step EndUpload(const QString& error)
	{
		m_upload = UploadDescriptor();
		m_error = error;

		return Step::Failed;
	}

	ExchangeResult Exchange(const QByteArray& method, const Headers& headers, const QByteArray& body, qint64 progressOffset) const
	{
		ExchangeSettings settings;
		settings.method = method;
		settings.url = GetUrl();
		settings.ticket = m_upload.target.ticket;
		settings.headers = headers;
		settings.body = body;
		settings.idleTimeoutMs = m_settings.idleTimeoutMs;
		settings.progressIntervalMs = m_settings.progressIntervalMs;
		settings.progressOffset = progressOffset;
		settings.fileSize = m_fileSize;

		return RunExchange(settings, m_isCanceled, m_progress);
	}

	QString GetUrl() const
	{
		return (m_urlIndex == 0) ? m_upload.target.url : m_upload.target.alternativeUrls.value(m_urlIndex - 1);
	}

	QString GetAnswerError(const ExchangeResult& answer) const
	{
		return (answer.status == 0) ? answer.error : QStringLiteral("The upload resource '%1' answered HTTP %2").arg(GetUrl()).arg(answer.status);
	}

	qint64 GetChunkSize() const
	{
		const qint64 chunkSize = (m_upload.chunkSize > 0) ? m_upload.chunkSize : s_defaultChunkSize;

		return (m_upload.maxChunkSize > 0) ? qMin(chunkSize, m_upload.maxChunkSize) : chunkSize;
	}

	/**
		\return \c false if the upload is canceled meanwhile
	*/
	bool Pause(int milliseconds) const
	{
		QElapsedTimer pauseTimer;
		pauseTimer.start();
		while (pauseTimer.elapsed() < milliseconds){
			if (m_isCanceled){
				return false;
			}

			QThread::msleep(s_pauseSliceMs);
		}

		return !m_isCanceled;
	}

	void ReportProgress(qint64 sentBytes) const
	{
		if (m_progress){
			m_progress(sentBytes, m_fileSize);
		}
	}

private:
	imtfile::IFileUploadProvider& m_provider;
	const Settings& m_settings;
	QFile& m_file;
	const qint64 m_fileSize;
	UploadDescriptor& m_upload;
	const std::atomic<bool>& m_isCanceled;
	const CFileUploader::ProgressFunction& m_progress;
	QString& m_error;

	// The URL of the upload resource: 0 - the URL of the target, then its alternative URLs
	int m_urlIndex = 0;
	int m_ticketRenewals = 0;
};


} // namespace


// public methods

CFileUploader::CFileUploader(imtfile::IFileUploadProvider& uploadProvider)
	:m_uploadProvider(uploadProvider)
{
}


void CFileUploader::SetIdleTimeout(int idleTimeoutMs)
{
	m_idleTimeoutMs = idleTimeoutMs;
}


void CFileUploader::SetMaxTicketRenewals(int maxTicketRenewals)
{
	m_maxTicketRenewals = maxTicketRenewals;
}


void CFileUploader::SetProgressInterval(int progressIntervalMs)
{
	m_progressIntervalMs = progressIntervalMs;
}


void CFileUploader::SetCommitTimeout(int commitTimeoutMs)
{
	m_commitTimeoutMs = commitTimeoutMs;
}


CFileUploader::Result CFileUploader::Upload(
			const QString& filePath,
			const UploadRequest& request,
			UploadDescriptor& upload,
			const std::atomic<bool>& isCanceled,
			const ProgressFunction& progress,
			QString& error) const
{
	error.clear();

	// The upload stays as it is: the file may be readable at a next call
	QFile file(filePath);
	if (!file.open(QIODevice::ReadOnly)){
		error = QStringLiteral("The file '%1' cannot be read: %2").arg(filePath, file.errorString());

		return Result::Failed;
	}

	CUploadSession::Settings settings;
	settings.idleTimeoutMs = m_idleTimeoutMs;
	settings.maxTicketRenewals = m_maxTicketRenewals;
	settings.progressIntervalMs = m_progressIntervalMs;
	settings.commitTimeoutMs = m_commitTimeoutMs;

	CUploadSession session(m_uploadProvider, settings, file, upload, isCanceled, progress, error);

	return session.Run(request);
}


} // namespace imtcom
