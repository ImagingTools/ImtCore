// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "CFileSystemUploadControllerTest.h"


#include <QtCore/QJsonArray>
#include <QtCore/QJsonObject>
#include <QtCore/QTimeZone>
#include <itest/CStandardTestExecutor.h>
#include <imtservergql/CFileUploadSdlTools.h>


namespace
{


namespace isdl = sdl::V1_0::imtbase;
using Status = imtfile::IFileUploadProvider::Status;
using UploadState = imtfile::IFileUploadProvider::UploadState;


imtgql::CGqlRequest MakeCreateFolderRequest(const QString& path)
{
	imtgql::CGqlRequest request;
	isdl::CreateFileSystemFolderRequestArguments arguments;
	arguments.input.emplace();
	arguments.input->path = path;
	[[maybe_unused]] auto unused = isdl::CCreateFileSystemFolderGqlRequest::SetupGqlRequest(request, arguments);

	return request;
}


imtgql::CGqlRequest MakeBeginUploadRequest(const isdl::CBeginFileUploadInput& input)
{
	imtgql::CGqlRequest request;
	isdl::BeginFileUploadRequestArguments arguments;
	arguments.input = input;
	[[maybe_unused]] auto unused = isdl::CBeginFileUploadGqlRequest::SetupGqlRequest(request, arguments);

	return request;
}


isdl::CBeginFileUploadInput MakeBeginUploadInput()
{
	isdl::CBeginFileUploadInput input;
	input.path = QStringLiteral("/Releases/1.0/setup.exe");
	input.size = Q_INT64_C(5) * 1024 * 1024 * 1024;

	return input;
}


template <class TypedRequest, class Arguments>
imtgql::CGqlRequest MakeUploadIdRequest(const QByteArray& uploadId)
{
	imtgql::CGqlRequest request;
	Arguments arguments;
	arguments.input.emplace();
	arguments.input->uploadId = uploadId;
	[[maybe_unused]] auto unused = TypedRequest::SetupGqlRequest(request, arguments);

	return request;
}


imtfile::IFileUploadProvider::UploadDescriptor MakeDescriptor()
{
	imtfile::IFileUploadProvider::UploadDescriptor retVal;
	retVal.uploadId = QByteArrayLiteral("c90e8ac8-48de-4977-aa4d-ed1088f1c48f");
	retVal.versionNumber = 3;
	retVal.target.ticket = QByteArrayLiteral("ticket-1");
	retVal.target.url = QStringLiteral("http://storage-1:7391/storage/v1/uploads/c90e8ac8");
	retVal.target.alternativeUrls = {QStringLiteral("http://storage-1.local:7391/storage/v1/uploads/c90e8ac8")};
	retVal.target.ticketExpiresAt = QDateTime(QDate(2026, 12, 9), QTime(13, 0, 0), QTimeZone::fromSecondsAheadOfUtc(3600));
	retVal.chunkSize = Q_INT64_C(8) * 1024 * 1024;
	retVal.maxChunkSize = Q_INT64_C(16) * 1024 * 1024;
	retVal.expiresAt = QDateTime(QDate(2026, 12, 10), QTime(12, 0, 0), QTimeZone::UTC);

	return retVal;
}


} // namespace


void CFileSystemUploadControllerTest::FolderWithoutCreatorIsRefusedTest()
{
	CTestableFileSystemUploadController controller;

	const imtgql::CGqlRequest request = MakeCreateFolderRequest(QStringLiteral("/Releases/1.1"));
	isdl::CCreateFileSystemFolderGqlRequest typedRequest(request, true);
	QString error;
	const auto payload = controller.OnCreateFileSystemFolder(typedRequest, request, error);

	QCOMPARE(error, QStringLiteral("Creating folders is not supported"));
	QVERIFY(!payload.path.has_value());
}


void CFileSystemUploadControllerTest::FolderPathIsGivenBackTest()
{
	CMockFolderCreator creator;
	creator.nextFolderPath = QStringLiteral("/Releases/1.1");

	CTestableFileSystemUploadController controller;
	controller.SetFolderCreator(&creator);

	const imtgql::CGqlRequest request = MakeCreateFolderRequest(QStringLiteral("/Releases/1.1/"));
	isdl::CCreateFileSystemFolderGqlRequest typedRequest(request, true);
	QString error;
	const auto payload = controller.OnCreateFileSystemFolder(typedRequest, request, error);

	QVERIFY2(error.isEmpty(), qPrintable(error));
	QCOMPARE(creator.lastPath, QStringLiteral("/Releases/1.1/"));
	QVERIFY(payload.path.has_value());
	QCOMPARE(*payload.path, QStringLiteral("/Releases/1.1"));
}


