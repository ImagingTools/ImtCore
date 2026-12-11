// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "CFileUploaderTest.h"
#include "TSimModelComponentPtr.h"


// STL includes
#include <atomic>
#include <memory>

// Qt includes
#include <QtCore/QCryptographicHash>
#include <QtCore/QDateTime>
#include <QtCore/QElapsedTimer>
#include <QtCore/QFile>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QMap>
#include <QtCore/QMutex>
#include <QtCore/QTemporaryDir>
#include <QtCore/QThread>
#include <QtNetwork/QTcpServer>

// ACF includes
#include <icomp/TSimComponentWrap.h>
#include <itest/CStandardTestExecutor.h>

// ImtCore includes
#include <imtcom/CServerConnectionInterfaceParamComp.h>
#include <imtfile/FileUploadProtocol.h>
#include <imtfile/IFileUploadProvider.h>
#include <imtrest/CFileUploader.h>
#include <imtrest/CHttpProtocolEngineComp.h>
#include <imtrest/CHttpRangeTools.h>
#include <imtrest/CHttpRequest.h>
#include <imtrest/CHttpResponse.h>
#include <imtrest/CTcpServerComp.h>
#include <imtrest/HttpHeaderIds.h>
#include <imtrest/IRequestServlet.h>
#include <imtrest/IResponseDispatcher.h>


namespace
{


typedef imtrest::CFileUploader::Result Result;
typedef imtfile::IFileUploadProvider::Status Status;
typedef imtfile::IFileUploadProvider::UploadState UploadState;
typedef imtfile::IFileUploadProvider::UploadDescriptor UploadDescriptor;
typedef imtfile::IFileUploadProvider::UploadRequest UploadRequest;
typedef imtfile::IFileUploadProvider::UploadTarget UploadTarget;


const qint64 s_kibibyte = 1024;
const qint64 s_chunkSize = 256 * s_kibibyte;
// Three chunks, the last one shorter
const qint64 s_fileSize = 2 * s_chunkSize + 100 * s_kibibyte;
const QString s_remotePath = QStringLiteral("/Releases/1.0/setup.bin");


/**
	Data of the file: every byte depends on its position, so lost, repeated and moved parts are found.
*/
QByteArray CreateContent(qint64 size)
{
	QByteArray retVal(static_cast<qsizetype>(size), Qt::Uninitialized);
	for (qsizetype i = 0; i < retVal.size(); ++i){
		retVal[i] = static_cast<char>(((i * 31) + (i / 4096) + 7) & 0xFF);
	}

	return retVal;
}


QString GetSha256(const QByteArray& data)
{
	return QString::fromLatin1(QCryptographicHash::hash(data, QCryptographicHash::Sha256).toHex());
}


bool WriteFile(const QString& filePath, const QByteArray& data)
{
	QFile file(filePath);

	return file.open(QIODevice::WriteOnly | QIODevice::Truncate) && file.write(data) == data.size();
}


int FindFreePort()
{
	QTcpServer server;
	if (!server.listen(QHostAddress::LocalHost, 0)){
		return 0;
	}

	return server.serverPort();
}


/**
	The upload resource of the test: the uploads in memory, the protocol of imtfile::FileUploadProtocol. Its settings make it answer as
	an upload resource does in its other cases. It answers in the threads of the server.
*/
class CTestUploadResourceComp: public icomp::CComponentBase, virtual public imtrest::IRequestServlet
{
public:
	typedef icomp::CComponentBase BaseClass;
	I_BEGIN_COMPONENT(CTestUploadResourceComp)
		I_REGISTER_INTERFACE(imtrest::IRequestServlet);
	I_END_COMPONENT

	struct ReceivedRequest
	{
		imtrest::CHttpRequest::MethodType method = imtrest::CHttpRequest::MT_UNKNOWN;
		QByteArray path;
		QByteArray uploadId;
		QByteArray ticket;
		QByteArray contentRange;
		QByteArray contentLength;
		QByteArray chunkSha256;
		qint64 bodySize = 0;
	};

	struct Settings
	{
		// The next PUTs are answered 409 with the offset
		int conflicts = 0;
		// The next PUTs with the hash of the chunk are answered 422 for it
		int damagedChunks = 0;
		// After so many written chunks the tickets of the upload are refused; 0 - never
		int chunksBeforeTicketsEnd = 0;
		// The whole content is answered 202: the source confirms it later
		bool isConfirmedLater = false;
		bool isReadOnly = false;
		// No space for the whole content
		bool isFull = false;
		// No upload is known (404)
		bool isForgetting = false;
		// The next HEADs and PUTs are answered 503 without the code of the resource, as by a proxy on the way that does not reach it
		int unavailableHeads = 0;
		int unavailablePuts = 0;
	};

	imtrest::IResponseDispatcher* dispatcherPtr = nullptr;

	void SetSettings(const Settings& settings)
	{
		QMutexLocker locker(&m_mutex);
		m_settings = settings;
	}

	void AddUpload(const QByteArray& uploadId, qint64 size, const QString& sha256, const QByteArray& ticket)
	{
		QMutexLocker locker(&m_mutex);
		Upload& upload = m_uploads[uploadId];
		upload.size = size;
		upload.sha256 = sha256;
		upload.tickets = {ticket};
	}

	void AcceptTicket(const QByteArray& uploadId, const QByteArray& ticket)
	{
		QMutexLocker locker(&m_mutex);
		m_uploads[uploadId].tickets.append(ticket);
	}

	// The tickets given so far are refused, e.g. they have expired
	void EndTickets(const QByteArray& uploadId)
	{
		QMutexLocker locker(&m_mutex);
		m_uploads[uploadId].tickets.clear();
	}

	void SetContent(const QByteArray& uploadId, const QByteArray& content)
	{
		QMutexLocker locker(&m_mutex);
		m_uploads[uploadId].content = content;
	}

	void Cancel(const QByteArray& uploadId)
	{
		QMutexLocker locker(&m_mutex);
		const auto found = m_uploads.find(uploadId);
		if (found != m_uploads.end() && !found->isCommitted){
			found->isCancelled = true;
		}
	}

	QByteArray GetContent(const QByteArray& uploadId) const
	{
		QMutexLocker locker(&m_mutex);

		return m_uploads.value(uploadId).content;
	}

	// The state of the upload at the source, as the resource tells it
	UploadState GetState(const QByteArray& uploadId) const
	{
		QMutexLocker locker(&m_mutex);
		const Upload upload = m_uploads.value(uploadId);
		if (upload.isCommitted){
			return UploadState::Committed;
		}
		if (upload.isCancelled){
			return UploadState::Cancelled;
		}
		if (upload.isFailed){
			return UploadState::Failed;
		}
		if (upload.content.size() == upload.size){
			return UploadState::Committing;
		}

		return upload.content.isEmpty() ? UploadState::Reserved : UploadState::Receiving;
	}

	QList<ReceivedRequest> GetRequests() const
	{
		QMutexLocker locker(&m_mutex);

		return m_requests;
	}

	// The PUTs of the test, in their order
	QList<ReceivedRequest> GetPuts() const
	{
		QList<ReceivedRequest> retVal;
		for (const ReceivedRequest& request : GetRequests()){
			if (request.method == imtrest::CHttpRequest::MT_PUT){
				retVal.append(request);
			}
		}

		return retVal;
	}

	// reimplemented (imtrest::IRequestServlet)
	bool IsCommandSupported(const QByteArray& /*commandId*/) const override
	{
		return true;
	}

	imtrest::ConstResponsePtr ProcessRequest(const imtrest::IRequest& request, const QByteArray& /*subCommandId*/) const override
	{
		const imtrest::CHttpRequest* httpRequestPtr = dynamic_cast<const imtrest::CHttpRequest*>(&request);
		if (httpRequestPtr != nullptr){
			imtrest::ConstResponsePtr responsePtr = Answer(*httpRequestPtr);
			dispatcherPtr->SendResponse(request.GetRequestId(), responsePtr);
		}

		// The request belongs to the handler since the call
		delete &request;

		return {};
	}

private:
	struct Upload
	{
		qint64 size = 0;
		QString sha256;
		QByteArray content;
		QByteArrayList tickets;
		int writtenChunks = 0;
		bool isCommitted = false;
		bool isCancelled = false;
		bool isFailed = false;
	};

	static imtrest::ConstResponsePtr CreateResponse(
				const imtrest::CHttpRequest& request,
				imtrest::IProtocolEngine::StatusCode statusCode,
				const imtrest::IResponse::Headers& headers = imtrest::IResponse::Headers(),
				const QByteArray& body = QByteArray())
	{
		std::unique_ptr<imtrest::CHttpResponse> responsePtr(new imtrest::CHttpResponse(
					statusCode,
					body,
					body.isEmpty() ? QByteArray() : QByteArrayLiteral("application/json"),
					request.GetProtocolEngine()));
		responsePtr->SetHeaders(headers);

		return imtrest::ConstResponsePtr(responsePtr.release());
	}

	static imtrest::IResponse::Headers CreateOffsetHeaders(const Upload& upload)
	{
		return {{imtfile::FileUploadProtocol::s_uploadOffsetHeader, QByteArray::number(upload.content.size())}};
	}

	static imtrest::IResponse::Headers CreateErrorHeaders(const QByteArray& errorCode, const imtrest::IResponse::Headers& headers = {})
	{
		imtrest::IResponse::Headers retVal = headers;
		retVal.insert(imtfile::FileUploadProtocol::s_errorHeader, errorCode);

		return retVal;
	}

	imtrest::ConstResponsePtr Answer(const imtrest::CHttpRequest& request) const
	{
		ReceivedRequest received;
		received.method = request.GetMethodType();
		received.path = request.GetCommandId();
		received.uploadId = received.path.split('/').last();
		const QByteArray authorization = request.GetHeaderValue(imtrest::HttpHeaderIds::s_authorization).trimmed();
		if (authorization.startsWith("Bearer ")){
			received.ticket = authorization.mid(7);
		}
		received.contentRange = request.GetHeaderValue(imtrest::HttpHeaderIds::s_contentRange);
		received.contentLength = request.GetHeaderValue(imtrest::HttpHeaderIds::s_contentLength);
		received.chunkSha256 = request.GetHeaderValue(imtfile::FileUploadProtocol::s_chunkSha256Header);
		const QByteArray body = request.GetBody();
		received.bodySize = body.size();

		QMutexLocker locker(&m_mutex);
		m_requests.append(received);

		// The proxy answers by itself, the resource does not get the request
		int& unavailableAnswers = (received.method == imtrest::CHttpRequest::MT_HEAD) ? m_settings.unavailableHeads : m_settings.unavailablePuts;
		if (unavailableAnswers > 0){
			--unavailableAnswers;

			return CreateResponse(request, imtrest::IProtocolEngine::SC_SERVICE_UNAVAILABLE);
		}

		const auto found = m_uploads.find(received.uploadId);
		if (m_settings.isForgetting || found == m_uploads.end()){
			return CreateResponse(request, imtrest::IProtocolEngine::SC_NOT_FOUND);
		}

		Upload& upload = found.value();
		if (received.ticket.isEmpty()){
			return CreateResponse(request, imtrest::IProtocolEngine::SC_UNAUTHORIZED, CreateErrorHeaders(
						imtfile::FileUploadProtocol::s_errorTicketMissing,
						{{imtrest::HttpHeaderIds::s_wwwAuthenticate, QByteArrayLiteral("Bearer")}}));
		}

		if (!upload.tickets.contains(received.ticket)){
			return CreateResponse(request, imtrest::IProtocolEngine::SC_UNAUTHORIZED, CreateErrorHeaders(
						imtfile::FileUploadProtocol::s_errorTicketExpired,
						{{imtrest::HttpHeaderIds::s_wwwAuthenticate, QByteArrayLiteral("Bearer error=\"invalid_token\"")}}));
		}

		if (upload.isCancelled || upload.isFailed){
			return CreateResponse(request, imtrest::IProtocolEngine::SC_GONE);
		}

		if (received.method == imtrest::CHttpRequest::MT_HEAD){
			imtrest::IResponse::Headers headers = CreateOffsetHeaders(upload);
			headers.insert(imtfile::FileUploadProtocol::s_uploadLengthHeader, QByteArray::number(upload.size));
			headers.insert(imtfile::FileUploadProtocol::s_uploadExpiresHeader, QByteArray::number(QDateTime::currentMSecsSinceEpoch() + 3600 * 1000));
			headers.insert(imtrest::HttpHeaderIds::s_cacheControl, QByteArrayLiteral("no-store"));

			return CreateResponse(request, imtrest::IProtocolEngine::SC_OK, headers);
		}

		if (received.method != imtrest::CHttpRequest::MT_PUT){
			return CreateResponse(request, imtrest::IProtocolEngine::SC_METHOD_NOT_ALLOWED);
		}

		if (m_settings.isReadOnly){
			return CreateResponse(request, imtrest::IProtocolEngine::SC_SERVICE_UNAVAILABLE, CreateErrorHeaders(
						imtfile::FileUploadProtocol::s_errorReadOnly,
						{{imtrest::HttpHeaderIds::s_retryAfter, QByteArrayLiteral("7")}}));
		}

		if (m_settings.conflicts > 0){
			--m_settings.conflicts;

			return CreateResponse(request, imtrest::IProtocolEngine::SC_CONFLICT, CreateOffsetHeaders(upload));
		}

		// The chunk: its range, or the whole content of an empty file
		qint64 first = 0;
		if (!received.contentRange.isEmpty()){
			imtrest::CHttpRangeTools::ContentRange range;
			if (!imtrest::CHttpRangeTools::ParseContentRange(received.contentRange, range)
						|| !range.IsByteRange()
						|| range.completeLength != upload.size
						|| range.GetLength() != body.size()){
				return CreateResponse(request, imtrest::IProtocolEngine::SC_BAD_REQUEST);
			}

			first = range.first;
		}
		else if (upload.size != 0 || !body.isEmpty()){
			return CreateResponse(request, imtrest::IProtocolEngine::SC_BAD_REQUEST);
		}

		if (!received.chunkSha256.isEmpty()){
			const bool isDamaged = (m_settings.damagedChunks > 0);
			if (isDamaged){
				--m_settings.damagedChunks;
			}

			if (isDamaged || QCryptographicHash::hash(body, QCryptographicHash::Sha256).toHex() != received.chunkSha256){
				return CreateResponse(
							request,
							imtrest::IProtocolEngine::SC_UNPROCESSABLE_ENTITY,
							CreateErrorHeaders(imtfile::FileUploadProtocol::s_errorChunkChecksum, CreateOffsetHeaders(upload)));
			}
		}

		const qint64 offset = upload.content.size();
		if (first > offset){
			return CreateResponse(request, imtrest::IProtocolEngine::SC_CONFLICT, CreateOffsetHeaders(upload));
		}

		// Only the bytes after the offset are written: a repeated chunk is no error
		if (first + body.size() > offset){
			upload.content.append(body.mid(offset - first));
		}

		if (m_settings.chunksBeforeTicketsEnd > 0 && ++upload.writtenChunks == m_settings.chunksBeforeTicketsEnd){
			upload.tickets.clear();
		}

		if (upload.content.size() < upload.size){
			return CreateResponse(request, imtrest::IProtocolEngine::SC_NO_CONTENT, CreateOffsetHeaders(upload));
		}

		if (m_settings.isFull){
			return CreateResponse(request, imtrest::IProtocolEngine::SC_INSUFFICIENT_STORAGE);
		}

		if (!upload.sha256.isEmpty() && GetSha256(upload.content) != upload.sha256){
			upload.isFailed = true;

			return CreateResponse(
						request,
						imtrest::IProtocolEngine::SC_UNPROCESSABLE_ENTITY,
						CreateErrorHeaders(imtfile::FileUploadProtocol::s_errorFileChecksum));
		}

		if (m_settings.isConfirmedLater && !upload.isCommitted){
			return CreateResponse(
						request,
						imtrest::IProtocolEngine::SC_ACCEPTED,
						CreateOffsetHeaders(upload),
						QJsonDocument(QJsonObject{{QStringLiteral("fileState"), QStringLiteral("Committing")}}).toJson(QJsonDocument::Compact));
		}

		upload.isCommitted = true;

		return CreateResponse(
					request,
					imtrest::IProtocolEngine::SC_CREATED,
					CreateOffsetHeaders(upload),
					QJsonDocument(QJsonObject{{QStringLiteral("sizeBytes"), upload.size}}).toJson(QJsonDocument::Compact));
	}