void CFileSystemUploadControllerTest::FolderErrorIsPropagatedTest()
{
	CMockFolderCreator creator;
	creator.failNext = true;
	creator.failMessage = QStringLiteral("NameConflict: the name '1.1' is taken in the folder");

	CTestableFileSystemUploadController controller;
	controller.SetFolderCreator(&creator);

	const imtgql::CGqlRequest request = MakeCreateFolderRequest(QStringLiteral("/Releases/1.1"));
	isdl::CCreateFileSystemFolderGqlRequest typedRequest(request, true);
	QString error;
	const auto payload = controller.OnCreateFileSystemFolder(typedRequest, request, error);

	QCOMPARE(error, creator.failMessage);
	QVERIFY(!payload.path.has_value());
}


// A failure must not pass for a success: the generated handler tells them apart by the message only
void CFileSystemUploadControllerTest::FolderFailureWithoutMessageIsAnErrorTest()
{
	CMockFolderCreator creator;
	creator.failNext = true;
	creator.failMessage.clear();

	CTestableFileSystemUploadController controller;
	controller.SetFolderCreator(&creator);

	QString error;
	const QJsonObject response = controller.CreateResponse(MakeCreateFolderRequest(QStringLiteral("/Releases/1.1")), error);

	QVERIFY(response.isEmpty());
	QVERIFY(!error.isEmpty());
}


void CFileSystemUploadControllerTest::UploadsWithoutProviderAreRefusedTest()
{
	CTestableFileSystemUploadController controller;
	const QString expectedError = QStringLiteral("Uploads are not supported");

	{
		const imtgql::CGqlRequest request = MakeBeginUploadRequest(MakeBeginUploadInput());
		isdl::CBeginFileUploadGqlRequest typedRequest(request, true);
		QString error;
		const auto payload = controller.OnBeginFileUpload(typedRequest, request, error);
		QCOMPARE(error, expectedError);
		QVERIFY(!payload.status.has_value());
	}

	{
		const imtgql::CGqlRequest request = MakeUploadIdRequest<isdl::CRenewFileUploadTicketGqlRequest, isdl::RenewFileUploadTicketRequestArguments>("upload-1");
		isdl::CRenewFileUploadTicketGqlRequest typedRequest(request, true);
		QString error;
		controller.OnRenewFileUploadTicket(typedRequest, request, error);
		QCOMPARE(error, expectedError);
	}

	{
		const imtgql::CGqlRequest request = MakeUploadIdRequest<isdl::CCancelFileUploadGqlRequest, isdl::CancelFileUploadRequestArguments>("upload-1");
		isdl::CCancelFileUploadGqlRequest typedRequest(request, true);
		QString error;
		controller.OnCancelFileUpload(typedRequest, request, error);
		QCOMPARE(error, expectedError);
	}

	{
		const imtgql::CGqlRequest request = MakeUploadIdRequest<isdl::CGetFileUploadStatusGqlRequest, isdl::GetFileUploadStatusRequestArguments>("upload-1");
		isdl::CGetFileUploadStatusGqlRequest typedRequest(request, true);
		QString error;
		controller.OnGetFileUploadStatus(typedRequest, request, error);
		QCOMPARE(error, expectedError);
	}
}


void CFileSystemUploadControllerTest::BeginUploadPassesTheRequestTest()
{
	CMockUploadProvider provider;
	provider.nextUpload = MakeDescriptor();

	CTestableFileSystemUploadController controller;
	controller.SetUploadProvider(&provider);

	isdl::CBeginFileUploadInput input = MakeBeginUploadInput();
	input.newVersion = true;
	input.sha256 = QStringLiteral("b41acfbdc9b82ea59af0960a6d07c5781e8db09d2e53e848f7a58613a6d69a50");
	input.mimeType = QStringLiteral("application/zip");
	input.description = QStringLiteral("The setup");
	input.versionComment = QStringLiteral("Build 42");
	input.allowSameContent = true;
	input.idempotencyKey = QByteArrayLiteral("3f2c8d0e-6a1b-4c5d-9e8f-7a6b5c4d3e2f");

	const imtgql::CGqlRequest request = MakeBeginUploadRequest(input);
	isdl::CBeginFileUploadGqlRequest typedRequest(request, true);
	QString error;
	controller.OnBeginFileUpload(typedRequest, request, error);

	QVERIFY2(error.isEmpty(), qPrintable(error));
	QCOMPARE(provider.lastRequest.path, QStringLiteral("/Releases/1.0/setup.exe"));
	QCOMPARE(provider.lastRequest.size, Q_INT64_C(5) * 1024 * 1024 * 1024);
	QVERIFY(provider.lastRequest.isNewVersion);
	QCOMPARE(provider.lastRequest.sha256, *input.sha256);
	QCOMPARE(provider.lastRequest.mimeType, QStringLiteral("application/zip"));
	QCOMPARE(provider.lastRequest.description, QStringLiteral("The setup"));
	QCOMPARE(provider.lastRequest.versionComment, QStringLiteral("Build 42"));
	QVERIFY(provider.lastRequest.isSameContentAllowed);
	QCOMPARE(provider.lastRequest.idempotencyKey, *input.idempotencyKey);
}


void CFileSystemUploadControllerTest::BeginUploadMapsTheDescriptorTest()
{
	CMockUploadProvider provider;
	provider.nextUpload = MakeDescriptor();

	CTestableFileSystemUploadController controller;
	controller.SetUploadProvider(&provider);

	const imtgql::CGqlRequest request = MakeBeginUploadRequest(MakeBeginUploadInput());
	isdl::CBeginFileUploadGqlRequest typedRequest(request, true);
	QString error;
	const auto payload = controller.OnBeginFileUpload(typedRequest, request, error);

	QVERIFY2(error.isEmpty(), qPrintable(error));
	QCOMPARE(*payload.status, isdl::FileUploadRequestStatus::Ok);
	QVERIFY(!payload.message.has_value());
	QVERIFY(payload.upload.has_value());

	const isdl::CFileUploadDescriptor& descriptor = *payload.upload;
	QCOMPARE(*descriptor.uploadId, QByteArrayLiteral("c90e8ac8-48de-4977-aa4d-ed1088f1c48f"));
	QCOMPARE(*descriptor.versionNumber, 3);
	QCOMPARE(*descriptor.ticket, QStringLiteral("ticket-1"));
	QCOMPARE(*descriptor.url, QStringLiteral("http://storage-1:7391/storage/v1/uploads/c90e8ac8"));
	QVERIFY(descriptor.alternativeUrls.has_value());
	QCOMPARE(descriptor.alternativeUrls->ToList(), QStringList{QStringLiteral("http://storage-1.local:7391/storage/v1/uploads/c90e8ac8")});
	QCOMPARE(*descriptor.chunkSize, Q_INT64_C(8) * 1024 * 1024);
	QCOMPARE(*descriptor.maxChunkSize, Q_INT64_C(16) * 1024 * 1024);
	QCOMPARE(*descriptor.expiresAt, QStringLiteral("2026-12-10T12:00:00Z"));
	// In UTC, whatever the time zone of the provider
	QCOMPARE(*descriptor.ticketExpiresAt, QStringLiteral("2026-12-09T12:00:00Z"));
}


// The fields that the provider does not know are not sent
void CFileSystemUploadControllerTest::BeginUploadOmitsUnknownFieldsTest()
{
	CMockUploadProvider provider;
	provider.nextUpload.uploadId = QByteArrayLiteral("upload-1");
	provider.nextUpload.target.ticket = QByteArrayLiteral("ticket-1");
	provider.nextUpload.target.url = QStringLiteral("http://storage-1/uploads/upload-1");
	provider.nextUpload.chunkSize = 1024;
	provider.nextUpload.maxChunkSize = 1024;

	CTestableFileSystemUploadController controller;
	controller.SetUploadProvider(&provider);

	const imtgql::CGqlRequest request = MakeBeginUploadRequest(MakeBeginUploadInput());
	isdl::CBeginFileUploadGqlRequest typedRequest(request, true);
	QString error;
	const auto payload = controller.OnBeginFileUpload(typedRequest, request, error);

	QVERIFY2(error.isEmpty(), qPrintable(error));
	QVERIFY(payload.upload.has_value());
	QVERIFY(!payload.upload->versionNumber.has_value());
	QVERIFY(!payload.upload->alternativeUrls.has_value());
	QVERIFY(!payload.upload->expiresAt.has_value());
	QVERIFY(!payload.upload->ticketExpiresAt.has_value());
}