	mutable QMutex m_mutex;
	mutable Settings m_settings;
	mutable QMap<QByteArray, Upload> m_uploads;
	mutable QList<ReceivedRequest> m_requests;
};


/**
	The source of the test: it opens the uploads on the resource of the test and gives its tickets, and keeps what it was asked.
*/
class CTestUploadProvider: virtual public imtfile::IFileUploadProvider
{
public:
	explicit CTestUploadProvider(CTestUploadResourceComp& resource)
		:m_resource(resource)
	{
		m_timer.start();
	}

	QString baseUrl;
	// URLs of the upload resource before the one of the test: ones that do not answer, or the resource of the test through a proxy
	QStringList precedingUrls;
	// The descriptor of a new upload has its URLs
	bool isUrlGiven = true;
	Status refusal = Status::Ok;
	QString refusalMessage;
	Status renewalRefusal = Status::Ok;
	bool isRenewedTicketAccepted = true;
	Status cancelRefusal = Status::Ok;
	Status statusRefusal = Status::Ok;
	// The states that GetUploadStatus gives, one per call, the last one again and again; empty - the state of the resource
	QList<UploadState> states;
	// The next BeginUpload opens the upload, but its answer is lost on the way: InternalError, as a remote provider gives it
	bool isBeginAnswerLost = false;

	QList<UploadRequest> GetBeginRequests() const
	{
		QMutexLocker locker(&m_mutex);

		return m_beginRequests;
	}

	int GetRenewalCount() const
	{
		QMutexLocker locker(&m_mutex);

		return m_renewalCount;
	}

	int GetStatusCount() const
	{
		QMutexLocker locker(&m_mutex);

		return m_statusCount;
	}

	// When GetUploadStatus was called, ms since the provider was made
	QList<qint64> GetStatusTimes() const
	{
		QMutexLocker locker(&m_mutex);

		return m_statusTimes;
	}

	QByteArrayList GetCancelledUploads() const
	{
		QMutexLocker locker(&m_mutex);

		return m_cancelledUploads;
	}

	// reimplemented (imtfile::IFileUploadProvider)
	Status BeginUpload(const UploadRequest& request, UploadDescriptor& upload, QString& message) override
	{
		QMutexLocker locker(&m_mutex);
		m_beginRequests.append(request);
		if (refusal != Status::Ok){
			message = refusalMessage;

			return refusal;
		}

		// A repeated request with the key of an upload gets that upload, as from a source
		const auto keyedIter = m_keyedUploads.constFind(request.idempotencyKey);
		if (!request.idempotencyKey.isEmpty() && keyedIter != m_keyedUploads.constEnd()){
			upload = keyedIter.value();

			return Status::Ok;
		}

		const QByteArray uploadId = QByteArrayLiteral("upload-") + QByteArray::number(m_beginRequests.size());
		const QByteArray ticket = uploadId + QByteArrayLiteral("-ticket-0");
		m_resource.AddUpload(uploadId, request.size, request.sha256, ticket);

		upload.uploadId = uploadId;
		upload.versionNumber = 1;
		upload.target = CreateTarget(uploadId, ticket);
		if (!isUrlGiven){
			upload.target.url.clear();
			upload.target.alternativeUrls.clear();
		}
		upload.chunkSize = s_chunkSize;
		upload.maxChunkSize = 4 * s_chunkSize;
		upload.expiresAt = QDateTime::currentDateTimeUtc().addDays(1);
		if (!request.idempotencyKey.isEmpty()){
			m_keyedUploads.insert(request.idempotencyKey, upload);
		}

		if (isBeginAnswerLost){
			isBeginAnswerLost = false;
			upload = UploadDescriptor();
			message = QStringLiteral("Unable to begin the upload of '%1'").arg(request.path);

			return Status::InternalError;
		}

		return Status::Ok;
	}

	Status RenewUploadTicket(const QByteArray& uploadId, UploadTarget& target, QString& message) override
	{
		QMutexLocker locker(&m_mutex);
		++m_renewalCount;
		if (renewalRefusal != Status::Ok){
			message = QStringLiteral("The ticket is refused");

			return renewalRefusal;
		}

		const QByteArray ticket = uploadId + QByteArrayLiteral("-ticket-") + QByteArray::number(m_renewalCount);
		if (isRenewedTicketAccepted){
			m_resource.AcceptTicket(uploadId, ticket);
		}

		target = CreateTarget(uploadId, ticket);

		return Status::Ok;
	}

	Status CancelUpload(const QByteArray& uploadId, QString& message) override
	{
		QMutexLocker locker(&m_mutex);
		if (cancelRefusal != Status::Ok){
			message = QStringLiteral("The source cannot be reached");

			return cancelRefusal;
		}

		m_cancelledUploads.append(uploadId);
		m_resource.Cancel(uploadId);

		return Status::Ok;
	}

	Status GetUploadStatus(const QByteArray& uploadId, UploadStatus& status, QString& message) const override
	{
		QMutexLocker locker(&m_mutex);
		++m_statusCount;
		m_statusTimes.append(m_timer.elapsed());
		if (statusRefusal != Status::Ok){
			message = QStringLiteral("The state is not known now");

			return statusRefusal;
		}

		status.state = states.isEmpty() ? m_resource.GetState(uploadId) : states.value(qMin(m_statusCount, int(states.size())) - 1);

		return Status::Ok;
	}

private:
	UploadTarget CreateTarget(const QByteArray& uploadId, const QByteArray& ticket) const
	{
		const QString resourcePath = QStringLiteral("/uploads/") + QString::fromUtf8(uploadId);
		QStringList urls;
		for (const QString& url : precedingUrls){
			urls.append(url + resourcePath);
		}
		urls.append(baseUrl + resourcePath);

		UploadTarget retVal;
		retVal.ticket = ticket;
		retVal.url = urls.takeFirst();
		retVal.alternativeUrls = urls;
		retVal.ticketExpiresAt = QDateTime::currentDateTimeUtc().addSecs(3600);

		return retVal;
	}

	CTestUploadResourceComp& m_resource;
	mutable QMutex m_mutex;
	QList<UploadRequest> m_beginRequests;
	int m_renewalCount = 0;
	mutable int m_statusCount = 0;
	mutable QList<qint64> m_statusTimes;
	QByteArrayList m_cancelledUploads;
	QElapsedTimer m_timer;
	// The uploads by their idempotency keys
	QMap<QByteArray, UploadDescriptor> m_keyedUploads;
};


/**
	The server of the real components: the TCP server and the HTTP engine, with the upload resource of the test. It accepts the
	connections in the thread of the test.
*/
struct CUploadServer
{
	icomp::TSimSharedComponentPtr<CTestUploadResourceComp> resource;
	icomp::TSimSharedComponentPtr<imtrest::CHttpProtocolEngineComp> engine;
	TSimModelComponentPtr<imtcom::CServerConnectionInterfaceParamComp> connection;
	// Destroyed first: its threads go before the components they use
	icomp::TSimComponentWrap<imtrest::CTcpServerComp> server;
	int port = 0;

	CUploadServer()
	{
		port = FindFreePort();

		resource->dispatcherPtr = &server;
		resource->InitComponent();
		engine->InitComponent();
		connection->SetIntAttr("DefaultHttpPort", port);
		connection->InitComponent();
		server.SetIntAttr("ThreadsLimit", 4);
		server.SetBoolAttr("StartServerOnCreate", true);
		server.SetRef("RequestHandler", resource);
		server.SetRef("ProtocolEngine", engine);
		server.SetRef("ServerInterface", connection);
		server.InitComponent();
	}

	QString GetBaseUrl() const
	{
		return QStringLiteral("http://127.0.0.1:%1").arg(port);
	}
};


struct CUploadFixture
{
	QTemporaryDir directory;
	CUploadServer server;
	CTestUploadProvider provider{*server.resource};
	imtrest::CFileUploader uploader{provider};
	QByteArray content = CreateContent(s_fileSize);
	QString filePath;
	UploadRequest request;
	UploadDescriptor upload;

	QMutex progressMutex;
	QList<QPair<qint64, qint64>> progress;
	// Set by the progress function once it reports more bytes than these
	std::atomic<bool>* cancelAfterBytesPtr = nullptr;
	qint64 cancelAfterBytes = 0;

	CUploadFixture()
	{
		filePath = directory.filePath(QStringLiteral("setup.bin"));
		WriteFile(filePath, content);
		provider.baseUrl = server.GetBaseUrl();
		request.path = s_remotePath;
		request.mimeType = QStringLiteral("application/octet-stream");
		request.versionComment = QStringLiteral("Build 42");
	}

	// The upload runs in a thread of its own, the server answers in this one
	Result Upload(QString& error, const std::atomic<bool>* isCanceledPtr = nullptr)
	{
		std::atomic<bool> isNotCanceled{false};
		const std::atomic<bool>& isCanceled = (isCanceledPtr != nullptr) ? *isCanceledPtr : isNotCanceled;

		Result result = Result::Failed;
		const imtrest::CFileUploader::ProgressFunction progressFunction = [this](qint64 sentBytes, qint64 totalBytes){
			QMutexLocker locker(&progressMutex);
			progress.append(qMakePair(sentBytes, totalBytes));
			if (cancelAfterBytesPtr != nullptr && sentBytes > cancelAfterBytes){
				*cancelAfterBytesPtr = true;
			}
		};

		std::unique_ptr<QThread> threadPtr(QThread::create([this, &result, &isCanceled, &progressFunction, &error](){
			result = uploader.Upload(filePath, request, upload, isCanceled, progressFunction, error);
		}));
		threadPtr->start();
		while (!threadPtr->wait(10)){
			QCoreApplication::processEvents();
		}

		return result;
	}

	// An upload that a call before opened, and the bytes that the resource has of it
	void OpenUpload(const QByteArray& receivedContent)
	{
		UploadRequest fileRequest = request;
		fileRequest.size = content.size();
		fileRequest.sha256 = GetSha256(content);
		QString message;
		provider.BeginUpload(fileRequest, upload, message);
		server.resource->SetContent(upload.uploadId, receivedContent);
	}
};


} // namespace


// The content goes in chunks of the size of the descriptor, each with its range, its hash and the ticket; nothing is left after it
void CFileUploaderTest::UploadsTheFileInChunksTest()
{
	CUploadFixture fixture;

	QString error;
	QCOMPARE(fixture.Upload(error), Result::Completed);
	QVERIFY2(error.isEmpty(), qPrintable(error));
	QVERIFY(fixture.upload.uploadId.isEmpty());

	// The upload is opened with the size and the SHA-256 of the file and the properties of the request
	const QList<UploadRequest> beginRequests = fixture.provider.GetBeginRequests();
	QCOMPARE(beginRequests.size(), 1);
	QCOMPARE(beginRequests[0].path, s_remotePath);
	QCOMPARE(beginRequests[0].size, s_fileSize);
	QCOMPARE(beginRequests[0].sha256, GetSha256(fixture.content));
	QCOMPARE(beginRequests[0].mimeType, QStringLiteral("application/octet-stream"));
	QCOMPARE(beginRequests[0].versionComment, QStringLiteral("Build 42"));
	// The request has no idempotency key: the uploader makes one
	QVERIFY(!beginRequests[0].idempotencyKey.isEmpty());

	QVERIFY(fixture.server.resource->GetContent("upload-1") == fixture.content);
	QCOMPARE(fixture.server.resource->GetState("upload-1"), UploadState::Committed);

	const QList<CTestUploadResourceComp::ReceivedRequest> requests = fixture.server.resource->GetRequests();
	QCOMPARE(requests.size(), 4);
	QCOMPARE(requests[0].method, imtrest::CHttpRequest::MT_HEAD);

	const QList<CTestUploadResourceComp::ReceivedRequest> puts = fixture.server.resource->GetPuts();
	QCOMPARE(puts.size(), 3);
	for (int index = 0; index < puts.size(); ++index){
		const qint64 first = index * s_chunkSize;
		const qint64 length = qMin(s_chunkSize, s_fileSize - first);
		QCOMPARE(puts[index].ticket, QByteArrayLiteral("upload-1-ticket-0"));
		QCOMPARE(puts[index].contentRange, imtrest::CHttpRangeTools::CreateContentRange(first, length, s_fileSize));
		QCOMPARE(puts[index].contentLength, QByteArray::number(length));
		QCOMPARE(puts[index].chunkSha256, GetSha256(fixture.content.mid(first, length)).toLatin1());
	}

	QVERIFY(!fixture.progress.isEmpty());
	QCOMPARE(fixture.progress.last(), qMakePair(s_fileSize, s_fileSize));
}