// A refusal of the provider is the status of the payload with its message, not an error of GraphQL
void CFileSystemUploadControllerTest::RefusalIsTheStatusOfThePayloadTest()
{
	CMockUploadProvider provider;
	provider.nextStatus = Status::NameConflict;
	provider.nextMessage = QStringLiteral("NameConflict: the name 'setup.exe' is taken in the folder");

	CTestableFileSystemUploadController controller;
	controller.SetUploadProvider(&provider);

	const imtgql::CGqlRequest request = MakeBeginUploadRequest(MakeBeginUploadInput());
	isdl::CBeginFileUploadGqlRequest typedRequest(request, true);
	QString error;
	const auto payload = controller.OnBeginFileUpload(typedRequest, request, error);

	QVERIFY2(error.isEmpty(), qPrintable(error));
	QCOMPARE(*payload.status, isdl::FileUploadRequestStatus::NameConflict);
	QCOMPARE(*payload.message, provider.nextMessage);
	QVERIFY(!payload.upload.has_value());
}


void CFileSystemUploadControllerTest::RenewedTicketIsMappedTest()
{
	CMockUploadProvider provider;
	provider.nextTarget = MakeDescriptor().target;

	CTestableFileSystemUploadController controller;
	controller.SetUploadProvider(&provider);

	const imtgql::CGqlRequest request = MakeUploadIdRequest<isdl::CRenewFileUploadTicketGqlRequest, isdl::RenewFileUploadTicketRequestArguments>("upload-1");
	isdl::CRenewFileUploadTicketGqlRequest typedRequest(request, true);
	QString error;
	const auto payload = controller.OnRenewFileUploadTicket(typedRequest, request, error);

	QVERIFY2(error.isEmpty(), qPrintable(error));
	QCOMPARE(provider.lastUploadId, QByteArrayLiteral("upload-1"));
	QCOMPARE(*payload.status, isdl::FileUploadRequestStatus::Ok);
	QCOMPARE(*payload.ticket, QStringLiteral("ticket-1"));
	QCOMPARE(*payload.url, QStringLiteral("http://storage-1:7391/storage/v1/uploads/c90e8ac8"));
	QCOMPARE(payload.alternativeUrls->ToList(), QStringList{QStringLiteral("http://storage-1.local:7391/storage/v1/uploads/c90e8ac8")});
	QCOMPARE(*payload.ticketExpiresAt, QStringLiteral("2026-12-09T12:00:00Z"));
}


void CFileSystemUploadControllerTest::CancelGivesTheStatusTest()
{
	CMockUploadProvider provider;
	provider.nextStatus = Status::InvalidRequest;
	provider.nextMessage = QStringLiteral("The upload is committed");

	CTestableFileSystemUploadController controller;
	controller.SetUploadProvider(&provider);

	const imtgql::CGqlRequest request = MakeUploadIdRequest<isdl::CCancelFileUploadGqlRequest, isdl::CancelFileUploadRequestArguments>("upload-1");
	isdl::CCancelFileUploadGqlRequest typedRequest(request, true);
	QString error;
	const auto payload = controller.OnCancelFileUpload(typedRequest, request, error);

	QVERIFY2(error.isEmpty(), qPrintable(error));
	QCOMPARE(provider.lastUploadId, QByteArrayLiteral("upload-1"));
	QCOMPARE(*payload.status, isdl::FileUploadRequestStatus::InvalidRequest);
	QCOMPARE(*payload.message, QStringLiteral("The upload is committed"));
}


void CFileSystemUploadControllerTest::UploadStatusIsMappedTest()
{
	CMockUploadProvider provider;
	provider.nextUploadStatus.state = UploadState::Committing;
	provider.nextUploadStatus.expiresAt = QDateTime(QDate(2026, 12, 10), QTime(12, 0, 0), QTimeZone::UTC);

	CTestableFileSystemUploadController controller;
	controller.SetUploadProvider(&provider);

	const imtgql::CGqlRequest request = MakeUploadIdRequest<isdl::CGetFileUploadStatusGqlRequest, isdl::GetFileUploadStatusRequestArguments>("upload-1");
	isdl::CGetFileUploadStatusGqlRequest typedRequest(request, true);
	QString error;
	const auto payload = controller.OnGetFileUploadStatus(typedRequest, request, error);

	QVERIFY2(error.isEmpty(), qPrintable(error));
	QCOMPARE(*payload.status, isdl::FileUploadRequestStatus::Ok);
	QCOMPARE(*payload.uploadId, QByteArrayLiteral("upload-1"));
	QCOMPARE(*payload.uploadState, isdl::FileUploadState::Committing);
	QCOMPARE(*payload.expiresAt, QStringLiteral("2026-12-10T12:00:00Z"));
}