// An empty file is one PUT without a body and without Content-Range
void CFileUploaderTest::EmptyFileIsOneEmptyChunkTest()
{
	CUploadFixture fixture;
	fixture.content.clear();
	QVERIFY(WriteFile(fixture.filePath, fixture.content));

	QString error;
	QCOMPARE(fixture.Upload(error), Result::Completed);
	QVERIFY2(error.isEmpty(), qPrintable(error));
	QCOMPARE(fixture.provider.GetBeginRequests().value(0).size, Q_INT64_C(0));
	QCOMPARE(fixture.server.resource->GetState("upload-1"), UploadState::Committed);

	const QList<CTestUploadResourceComp::ReceivedRequest> puts = fixture.server.resource->GetPuts();
	QCOMPARE(puts.size(), 1);
	QVERIFY(puts[0].contentRange.isEmpty());
	QCOMPARE(puts[0].contentLength, QByteArrayLiteral("0"));
	QCOMPARE(puts[0].bodySize, Q_INT64_C(0));
}


// A SHA-256 that the caller knows is not computed again
void CFileUploaderTest::GivenSha256IsTakenTest()
{
	CUploadFixture fixture;
	fixture.request.sha256 = GetSha256(fixture.content);
	fixture.request.size = 1;

	QString error;
	QCOMPARE(fixture.Upload(error), Result::Completed);
	QVERIFY2(error.isEmpty(), qPrintable(error));

	const QList<UploadRequest> beginRequests = fixture.provider.GetBeginRequests();
	QCOMPARE(beginRequests.size(), 1);
	QCOMPARE(beginRequests[0].sha256, fixture.request.sha256);
	// The size is always the one of the file
	QCOMPARE(beginRequests[0].size, s_fileSize);
}


// A descriptor of a call before: the upload goes on from the bytes that the resource has, without a new upload
void CFileUploaderTest::UploadGoesOnFromTheOffsetOfTheResourceTest()
{
	CUploadFixture fixture;
	const qint64 receivedBytes = s_chunkSize + 1000;
	fixture.OpenUpload(fixture.content.left(receivedBytes));

	QString error;
	QCOMPARE(fixture.Upload(error), Result::Completed);
	QVERIFY2(error.isEmpty(), qPrintable(error));
	QCOMPARE(fixture.provider.GetBeginRequests().size(), 1);
	QVERIFY(fixture.server.resource->GetContent("upload-1") == fixture.content);

	const QList<CTestUploadResourceComp::ReceivedRequest> requests = fixture.server.resource->GetRequests();
	QCOMPARE(requests.first().method, imtrest::CHttpRequest::MT_HEAD);
	const QList<CTestUploadResourceComp::ReceivedRequest> puts = fixture.server.resource->GetPuts();
	QCOMPARE(puts.size(), 2);
	QCOMPARE(puts[0].contentRange, imtrest::CHttpRangeTools::CreateContentRange(receivedBytes, s_chunkSize, s_fileSize));
	QCOMPARE(fixture.progress.first(), qMakePair(receivedBytes, s_fileSize));
}


// 409 tells the offset of the resource: the chunk goes from there
void CFileUploaderTest::ConflictGoesOnFromTheToldOffsetTest()
{
	CUploadFixture fixture;
	CTestUploadResourceComp::Settings settings;
	settings.conflicts = 2;
	fixture.server.resource->SetSettings(settings);

	QString error;
	QCOMPARE(fixture.Upload(error), Result::Completed);
	QVERIFY2(error.isEmpty(), qPrintable(error));
	QVERIFY(fixture.server.resource->GetContent("upload-1") == fixture.content);
	QCOMPARE(fixture.server.resource->GetPuts().size(), 5);
}


// An upload that another connection writes, or whose offset does not settle, fails and stays open
void CFileUploaderTest::ConflictsAreLimitedTest()
{
	CUploadFixture fixture;
	CTestUploadResourceComp::Settings settings;
	settings.conflicts = 100;
	fixture.server.resource->SetSettings(settings);

	QString error;
	QCOMPARE(fixture.Upload(error), Result::Failed);
	QVERIFY(error.contains(QStringLiteral("another connection")));
	QCOMPARE(fixture.upload.uploadId, QByteArrayLiteral("upload-1"));
	QCOMPARE(fixture.server.resource->GetPuts().size(), 4);
	QVERIFY(fixture.provider.GetCancelledUploads().isEmpty());
}


void CFileUploaderTest::RefusedTicketIsRenewedTest_data()
{
	QTest::addColumn<bool>("isRefusedAtStart");

	QTest::newRow("refused to HEAD") << true;
	QTest::newRow("refused to PUT") << false;
}


// A refused ticket is renewed, and the upload goes on with the new ticket from where it was
void CFileUploaderTest::RefusedTicketIsRenewedTest()
{
	QFETCH(bool, isRefusedAtStart);

	CUploadFixture fixture;
	if (isRefusedAtStart){
		fixture.OpenUpload(fixture.content.left(1000));
		fixture.server.resource->EndTickets("upload-1");
	}
	else{
		CTestUploadResourceComp::Settings settings;
		settings.chunksBeforeTicketsEnd = 1;
		fixture.server.resource->SetSettings(settings);
	}

	QString error;
	QCOMPARE(fixture.Upload(error), Result::Completed);
	QVERIFY2(error.isEmpty(), qPrintable(error));
	QCOMPARE(fixture.provider.GetRenewalCount(), 1);
	QVERIFY(fixture.server.resource->GetContent("upload-1") == fixture.content);

	const QList<CTestUploadResourceComp::ReceivedRequest> requests = fixture.server.resource->GetRequests();
	QCOMPARE(requests.last().ticket, QByteArrayLiteral("upload-1-ticket-1"));
}


// Tickets that the resource keeps refusing end the call after the renewals of a call; the upload stays open
void CFileUploaderTest::TicketRenewalsAreLimitedTest()
{
	CUploadFixture fixture;
	fixture.uploader.SetMaxTicketRenewals(2);
	fixture.provider.isRenewedTicketAccepted = false;
	fixture.OpenUpload(QByteArray());
	fixture.server.resource->EndTickets("upload-1");

	QString error;
	QCOMPARE(fixture.Upload(error), Result::Failed);
	QVERIFY(!error.isEmpty());
	QCOMPARE(fixture.provider.GetRenewalCount(), 2);
	QCOMPARE(fixture.upload.uploadId, QByteArrayLiteral("upload-1"));
}


// A source that gives no new ticket as for a closed upload, but tells that the upload is open: it cannot go on and is cancelled
void CFileUploaderTest::RefusedRenewalEndsTheUploadTest()
{
	CUploadFixture fixture;
	fixture.provider.renewalRefusal = Status::UploadExpired;
	fixture.OpenUpload(QByteArray());
	fixture.server.resource->EndTickets("upload-1");

	QString error;
	QCOMPARE(fixture.Upload(error), Result::Failed);
	QCOMPARE(error, QStringLiteral("The ticket is refused"));
	QVERIFY(fixture.upload.uploadId.isEmpty());
	QCOMPARE(fixture.provider.GetCancelledUploads(), QByteArrayList{QByteArrayLiteral("upload-1")});
}


// The answer to the last chunk was lost and the ticket expired before the next call: the source gives no new ticket for the closed
// upload, and its state tells that the upload is committed
void CFileUploaderTest::RefusedRenewalOfCommittedUploadCompletesItTest()
{
	CUploadFixture fixture;
	fixture.provider.renewalRefusal = Status::UploadExpired;
	fixture.provider.states = {UploadState::Committed};
	fixture.OpenUpload(fixture.content);
	fixture.server.resource->EndTickets("upload-1");

	QString error;
	QCOMPARE(fixture.Upload(error), Result::Completed);
	QVERIFY2(error.isEmpty(), qPrintable(error));
	QVERIFY(fixture.upload.uploadId.isEmpty());
	QCOMPARE(fixture.provider.GetRenewalCount(), 1);
	QVERIFY(fixture.provider.GetCancelledUploads().isEmpty());
	QVERIFY(fixture.server.resource->GetPuts().isEmpty());
}


// The source gives no new ticket for the closed upload and cannot tell its state now: the upload stays for a next call
void CFileUploaderTest::RefusedRenewalWithUnknownStateKeepsTheUploadTest()
{
	CUploadFixture fixture;
	fixture.provider.renewalRefusal = Status::UploadExpired;
	fixture.provider.statusRefusal = Status::InternalError;
	fixture.OpenUpload(fixture.content);
	fixture.server.resource->EndTickets("upload-1");

	QString error;
	QCOMPARE(fixture.Upload(error), Result::Failed);
	QCOMPARE(error, QStringLiteral("The state is not known now"));
	QCOMPARE(fixture.upload.uploadId, QByteArrayLiteral("upload-1"));
	QVERIFY(fixture.provider.GetCancelledUploads().isEmpty());
}


// A source that cannot give a ticket now keeps the upload open for a next call
void CFileUploaderTest::UnavailableRenewalKeepsTheUploadTest()
{
	CUploadFixture fixture;
	fixture.provider.renewalRefusal = Status::NoStorageAvailable;
	fixture.OpenUpload(QByteArray());
	fixture.server.resource->EndTickets("upload-1");

	QString error;
	QCOMPARE(fixture.Upload(error), Result::Failed);
	QCOMPARE(error, QStringLiteral("The ticket is refused"));
	QCOMPARE(fixture.upload.uploadId, QByteArrayLiteral("upload-1"));
}


// A URL that does not answer is left for the next one of the descriptor
void CFileUploaderTest::AlternativeUrlIsTriedTest()
{
	CUploadFixture fixture;
	fixture.provider.precedingUrls = {QStringLiteral("http://127.0.0.1:%1").arg(FindFreePort())};

	QString error;
	QCOMPARE(fixture.Upload(error), Result::Completed);
	QVERIFY2(error.isEmpty(), qPrintable(error));
	QVERIFY(fixture.server.resource->GetContent("upload-1") == fixture.content);
}


void CFileUploaderTest::UnavailableProxyIsLeftForTheNextUrlTest_data()
{
	QTest::addColumn<bool>("isHeadRefused");

	QTest::newRow("503 to HEAD") << true;
	QTest::newRow("503 to PUT") << false;
}


// A 503 without the code of the resource comes from a proxy on the way: the next URL of the resource is tried, and HEAD there tells
// where to go on
void CFileUploaderTest::UnavailableProxyIsLeftForTheNextUrlTest()
{
	QFETCH(bool, isHeadRefused);

	CUploadFixture fixture;
	// The first URL leads to the resource of the test through a proxy
	fixture.provider.precedingUrls = {fixture.server.GetBaseUrl() + QStringLiteral("/proxy")};
	CTestUploadResourceComp::Settings settings;
	settings.unavailableHeads = isHeadRefused ? 1 : 0;
	settings.unavailablePuts = isHeadRefused ? 0 : 1;
	fixture.server.resource->SetSettings(settings);

	QString error;
	QCOMPARE(fixture.Upload(error), Result::Completed);
	QVERIFY2(error.isEmpty(), qPrintable(error));
	QVERIFY(fixture.server.resource->GetContent("upload-1") == fixture.content);
	QVERIFY(fixture.provider.GetCancelledUploads().isEmpty());

	const QList<CTestUploadResourceComp::ReceivedRequest> requests = fixture.server.resource->GetRequests();
	const int refusedIndex = isHeadRefused ? 0 : 1;
	QVERIFY(requests.size() > refusedIndex + 1);
	QVERIFY(requests[refusedIndex].path.startsWith("/proxy/"));
	QCOMPARE(requests[refusedIndex + 1].method, imtrest::CHttpRequest::MT_HEAD);
	QVERIFY(!requests[refusedIndex + 1].path.startsWith("/proxy/"));
}


// When no URL answers, the call fails and the upload stays open for a next call
void CFileUploaderTest::NoReachableUrlKeepsTheUploadTest()
{
	CUploadFixture fixture;
	fixture.provider.baseUrl = QStringLiteral("http://127.0.0.1:%1").arg(FindFreePort());
	fixture.provider.precedingUrls = {QStringLiteral("http://127.0.0.1:%1").arg(FindFreePort())};

	QString error;
	QCOMPARE(fixture.Upload(error), Result::Failed);
	QVERIFY(error.contains(QStringLiteral("Unable to reach")));
	QCOMPARE(fixture.upload.uploadId, QByteArrayLiteral("upload-1"));
	QVERIFY(fixture.provider.GetCancelledUploads().isEmpty());
}


// 202: the content is stored, and the state of the upload is asked until the source confirms it
void CFileUploaderTest::AcceptedContentIsConfirmedLaterTest()
{
	CUploadFixture fixture;
	CTestUploadResourceComp::Settings settings;
	settings.isConfirmedLater = true;
	fixture.server.resource->SetSettings(settings);
	fixture.provider.states = {UploadState::Committing, UploadState::Committed};

	QString error;
	QCOMPARE(fixture.Upload(error), Result::Completed);
	QVERIFY2(error.isEmpty(), qPrintable(error));
	QCOMPARE(fixture.provider.GetStatusCount(), 2);
	QVERIFY(fixture.upload.uploadId.isEmpty());
}


// A confirmation that does not come in the commit timeout fails the call at the timeout; the upload stays open
void CFileUploaderTest::UnconfirmedUploadFailsAfterTheCommitTimeoutTest()
{
	CUploadFixture fixture;
	fixture.uploader.SetCommitTimeout(2000);
	CTestUploadResourceComp::Settings settings;
	settings.isConfirmedLater = true;
	fixture.server.resource->SetSettings(settings);
	fixture.provider.states = {UploadState::Committing};

	QString error;
	QCOMPARE(fixture.Upload(error), Result::Failed);
	QVERIFY(error.contains(QStringLiteral("has not confirmed")));
	QCOMPARE(fixture.upload.uploadId, QByteArrayLiteral("upload-1"));

	// The state is asked for 500 ms after the content is sent, then 1000 ms later, and the last time at the timeout (2000 ms), not
	// after a whole pause of 2000 ms (3500 ms)
	const QList<qint64> statusTimes = fixture.provider.GetStatusTimes();
	QVERIFY(statusTimes.size() >= 2);
	const qint64 lastWaitMs = statusTimes.last() - statusTimes.first();
	QVERIFY2(lastWaitMs < 2500, qPrintable(QStringLiteral("The last state was asked for %1 ms after the first one").arg(lastWaitMs)));
}