// The payload names the upload also when the state is refused; the state itself is not sent then
void CFileSystemUploadControllerTest::RefusedUploadStatusEchoesTheUploadTest()
{
	CMockUploadProvider provider;
	provider.nextStatus = Status::NotFound;
	provider.nextMessage = QStringLiteral("The upload is not found");

	CTestableFileSystemUploadController controller;
	controller.SetUploadProvider(&provider);

	const imtgql::CGqlRequest request = MakeUploadIdRequest<isdl::CGetFileUploadStatusGqlRequest, isdl::GetFileUploadStatusRequestArguments>("upload-1");
	isdl::CGetFileUploadStatusGqlRequest typedRequest(request, true);
	QString error;
	const auto payload = controller.OnGetFileUploadStatus(typedRequest, request, error);

	QVERIFY2(error.isEmpty(), qPrintable(error));
	QCOMPARE(*payload.status, isdl::FileUploadRequestStatus::NotFound);
	QCOMPARE(*payload.uploadId, QByteArrayLiteral("upload-1"));
	QVERIFY(!payload.uploadState.has_value());
	QVERIFY(!payload.expiresAt.has_value());
}


// The generated handler writes the payload: the required fields of the schema are all there
void CFileSystemUploadControllerTest::DescriptorIsWrittenAsJsonTest()
{
	CMockUploadProvider provider;
	provider.nextUpload = MakeDescriptor();

	CTestableFileSystemUploadController controller;
	controller.SetUploadProvider(&provider);

	QString error;
	const QJsonObject response = controller.CreateResponse(MakeBeginUploadRequest(MakeBeginUploadInput()), error);

	QVERIFY2(error.isEmpty(), qPrintable(error));
	const QJsonObject payload = response.value(QStringLiteral("data")).toObject();
	QCOMPARE(payload.value(QStringLiteral("status")).toString(), QStringLiteral("Ok"));

	const QJsonObject upload = payload.value(QStringLiteral("upload")).toObject();
	QCOMPARE(upload.value(QStringLiteral("uploadId")).toString(), QStringLiteral("c90e8ac8-48de-4977-aa4d-ed1088f1c48f"));
	QCOMPARE(upload.value(QStringLiteral("ticket")).toString(), QStringLiteral("ticket-1"));
	QCOMPARE(upload.value(QStringLiteral("url")).toString(), QStringLiteral("http://storage-1:7391/storage/v1/uploads/c90e8ac8"));
	QCOMPARE(upload.value(QStringLiteral("alternativeUrls")).toArray().size(), 1);
	QCOMPARE(upload.value(QStringLiteral("chunkSize")).toInteger(), Q_INT64_C(8) * 1024 * 1024);
	QCOMPARE(upload.value(QStringLiteral("maxChunkSize")).toInteger(), Q_INT64_C(16) * 1024 * 1024);
}


// Every status of the provider reaches the schema and comes back as it was
void CFileSystemUploadControllerTest::StatusesSurviveTheConversionTest()
{
	const QList<Status> statuses = {
				Status::Ok,
				Status::InvalidRequest,
				Status::NotFound,
				Status::AccessDenied,
				Status::NameConflict,
				Status::FileTooLarge,
				Status::QuotaExceeded,
				Status::SameContent,
				Status::NoStorageAvailable,
				Status::UploadExpired,
				Status::InternalError};

	QSet<int> sdlStatuses;
	for (const Status status : statuses){
		const isdl::FileUploadRequestStatus sdlStatus = imtservergql::CFileUploadSdlTools::ToSdlStatus(status);
		sdlStatuses.insert(static_cast<int>(sdlStatus));
		QCOMPARE(imtservergql::CFileUploadSdlTools::FromSdlStatus(sdlStatus), status);
	}

	QCOMPARE(sdlStatuses.size(), statuses.size());
}


void CFileSystemUploadControllerTest::StatesSurviveTheConversionTest()
{
	const QList<UploadState> states = {
				UploadState::Reserved,
				UploadState::Receiving,
				UploadState::Committing,
				UploadState::Committed,
				UploadState::Cancelled,
				UploadState::Expired,
				UploadState::Failed};

	QSet<int> sdlStates;
	for (const UploadState state : states){
		const isdl::FileUploadState sdlState = imtservergql::CFileUploadSdlTools::ToSdlState(state);
		sdlStates.insert(static_cast<int>(sdlState));
		QCOMPARE(imtservergql::CFileUploadSdlTools::FromSdlState(sdlState), state);
	}

	QCOMPARE(sdlStates.size(), states.size());
}


I_ADD_TEST(CFileSystemUploadControllerTest);