// A chunk refused for its hash is not written and goes again
void CFileUploaderTest::DamagedChunkIsSentAgainTest()
{
	CUploadFixture fixture;
	CTestUploadResourceComp::Settings settings;
	settings.damagedChunks = 2;
	fixture.server.resource->SetSettings(settings);

	QString error;
	QCOMPARE(fixture.Upload(error), Result::Completed);
	QVERIFY2(error.isEmpty(), qPrintable(error));
	QVERIFY(fixture.server.resource->GetContent("upload-1") == fixture.content);

	const QList<CTestUploadResourceComp::ReceivedRequest> puts = fixture.server.resource->GetPuts();
	QCOMPARE(puts.size(), 5);
	QCOMPARE(puts[2].contentRange, puts[0].contentRange);
}


// Content that is not the one of the SHA-256 of the upload ends the upload
void CFileUploaderTest::WrongContentEndsTheUploadTest()
{
	CUploadFixture fixture;
	fixture.request.sha256 = GetSha256(QByteArrayLiteral("another content"));

	QString error;
	QCOMPARE(fixture.Upload(error), Result::Failed);
	QVERIFY(error.contains(QStringLiteral("SHA-256")));
	QVERIFY(fixture.upload.uploadId.isEmpty());
	QCOMPARE(fixture.server.resource->GetState("upload-1"), UploadState::Failed);
	// The resource has ended the upload itself
	QVERIFY(fixture.provider.GetCancelledUploads().isEmpty());
}


// A refused upload fails with the message of the source, and nothing goes to an upload resource
void CFileUploaderTest::RefusedUploadFailsWithItsMessageTest()
{
	CUploadFixture fixture;
	fixture.provider.refusal = Status::NameConflict;
	fixture.provider.refusalMessage = QStringLiteral("NameConflict: the name 'setup.bin' is taken in the folder");

	QString error;
	QCOMPARE(fixture.Upload(error), Result::Failed);
	QCOMPARE(error, fixture.provider.refusalMessage);
	QVERIFY(fixture.upload.uploadId.isEmpty());
	// The refusal opens no upload: its key is not kept
	QVERIFY(fixture.upload.idempotencyKey.isEmpty());
	QVERIFY(fixture.server.resource->GetRequests().isEmpty());
}


// The answer of the source to the opening is lost on the way: the call fails with the idempotency key in the descriptor, and a next
// call gets the upload that the lost answer has opened instead of opening another one (NameConflict for a new file)
void CFileUploaderTest::LostOpeningAnswerIsRecoveredTest()
{
	CUploadFixture fixture;
	fixture.provider.isBeginAnswerLost = true;

	QString error;
	QCOMPARE(fixture.Upload(error), Result::Failed);
	QVERIFY(fixture.upload.uploadId.isEmpty());
	QVERIFY(!fixture.upload.idempotencyKey.isEmpty());
	QVERIFY(fixture.server.resource->GetRequests().isEmpty());

	QCOMPARE(fixture.Upload(error), Result::Completed);
	QVERIFY2(error.isEmpty(), qPrintable(error));
	const QList<UploadRequest> beginRequests = fixture.provider.GetBeginRequests();
	QCOMPARE(beginRequests.size(), 2);
	QCOMPARE(beginRequests[1].idempotencyKey, beginRequests[0].idempotencyKey);
	QVERIFY(fixture.server.resource->GetContent("upload-1") == fixture.content);
	QVERIFY(fixture.upload.uploadId.isEmpty());
	QVERIFY(fixture.upload.idempotencyKey.isEmpty());
}


// A caller that keeps its own idempotency key gets the upload opened by a lost answer also without the descriptor, e.g. after a crash
void CFileUploaderTest::KeyOfTheCallerRecoversTheUploadTest()
{
	CUploadFixture fixture;
	fixture.request.idempotencyKey = QByteArrayLiteral("release-1.0-setup");
	fixture.provider.isBeginAnswerLost = true;

	QString error;
	QCOMPARE(fixture.Upload(error), Result::Failed);
	QCOMPARE(fixture.upload.idempotencyKey, fixture.request.idempotencyKey);

	// The descriptor was not saved
	fixture.upload = UploadDescriptor();
	QCOMPARE(fixture.Upload(error), Result::Completed);
	QVERIFY2(error.isEmpty(), qPrintable(error));
	const QList<UploadRequest> beginRequests = fixture.provider.GetBeginRequests();
	QCOMPARE(beginRequests.size(), 2);
	QCOMPARE(beginRequests[0].idempotencyKey, QByteArrayLiteral("release-1.0-setup"));
	QCOMPARE(beginRequests[1].idempotencyKey, QByteArrayLiteral("release-1.0-setup"));
	QVERIFY(fixture.server.resource->GetContent("upload-1") == fixture.content);
}


// The resource does not know an upload that the source has committed (the answer to the last chunk was lost): it is completed
void CFileUploaderTest::CommittedUploadUnknownToTheResourceIsCompletedTest()
{
	CUploadFixture fixture;
	fixture.OpenUpload(fixture.content);
	CTestUploadResourceComp::Settings settings;
	settings.isForgetting = true;
	fixture.server.resource->SetSettings(settings);
	fixture.provider.states = {UploadState::Committed};

	QString error;
	QCOMPARE(fixture.Upload(error), Result::Completed);
	QVERIFY2(error.isEmpty(), qPrintable(error));
	QVERIFY(fixture.upload.uploadId.isEmpty());
}


// An open upload that its resource does not have cannot be completed: it is cancelled
void CFileUploaderTest::OpenUploadLostByTheResourceIsCancelledTest()
{
	CUploadFixture fixture;
	fixture.OpenUpload(QByteArray());
	CTestUploadResourceComp::Settings settings;
	settings.isForgetting = true;
	fixture.server.resource->SetSettings(settings);
	fixture.provider.states = {UploadState::Receiving};

	QString error;
	QCOMPARE(fixture.Upload(error), Result::Failed);
	QVERIFY(error.contains(QStringLiteral("does not have the upload")));
	QVERIFY(fixture.upload.uploadId.isEmpty());
	QCOMPARE(fixture.provider.GetCancelledUploads(), QByteArrayList{QByteArrayLiteral("upload-1")});
}


// An upload that has ended (410) is not continued: a next call opens a new one
void CFileUploaderTest::EndedUploadIsNotContinuedTest()
{
	CUploadFixture fixture;
	fixture.OpenUpload(fixture.content.left(1000));
	fixture.server.resource->Cancel("upload-1");

	QString error;
	QCOMPARE(fixture.Upload(error), Result::Failed);
	QVERIFY(error.contains(QStringLiteral("cancelled")));
	QVERIFY(fixture.upload.uploadId.isEmpty());

	QCOMPARE(fixture.Upload(error), Result::Completed);
	QVERIFY2(error.isEmpty(), qPrintable(error));
	QCOMPARE(fixture.provider.GetBeginRequests().size(), 2);
	QVERIFY(fixture.server.resource->GetContent("upload-2") == fixture.content);
}


// A resource that takes no uploads for a while fails the call: its other URLs lead to the same resource and are not tried. The upload
// stays open.
void CFileUploaderTest::ReadOnlyResourceKeepsTheUploadTest()
{
	CUploadFixture fixture;
	fixture.provider.precedingUrls = {fixture.server.GetBaseUrl() + QStringLiteral("/proxy")};
	CTestUploadResourceComp::Settings settings;
	settings.isReadOnly = true;
	fixture.server.resource->SetSettings(settings);

	QString error;
	QCOMPARE(fixture.Upload(error), Result::Failed);
	QVERIFY(error.contains(QStringLiteral("after 7 s")));
	QCOMPARE(fixture.upload.uploadId, QByteArrayLiteral("upload-1"));
	QVERIFY(fixture.provider.GetCancelledUploads().isEmpty());
	QCOMPARE(fixture.server.resource->GetPuts().size(), 1);
}


// A resource without space for the file cannot complete the upload: it is cancelled
void CFileUploaderTest::FullResourceCancelsTheUploadTest()
{
	CUploadFixture fixture;
	CTestUploadResourceComp::Settings settings;
	settings.isFull = true;
	fixture.server.resource->SetSettings(settings);

	QString error;
	QCOMPARE(fixture.Upload(error), Result::Failed);
	QVERIFY(error.contains(QStringLiteral("no space")));
	QVERIFY(fixture.upload.uploadId.isEmpty());
	QCOMPARE(fixture.provider.GetCancelledUploads(), QByteArrayList{QByteArrayLiteral("upload-1")});
}


// A local file of another size than the upload is not the file of the upload: the upload is cancelled
void CFileUploaderTest::FileOfAnotherSizeIsNotContinuedTest()
{
	CUploadFixture fixture;
	fixture.OpenUpload(fixture.content.left(1000));
	QVERIFY(WriteFile(fixture.filePath, fixture.content.left(s_fileSize - 1)));

	QString error;
	QCOMPARE(fixture.Upload(error), Result::Failed);
	QVERIFY(error.contains(QStringLiteral("is not the one of the upload")));
	QVERIFY(fixture.upload.uploadId.isEmpty());
	QCOMPARE(fixture.provider.GetCancelledUploads(), QByteArrayList{QByteArrayLiteral("upload-1")});
	QCOMPARE(fixture.server.resource->GetPuts().size(), 0);
}


// The source cannot be reached to cancel an upload that cannot be completed: the upload stays in the descriptor, and a next call
// cancels it
void CFileUploaderTest::UncancelledUploadStaysForTheNextCallTest()
{
	CUploadFixture fixture;
	fixture.OpenUpload(fixture.content.left(1000));
	QVERIFY(WriteFile(fixture.filePath, fixture.content.left(s_fileSize - 1)));
	fixture.provider.cancelRefusal = Status::InternalError;

	QString error;
	QCOMPARE(fixture.Upload(error), Result::Failed);
	QVERIFY(error.contains(QStringLiteral("is not the one of the upload")));
	QVERIFY(error.contains(QStringLiteral("not cancelled: The source cannot be reached")));
	QCOMPARE(fixture.upload.uploadId, QByteArrayLiteral("upload-1"));
	QVERIFY(fixture.provider.GetCancelledUploads().isEmpty());

	fixture.provider.cancelRefusal = Status::Ok;
	QCOMPARE(fixture.Upload(error), Result::Failed);
	QVERIFY(error.contains(QStringLiteral("is not the one of the upload")));
	QVERIFY(!error.contains(QStringLiteral("not cancelled")));
	QVERIFY(fixture.upload.uploadId.isEmpty());
	QCOMPARE(fixture.provider.GetCancelledUploads(), QByteArrayList{QByteArrayLiteral("upload-1")});
	QCOMPARE(fixture.provider.GetBeginRequests().size(), 1);
}


// An upload that the source does not know any more needs no cancellation: the refusal of the cancellation does not keep it
void CFileUploaderTest::UnknownUploadIsNotKeptForCancellationTest()
{
	CUploadFixture fixture;
	fixture.OpenUpload(fixture.content.left(1000));
	QVERIFY(WriteFile(fixture.filePath, fixture.content.left(s_fileSize - 1)));
	fixture.provider.cancelRefusal = Status::NotFound;

	QString error;
	QCOMPARE(fixture.Upload(error), Result::Failed);
	QVERIFY(error.contains(QStringLiteral("is not the one of the upload")));
	QVERIFY(!error.contains(QStringLiteral("not cancelled")));
	QVERIFY(fixture.upload.uploadId.isEmpty());
}


// An upload without its resource cannot go on: it is cancelled, by a next call when the source cannot be reached for that at first
void CFileUploaderTest::UploadWithoutResourceIsCancelledTest()
{
	CUploadFixture fixture;
	fixture.provider.isUrlGiven = false;
	fixture.provider.cancelRefusal = Status::InternalError;

	QString error;
	QCOMPARE(fixture.Upload(error), Result::Failed);
	QVERIFY(error.contains(QStringLiteral("has no upload resource")));
	QVERIFY(error.contains(QStringLiteral("not cancelled")));
	QCOMPARE(fixture.upload.uploadId, QByteArrayLiteral("upload-1"));

	fixture.provider.cancelRefusal = Status::Ok;
	QCOMPARE(fixture.Upload(error), Result::Failed);
	QVERIFY(error.contains(QStringLiteral("has no upload resource")));
	QVERIFY(fixture.upload.uploadId.isEmpty());
	QCOMPARE(fixture.provider.GetCancelledUploads(), QByteArrayList{QByteArrayLiteral("upload-1")});
	QCOMPARE(fixture.provider.GetBeginRequests().size(), 1);
	QVERIFY(fixture.server.resource->GetRequests().isEmpty());
}


// A canceled call keeps the upload open, and the next call completes it from where the resource is
void CFileUploaderTest::CancelKeepsTheUploadForTheNextCallTest()
{
	CUploadFixture fixture;
	std::atomic<bool> isCanceled{false};
	fixture.cancelAfterBytesPtr = &isCanceled;
	fixture.cancelAfterBytes = s_chunkSize;

	QString error;
	QCOMPARE(fixture.Upload(error, &isCanceled), Result::Canceled);
	QCOMPARE(fixture.upload.uploadId, QByteArrayLiteral("upload-1"));
	QVERIFY(fixture.provider.GetCancelledUploads().isEmpty());
	QVERIFY(fixture.server.resource->GetContent("upload-1").size() >= s_chunkSize);

	fixture.cancelAfterBytesPtr = nullptr;
	isCanceled = false;
	QCOMPARE(fixture.Upload(error, &isCanceled), Result::Completed);
	QVERIFY2(error.isEmpty(), qPrintable(error));
	QCOMPARE(fixture.provider.GetBeginRequests().size(), 1);
	QVERIFY(fixture.server.resource->GetContent("upload-1") == fixture.content);
}


// A file that cannot be read opens no upload, and keeps the upload of the descriptor
void CFileUploaderTest::UnreadableFileFailsTest()
{
	CUploadFixture fixture;
	fixture.filePath = fixture.directory.filePath(QStringLiteral("missing.bin"));
	fixture.upload.uploadId = QByteArrayLiteral("upload-of-a-call-before");

	QString error;
	QCOMPARE(fixture.Upload(error), Result::Failed);
	QVERIFY(error.contains(QStringLiteral("cannot be read")));
	QCOMPARE(fixture.upload.uploadId, QByteArrayLiteral("upload-of-a-call-before"));
	QVERIFY(fixture.provider.GetBeginRequests().isEmpty());
}


I_ADD_TEST(CFileUploaderTest);
