// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "CRemoteFileSystemStructureProviderTest.h"


#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QTimeZone>
#include <icomp/TSimComponentWrap.h>
#include <itest/CStandardTestExecutor.h>
#include <imtclientgql/CRemoteFileSystemStructureProviderComp.h>
#include <imtclientgql/IRemoteSession.h>
#include <imtgql/CGqlContext.h>
#include <imtgql/CGqlRequest.h>
#include <imtgql/CGqlRequestContextManager.h>
#include <imtgql/CGqlResponse.h>

#include "CFileSystemControllerTest.h"
#include "CFileSystemUploadControllerTest.h"


namespace
{


// Sends each request as query text to the first handler in this process that supports it and wraps the answer like the HTTP
// GraphQL servlet. The tokens of deniedTokens are refused like a server refuses them (HTTP 401); with networkError nothing is answered.
class CLoopbackGqlClientComp: public icomp::CComponentBase, virtual public imtclientgql::IGqlClient
{
public:
	typedef icomp::CComponentBase BaseClass;
	I_BEGIN_COMPONENT(CLoopbackGqlClientComp)
		I_REGISTER_INTERFACE(imtclientgql::IGqlClient);
	I_END_COMPONENT

	QList<const imtgql::IGqlRequestHandler*> handlers;
	QByteArrayList deniedTokens;
	QString networkError;
	mutable QByteArray lastQuery;
	// The types of the operations as the server reads them from the query text
	mutable QList<imtgql::IGqlRequest::RequestType> receivedRequestTypes;
	mutable QByteArrayList sentTokens;
	mutable QByteArrayList sentProductIds;

	GqlResult SendRequest(GqlRequestPtr requestPtr, imtbase::IUrlParam* /*urlParamPtr*/) const override
	{
		const imtgql::IGqlContext* contextPtr = requestPtr->GetRequestContext();
		const QByteArray token = contextPtr != nullptr ? contextPtr->GetToken() : QByteArray();
		sentTokens.append(token);
		sentProductIds.append(contextPtr != nullptr ? contextPtr->GetProductId() : QByteArray());
		if (!networkError.isEmpty()){
			return GqlResult{{}, EC_NETWORK, networkError};
		}
		if (deniedTokens.contains(token)){
			GqlResult refusal{{}, EC_ACCESS_DENIED, QStringLiteral("Unauthorized")};
			refusal.httpStatus = 401;

			return refusal;
		}

		lastQuery = requestPtr->GetQuery();

		imtgql::CGqlRequest serverRequest;
		qsizetype errorPosition = -1;
		if (!serverRequest.ParseQuery(lastQuery, errorPosition)){
			return GqlResult{{}, EC_INVALID_REQUEST, QStringLiteral("The query cannot be parsed")};
		}
		receivedRequestTypes.append(serverRequest.GetRequestType());

		const QString commandId = QString::fromUtf8(serverRequest.GetCommandId());
		QString errorMessage = QStringLiteral("The command '%1' is not supported").arg(commandId);
		QJsonObject handlerResponse;
		for (const imtgql::IGqlRequestHandler* handlerPtr : handlers){
			if (handlerPtr->IsRequestSupported(serverRequest)){
				errorMessage.clear();
				handlerResponse = handlerPtr->CreateResponse(serverRequest, errorMessage);

				break;
			}
		}
		QJsonObject root;
		if (handlerResponse.isEmpty()){
			const QJsonObject errorObject{{QStringLiteral("message"), errorMessage}, {QStringLiteral("path"), QJsonArray{commandId}}};
			root.insert(QStringLiteral("errors"), QJsonArray{errorObject});
		}
		else{
			root.insert(QStringLiteral("data"), QJsonObject{{commandId, handlerResponse.value(QStringLiteral("data"))}});
		}

		auto* responsePtr = new imtgql::CGqlResponse(requestPtr);
		responsePtr->SetResponseData(QJsonDocument(root).toJson(QJsonDocument::Compact));
		GqlResponsePtr retVal;
		retVal.SetPtr(responsePtr);

		return GqlResult{retVal, EC_NONE, {}};
	}

	bool SendRequestNoWait(GqlRequestPtr /*requestPtr*/, imtbase::IUrlParam* /*urlParamPtr*/) const override
	{
		return false;
	}
};


// Gives out a context with the next token of the script, or the sign-in error; records the refused tokens
class CScriptedSessionComp: public icomp::CComponentBase, virtual public imtclientgql::IRemoteSession
{
public:
	typedef icomp::CComponentBase BaseClass;
	I_BEGIN_COMPONENT(CScriptedSessionComp)
		I_REGISTER_INTERFACE(imtclientgql::IRemoteSession);
	I_END_COMPONENT

	QByteArrayList tokens;
	QString signInError;
	QByteArrayList rejectedTokens;

	imtgql::IGqlContextSharedPtr CreateRequestContext(QString& error) override
	{
		if (!signInError.isEmpty()){
			error = signInError;

			return imtgql::IGqlContextSharedPtr();
		}

		imtgql::IGqlContextUniquePtr contextPtr(new imtgql::CGqlContext);
		contextPtr->SetToken(tokens.isEmpty() ? QByteArray() : tokens.takeFirst());
		contextPtr->SetProductId(QByteArrayLiteral("RemoteProduct"));

		return imtgql::IGqlContextSharedPtr::CreateFromUnique(std::move(contextPtr));
	}

	void OnTokenRejected(const QByteArray& token) override
	{
		rejectedTokens.append(token);
	}
};


// The remote provider, connected through the loopback client to the file system controllers with fake providers
struct CLoopbackFixture
{
	CMockFileSystemProvider provider;
	CMockDownloadLinkProvider linkProvider;
	CTestableFileSystemController controller;
	CMockFolderCreator folderCreator;
	CMockUploadProvider uploadProvider;
	CTestableFileSystemUploadController uploadController;
	icomp::TSimSharedComponentPtr<CLoopbackGqlClientComp> client;
	icomp::TSimSharedComponentPtr<CScriptedSessionComp> session;
	icomp::TSimSharedComponentPtr<imtclientgql::CRemoteFileSystemStructureProviderComp> remoteProvider;

	explicit CLoopbackFixture(bool withSession = false)
	{
		controller.SetProvider(&provider);
		controller.SetDownloadLinkProvider(&linkProvider);
		uploadController.SetFolderCreator(&folderCreator);
		uploadController.SetUploadProvider(&uploadProvider);
		client->handlers = {&controller, &uploadController};
		client->InitComponent();
		session->InitComponent();
		remoteProvider->SetRef("ApiClient", client);
		if (withSession){
			remoteProvider->SetRef("Session", session);
		}
		remoteProvider->InitComponent();
	}

	bool ListRoot(QString& error)
	{
		imtfile::IFileSystemStructureProvider::FileSystemQuery query;
		imtfile::IFileSystemStructureProvider::FileSystemListing listing;

		return remoteProvider->GetEntries(query, listing, error);
	}
};


imtfile::IFileSystemStructureProvider::FileSystemEntry MakeFolderEntry(const QString& path, const QString& name)
{
	imtfile::IFileSystemStructureProvider::FileSystemEntry entry;
	entry.name = name;
	entry.path = path;
	entry.type = imtfile::IFileSystemStructureProvider::FileSystemEntry::Type::Dir;

	return entry;
}


} // namespace


// Byte counts above 4 GiB reach the caller of the remote provider exactly
void CRemoteFileSystemStructureProviderTest::LargeSizesSurviveTheWireTest()
{
	const qint64 fileSize = Q_INT64_C(5) * 1024 * 1024 * 1024;
	const qint64 totalBytes = Q_INT64_C(4) * 1024 * 1024 * 1024 * 1024;
	const qint64 freeBytes = Q_INT64_C(3) * 1024 * 1024 * 1024 * 1024;

	CLoopbackFixture fixture;
	fixture.provider.nextListing.resolvedPath = QStringLiteral("/root");
	fixture.provider.nextListing.totalCount = 2;

	imtfile::IFileSystemStructureProvider::FileSystemEntry file;
	file.name = QStringLiteral("image.iso");
	file.path = QStringLiteral("/root/image.iso");
	file.type = imtfile::IFileSystemStructureProvider::FileSystemEntry::Type::File;
	file.size = fileSize;
	fixture.provider.nextListing.entries.append(file);

	imtfile::IFileSystemStructureProvider::FileSystemEntry drive;
	drive.name = QStringLiteral("Data (D:)");
	drive.path = QStringLiteral("D:/");
	drive.type = imtfile::IFileSystemStructureProvider::FileSystemEntry::Type::Drive;
	drive.totalBytes = totalBytes;
	drive.freeBytes = freeBytes;
	fixture.provider.nextListing.entries.append(drive);

	imtfile::IFileSystemStructureProvider::FileSystemQuery query;
	query.path = QStringLiteral("/root");
	imtfile::IFileSystemStructureProvider::FileSystemListing listing;
	QString error;
	QVERIFY2(fixture.remoteProvider->GetEntries(query, listing, error), qPrintable(error));

	QCOMPARE(listing.resolvedPath, QStringLiteral("/root"));
	QCOMPARE(listing.entries.size(), 2);
	QCOMPARE(listing.entries[0].type, imtfile::IFileSystemStructureProvider::FileSystemEntry::Type::File);
	QCOMPARE(listing.entries[0].size, fileSize);
	QCOMPARE(listing.entries[1].type, imtfile::IFileSystemStructureProvider::FileSystemEntry::Type::Drive);
	QCOMPARE(listing.entries[1].totalBytes, totalBytes);
	QCOMPARE(listing.entries[1].freeBytes, freeBytes);
}


// The moment of the last change reaches the caller exactly, whatever the time zones of the two sides
void CRemoteFileSystemStructureProviderTest::LastModifiedSurvivesTheWireTest()
{
	const QDateTime lastModified(QDate(2026, 11, 26), QTime(13, 15, 30), QTimeZone::fromSecondsAheadOfUtc(3 * 3600));

	CLoopbackFixture fixture;
	fixture.provider.nextListing.resolvedPath = QStringLiteral("/root");
	fixture.provider.nextListing.totalCount = 1;
	imtfile::IFileSystemStructureProvider::FileSystemEntry file;
	file.name = QStringLiteral("setup.exe");
	file.path = QStringLiteral("/root/setup.exe");
	file.lastModified = lastModified;
	fixture.provider.nextListing.entries.append(file);

	imtfile::IFileSystemStructureProvider::FileSystemQuery query;
	query.path = QStringLiteral("/root");
	imtfile::IFileSystemStructureProvider::FileSystemListing listing;
	QString error;
	QVERIFY2(fixture.remoteProvider->GetEntries(query, listing, error), qPrintable(error));

	QCOMPARE(listing.entries.size(), 1);
	QCOMPARE(listing.entries[0].lastModified, lastModified);
	QCOMPARE(listing.entries[0].lastModified.toUTC().time(), QTime(10, 15, 30));
}


void CRemoteFileSystemStructureProviderTest::ServerErrorReachesTheCallerTest()
{
	CLoopbackFixture fixture;
	fixture.provider.failNext = true;
	fixture.provider.failMessage = QStringLiteral("access denied by provider");

	imtfile::IFileSystemStructureProvider::FileSystemQuery query;
	query.path = QStringLiteral("/root");
	imtfile::IFileSystemStructureProvider::FileSystemListing listing;
	QString error;
	QVERIFY(!fixture.remoteProvider->GetEntries(query, listing, error));
	QCOMPARE(error, QStringLiteral("access denied by provider"));
}


// The server sees every field of the listing among the requested ones
void CRemoteFileSystemStructureProviderTest::RequestsEveryFieldOfTheListingTest()
{
	CLoopbackFixture fixture;

	imtfile::IFileSystemStructureProvider::FileSystemQuery query;
	imtfile::IFileSystemStructureProvider::FileSystemListing listing;
	QString error;
	QVERIFY2(fixture.remoteProvider->GetEntries(query, listing, error), qPrintable(error));

	imtgql::CGqlRequest receivedRequest;
	qsizetype errorPosition = -1;
	QVERIFY(receivedRequest.ParseQuery(fixture.client->lastQuery, errorPosition));
	const sdl::V1_0::imtbase::CGetFileSystemEntriesGqlRequest typedRequest(receivedRequest, false);
	QVERIFY(typedRequest.IsValid());

	const sdl::V1_0::imtbase::GetFileSystemEntriesRequestInfo requestInfo = typedRequest.GetRequestInfo();
	QVERIFY(requestInfo.isPathRequested);
	QVERIFY(requestInfo.isParentPathRequested);
	QVERIFY(requestInfo.isEntriesRequested);
	QVERIFY(requestInfo.isTotalCountRequested);
	QVERIFY(requestInfo.isHasMoreRequested);
	QVERIFY(requestInfo.entries.isNameRequested);
	QVERIFY(requestInfo.entries.isPathRequested);
	QVERIFY(requestInfo.entries.isEntryTypeRequested);
	QVERIFY(requestInfo.entries.isSizeRequested);
	QVERIFY(requestInfo.entries.isLastModifiedRequested);
	QVERIFY(requestInfo.entries.isTotalBytesRequested);
	QVERIFY(requestInfo.entries.isFreeBytesRequested);
}


// Every field of a link reaches the caller of the remote provider unchanged
void CRemoteFileSystemStructureProviderTest::DownloadLinkSurvivesTheWireTest()
{
	CLoopbackFixture fixture;
	imtfile::IFileDownloadLinkProvider::DownloadLink& sentLink = fixture.linkProvider.nextLink;
	sentLink.url = QStringLiteral("http://storage-1:7390/blobs/1?t=ticket");
	sentLink.alternativeUrls = QStringList{QStringLiteral("http://storage-1:7391/blobs/1?t=ticket"), QStringLiteral("http://10.0.0.5:7390/blobs/1?t=ticket")};
	sentLink.expiresAt = QDateTime(QDate(2026, 11, 26), QTime(10, 15), QTimeZone::utc());
	sentLink.size = Q_INT64_C(5) * 1024 * 1024 * 1024;
	sentLink.sha256 = QStringLiteral("9f86d081884c7d659a2feaa0c55ad015a3bf4f1b2b0b822cd15d6c15b0f00a08");
	sentLink.etag = QStringLiteral("\"sha256-9f86d081\"");

	imtfile::IFileDownloadLinkProvider::DownloadLink link;
	QString error;
	QVERIFY2(fixture.remoteProvider->GetDownloadLink(QStringLiteral("/root/setup.exe"), link, error), qPrintable(error));

	QCOMPARE(fixture.linkProvider.lastPath, QStringLiteral("/root/setup.exe"));
	QCOMPARE(link.url, sentLink.url);
	QCOMPARE(link.alternativeUrls, sentLink.alternativeUrls);
	QCOMPARE(link.expiresAt, sentLink.expiresAt);
	QCOMPARE(link.size, sentLink.size);
	QCOMPARE(link.sha256, sentLink.sha256);
	QCOMPARE(link.etag, sentLink.etag);
}


// A link with the URL only arrives without the other fields, and the absent list is no parse error
void CRemoteFileSystemStructureProviderTest::DownloadLinkWithUrlOnlySurvivesTheWireTest()
{
	CLoopbackFixture fixture;
	fixture.linkProvider.nextLink.url = QStringLiteral("http://storage-1:7390/blobs/1?t=ticket");

	imtfile::IFileDownloadLinkProvider::DownloadLink link;
	QString error;
	QVERIFY2(fixture.remoteProvider->GetDownloadLink(QStringLiteral("/root/setup.exe"), link, error), qPrintable(error));

	QCOMPARE(link.url, fixture.linkProvider.nextLink.url);
	QVERIFY(link.alternativeUrls.isEmpty());
	QVERIFY(!link.expiresAt.isValid());
	QCOMPARE(link.size, Q_INT64_C(-1));
	QVERIFY(link.sha256.isEmpty());
	QVERIFY(link.etag.isEmpty());
}


void CRemoteFileSystemStructureProviderTest::DownloadLinkErrorReachesTheCallerTest()
{
	CLoopbackFixture fixture;
	fixture.linkProvider.failNext = true;
	fixture.linkProvider.failMessage = QStringLiteral("file not found");

	imtfile::IFileDownloadLinkProvider::DownloadLink link;
	QString error;
	QVERIFY(!fixture.remoteProvider->GetDownloadLink(QStringLiteral("/root/missing.exe"), link, error));
	QCOMPARE(error, QStringLiteral("file not found"));
}


// The server sees every field of the link among the requested ones
void CRemoteFileSystemStructureProviderTest::RequestsEveryFieldOfTheLinkTest()
{
	CLoopbackFixture fixture;
	fixture.linkProvider.nextLink.url = QStringLiteral("http://storage-1:7390/blobs/1?t=ticket");

	imtfile::IFileDownloadLinkProvider::DownloadLink link;
	QString error;
	QVERIFY2(fixture.remoteProvider->GetDownloadLink(QStringLiteral("/root/setup.exe"), link, error), qPrintable(error));

	imtgql::CGqlRequest receivedRequest;
	qsizetype errorPosition = -1;
	QVERIFY(receivedRequest.ParseQuery(fixture.client->lastQuery, errorPosition));
	const sdl::V1_0::imtbase::CGetDownloadLinkGqlRequest typedRequest(receivedRequest, false);
	QVERIFY(typedRequest.IsValid());

	const sdl::V1_0::imtbase::GetDownloadLinkRequestInfo requestInfo = typedRequest.GetRequestInfo();
	QVERIFY(requestInfo.isLinkRequested);
	QVERIFY(requestInfo.link.isUrlRequested);
	QVERIFY(requestInfo.link.isAlternativeUrlsRequested);
	QVERIFY(requestInfo.link.isExpiresAtRequested);
	QVERIFY(requestInfo.link.isSizeRequested);
	QVERIFY(requestInfo.link.isSha256Requested);
	QVERIFY(requestInfo.link.isEtagRequested);
}


void CRemoteFileSystemStructureProviderTest::StatListsTheParentFolderTest_data()
{
	QTest::addColumn<QString>("path");
	QTest::addColumn<QString>("parentPath");

	QTest::newRow("folder") << QStringLiteral("/Releases/Windows/1.2") << QStringLiteral("/Releases/Windows");
	QTest::newRow("top folder") << QStringLiteral("/Releases") << QStringLiteral("/");
	QTest::newRow("file on a drive") << QStringLiteral("C:/Data/Setup.exe") << QStringLiteral("C:/Data");
	QTest::newRow("top folder of a drive") << QStringLiteral("C:/Data") << QStringLiteral("C:/");
	QTest::newRow("drive") << QStringLiteral("C:/") << QString();
	QTest::newRow("folder of a name with a colon") << QStringLiteral("/data/report:/2024") << QStringLiteral("/data/report:");
}


// The parent is found by '/' whatever the OS of this side, and the entry by its whole path
void CRemoteFileSystemStructureProviderTest::StatListsTheParentFolderTest()
{
	QFETCH(QString, path);
	QFETCH(QString, parentPath);

	CLoopbackFixture fixture;
	fixture.provider.nextListing.resolvedPath = parentPath;
	fixture.provider.nextListing.entries.append(MakeFolderEntry(path, QStringLiteral("Item")));

	imtfile::IFileSystemStructureProvider::FileSystemEntry entry;
	QString error;
	QVERIFY2(fixture.remoteProvider->Stat(path, entry, error), qPrintable(error));
	QCOMPARE(fixture.provider.lastPath, parentPath);
	QCOMPARE(entry.path, path);
}


void CRemoteFileSystemStructureProviderTest::StatOfTheRootListsTheRootTest_data()
{
	QTest::addColumn<QString>("path");

	QTest::newRow("empty") << QString();
	QTest::newRow("slash") << QStringLiteral("/");
}


// The root has no parent: it is a folder when it can be listed
void CRemoteFileSystemStructureProviderTest::StatOfTheRootListsTheRootTest()
{
	QFETCH(QString, path);

	CLoopbackFixture fixture;
	fixture.provider.nextListing.resolvedPath = QStringLiteral("/");

	imtfile::IFileSystemStructureProvider::FileSystemEntry entry;
	QString error;
	QVERIFY2(fixture.remoteProvider->Stat(path, entry, error), qPrintable(error));
	QCOMPARE(fixture.provider.lastPath, path);
	QCOMPARE(entry.path, QStringLiteral("/"));
	QCOMPARE(entry.type, imtfile::IFileSystemStructureProvider::FileSystemEntry::Type::Dir);
}


void CRemoteFileSystemStructureProviderTest::StatToleratesATrailingSeparatorTest_data()
{
	QTest::addColumn<QString>("path");
	QTest::addColumn<QString>("parentPath");
	QTest::addColumn<QString>("listedPath");

	QTest::newRow("folder") << QStringLiteral("/Releases/Windows/") << QStringLiteral("/Releases") << QStringLiteral("/Releases/Windows");
	QTest::newRow("folder of a drive") << QStringLiteral("C:/Data//") << QStringLiteral("C:/") << QStringLiteral("C:/Data");
	// Only a bare drive prefix keeps its separator: a name on Linux can end with ':'
	QTest::newRow("name with a colon") << QStringLiteral("/data/report:/") << QStringLiteral("/data") << QStringLiteral("/data/report:");
	QTest::newRow("name with a colon, no separator") << QStringLiteral("/data/report:") << QStringLiteral("/data") << QStringLiteral("/data/report:");
}


// A trailing '/' is cut: a name cannot contain it, and the listing gives no path with it
void CRemoteFileSystemStructureProviderTest::StatToleratesATrailingSeparatorTest()
{
	QFETCH(QString, path);
	QFETCH(QString, parentPath);
	QFETCH(QString, listedPath);

	CLoopbackFixture fixture;
	fixture.provider.nextListing.resolvedPath = parentPath;
	fixture.provider.nextListing.entries.append(MakeFolderEntry(listedPath, QStringLiteral("Item")));

	imtfile::IFileSystemStructureProvider::FileSystemEntry entry;
	QString error;
	QVERIFY2(fixture.remoteProvider->Stat(path, entry, error), qPrintable(error));
	QCOMPARE(fixture.provider.lastPath, parentPath);
	QCOMPARE(entry.path, listedPath);
}


// A backslash is not taken for a separator: on Linux it is a character of a name
void CRemoteFileSystemStructureProviderTest::StatDoesNotConvertBackslashesTest()
{
	CLoopbackFixture fixture;
	fixture.provider.nextListing.resolvedPath = QStringLiteral("C:/");
	fixture.provider.nextListing.entries.append(MakeFolderEntry(QStringLiteral("C:/Data"), QStringLiteral("Data")));

	imtfile::IFileSystemStructureProvider::FileSystemEntry entry;
	QString error;
	QVERIFY(!fixture.remoteProvider->Stat(QStringLiteral("C:\\Data"), entry, error));
	QVERIFY(!error.isEmpty());
}


// An entry is found by its whole path exactly: neither by its name alone nor in another letter case
void CRemoteFileSystemStructureProviderTest::StatMatchesTheWholePathTest()
{
	CLoopbackFixture fixture;
	fixture.provider.nextListing.resolvedPath = QStringLiteral("/Releases");
	fixture.provider.nextListing.entries.append(MakeFolderEntry(QStringLiteral("/Releases/windows"), QStringLiteral("windows")));
	fixture.provider.nextListing.entries.append(MakeFolderEntry(QStringLiteral("/Archive/Windows"), QStringLiteral("Windows")));

	imtfile::IFileSystemStructureProvider::FileSystemEntry entry;
	QString error;
	QVERIFY(!fixture.remoteProvider->Stat(QStringLiteral("/Releases/Windows"), entry, error));
	QVERIFY(!error.isEmpty());
}


// With a session the request carries its token and its product, not the context of the request being handled
void CRemoteFileSystemStructureProviderTest::SessionContextReplacesTheCallerContextTest()
{
	CLoopbackFixture fixture(true);
	fixture.session->tokens = QByteArrayList{QByteArrayLiteral("session-token")};

	imtgql::CGqlContext callerContext;
	callerContext.SetToken(QByteArrayLiteral("caller-token"));
	callerContext.SetProductId(QByteArrayLiteral("CallerProduct"));
	imtgql::CGqlRequestContextManager::SetContext(&callerContext);

	QString error;
	const bool isListed = fixture.ListRoot(error);
	imtgql::CGqlRequestContextManager::Clear();

	QVERIFY2(isListed, qPrintable(error));
	QCOMPARE(fixture.client->sentTokens, QByteArrayList{QByteArrayLiteral("session-token")});
	QCOMPARE(fixture.client->sentProductIds, QByteArrayList{QByteArrayLiteral("RemoteProduct")});
}


// Without a session the request goes on behalf of the caller, as before
void CRemoteFileSystemStructureProviderTest::WithoutSessionTheCallerContextGoesOnTest()
{
	CLoopbackFixture fixture;

	imtgql::CGqlContext callerContext;
	callerContext.SetToken(QByteArrayLiteral("caller-token"));
	imtgql::CGqlRequestContextManager::SetContext(&callerContext);

	QString error;
	const bool isListed = fixture.ListRoot(error);
	imtgql::CGqlRequestContextManager::Clear();

	QVERIFY2(isListed, qPrintable(error));
	QCOMPARE(fixture.client->sentTokens, QByteArrayList{QByteArrayLiteral("caller-token")});
}


// After a refused token the session gives a new one, and the request goes once more
void CRemoteFileSystemStructureProviderTest::RefusedTokenIsReplacedOnceTest()
{
	CLoopbackFixture fixture(true);
	fixture.session->tokens = QByteArrayList{QByteArrayLiteral("expired-token"), QByteArrayLiteral("new-token")};
	fixture.client->deniedTokens = QByteArrayList{QByteArrayLiteral("expired-token")};

	QString error;
	QVERIFY2(fixture.ListRoot(error), qPrintable(error));
	QCOMPARE(fixture.session->rejectedTokens, QByteArrayList{QByteArrayLiteral("expired-token")});
	QCOMPARE(fixture.client->sentTokens, (QByteArrayList{QByteArrayLiteral("expired-token"), QByteArrayLiteral("new-token")}));
}


// A server that refuses every token gets the request twice, not again and again
void CRemoteFileSystemStructureProviderTest::TokenRefusedAgainFailsTest()
{
	CLoopbackFixture fixture(true);
	fixture.session->tokens = QByteArrayList{QByteArrayLiteral("token-1"), QByteArrayLiteral("token-2"), QByteArrayLiteral("token-3")};
	fixture.client->deniedTokens = fixture.session->tokens;

	QString error;
	QVERIFY(!fixture.ListRoot(error));
	QVERIFY(!error.isEmpty());
	QCOMPARE(fixture.client->sentTokens, (QByteArrayList{QByteArrayLiteral("token-1"), QByteArrayLiteral("token-2")}));
	QCOMPARE(fixture.session->rejectedTokens, (QByteArrayList{QByteArrayLiteral("token-1"), QByteArrayLiteral("token-2")}));
}


// A refused sign-in: nothing goes to the remote server, and the caller gets a general error, not the account and the
// reason (they go to the log)
void CRemoteFileSystemStructureProviderTest::RefusedSignInSendsNothingTest()
{
	CLoopbackFixture fixture(true);
	fixture.session->signInError = QStringLiteral("The remote server refused the sign-in of 'service': Invalid login or password");

	QString error;
	QVERIFY(!fixture.ListRoot(error));
	QCOMPARE(error, QStringLiteral("Unable to get the entries of the root folder"));
	QVERIFY(fixture.client->sentTokens.isEmpty());
}


// Without a session the request goes with the token of the request being handled: an upstream 401 for it reaches that
// client (the servlet of this server answers 401 then, see ForwardedErrorScope)
void CRemoteFileSystemStructureProviderTest::UpstreamUnauthorizedOfTheCallerIsForwardedTest()
{
	CLoopbackFixture fixture;
	fixture.client->deniedTokens = QByteArrayList{QByteArrayLiteral("caller-token")};

	imtgql::CGqlContext callerContext;
	callerContext.SetToken(QByteArrayLiteral("caller-token"));
	imtgql::CGqlRequestContextManager::SetContext(&callerContext);

	QString error;
	bool isListed = true;
	bool isUnauthorized = false;
	{
		imtgql::CGqlRequestContextManager::ForwardedErrorScope forwardedError(QByteArrayLiteral("caller-token"), error);
		isListed = fixture.ListRoot(error);
		isUnauthorized = forwardedError.IsUnauthorized();
	}
	imtgql::CGqlRequestContextManager::Clear();

	QVERIFY(!isListed);
	QVERIFY(isUnauthorized);
}


// With a session an upstream 401 refuses the token of the session, not the one of the client: nothing is forwarded
void CRemoteFileSystemStructureProviderTest::UpstreamUnauthorizedOfTheSessionIsNotForwardedTest()
{
	CLoopbackFixture fixture(true);
	fixture.session->tokens = QByteArrayList{QByteArrayLiteral("token-1"), QByteArrayLiteral("token-2")};
	fixture.client->deniedTokens = fixture.session->tokens;

	imtgql::CGqlContext callerContext;
	callerContext.SetToken(QByteArrayLiteral("caller-token"));
	imtgql::CGqlRequestContextManager::SetContext(&callerContext);

	QString error;
	bool isListed = true;
	bool isUnauthorized = true;
	{
		imtgql::CGqlRequestContextManager::ForwardedErrorScope forwardedError(QByteArrayLiteral("caller-token"), error);
		isListed = fixture.ListRoot(error);
		isUnauthorized = forwardedError.IsUnauthorized();
	}
	imtgql::CGqlRequestContextManager::Clear();

	QVERIFY(!isListed);
	QVERIFY(!isUnauthorized);
}


void CRemoteFileSystemStructureProviderTest::UploadProxyAuthenticationTest_data()
{
	QTest::addColumn<int>("operation");
	QTest::addColumn<int>("failure");

	const char* operations[] = {"begin", "status", "renew", "cancel"};
	const char* failures[] = {"caller-401", "session-401", "network", "refusal"};
	for (int operation = 0; operation < 4; ++operation){
		for (int failure = 0; failure < 4; ++failure){
			const QByteArray name = QByteArray(operations[operation]) + '-' + failures[failure];
			QTest::newRow(name.constData()) << operation << failure;
		}
	}
}


void CRemoteFileSystemStructureProviderTest::UploadProxyAuthenticationTest()
{
	QFETCH(int, operation);
	QFETCH(int, failure);
	namespace isdl = sdl::V1_0::imtbase;

	CLoopbackFixture fixture(failure == 1);
	CTestableFileSystemUploadController proxy;
	proxy.SetUploadProvider(&fixture.remoteProvider.GetImpl());
	if (failure == 0){
		fixture.client->deniedTokens = {QByteArrayLiteral("caller-token")};
	}
	else if (failure == 1){
		fixture.session->tokens = {QByteArrayLiteral("session-1"), QByteArrayLiteral("session-2")};
		fixture.client->deniedTokens = fixture.session->tokens;
	}
	else if (failure == 2){
		fixture.client->networkError = QStringLiteral("Connection failed");
	}
	else{
		fixture.uploadProvider.nextStatus = imtfile::IFileUploadProvider::Status::NameConflict;
		fixture.uploadProvider.nextMessage = QStringLiteral("Name is taken");
	}

	imtgql::CGqlRequest request(operation == 1 ? imtgql::IGqlRequest::RT_QUERY : imtgql::IGqlRequest::RT_MUTATION);
	bool isSetup = false;
	if (operation == 0){
		isdl::BeginFileUploadRequestArguments arguments;
		arguments.input.emplace();
		arguments.input->path = QStringLiteral("/file");
		arguments.input->size = 1;
		isSetup = isdl::CBeginFileUploadGqlRequest::SetupGqlRequest(request, arguments);
	}
	else if (operation == 1){
		isdl::GetFileUploadStatusRequestArguments arguments;
		arguments.input.emplace();
		arguments.input->uploadId = QByteArrayLiteral("upload-1");
		isSetup = isdl::CGetFileUploadStatusGqlRequest::SetupGqlRequest(request, arguments);
	}
	else if (operation == 2){
		isdl::RenewFileUploadTicketRequestArguments arguments;
		arguments.input.emplace();
		arguments.input->uploadId = QByteArrayLiteral("upload-1");
		isSetup = isdl::CRenewFileUploadTicketGqlRequest::SetupGqlRequest(request, arguments);
	}
	else{
		isdl::CancelFileUploadRequestArguments arguments;
		arguments.input.emplace();
		arguments.input->uploadId = QByteArrayLiteral("upload-1");
		isSetup = isdl::CCancelFileUploadGqlRequest::SetupGqlRequest(request, arguments);
	}
	QVERIFY(isSetup);
	request.AddSimpleField(QByteArrayLiteral("status"));
	request.AddSimpleField(QByteArrayLiteral("message"));

	imtgql::CGqlContext callerContext;
	callerContext.SetToken(QByteArrayLiteral("caller-token"));
	imtgql::CGqlRequestContextManager::SetContext(&callerContext);
	QString error;
	QJsonObject response;
	bool isUnauthorized = false;
	{
		imtgql::CGqlRequestContextManager::ForwardedErrorScope forwardedError(QByteArrayLiteral("caller-token"), error);
		response = proxy.CreateResponse(request, error);
		isUnauthorized = forwardedError.IsUnauthorized();
	}
	imtgql::CGqlRequestContextManager::Clear();

	if (failure == 0){
		QVERIFY(isUnauthorized);
		QVERIFY(!error.isEmpty());
		QVERIFY(response.isEmpty());
	}
	else{
		QVERIFY(!isUnauthorized);
		QVERIFY2(error.isEmpty(), qPrintable(error));
		const QJsonObject payload = response.value(QStringLiteral("data")).toObject();
		QCOMPARE(payload.value(QStringLiteral("status")).toString(), failure == 3 ? QStringLiteral("NameConflict") : QStringLiteral("InternalError"));
		QVERIFY(!payload.value(QStringLiteral("message")).toString().isEmpty());
		if (failure == 3){
			QCOMPARE(payload.value(QStringLiteral("message")).toString(), fixture.uploadProvider.nextMessage);
		}
	}
}


// A remote file service that cannot be reached: the caller gets a general error, not the address and the reason
void CRemoteFileSystemStructureProviderTest::UnreachableServiceGivesAGeneralErrorTest()
{
	CLoopbackFixture fixture;
	fixture.client->networkError = QStringLiteral("Connection to storage-1:7390 refused");

	imtfile::IFileDownloadLinkProvider::DownloadLink link;
	QString error;
	QVERIFY(!fixture.remoteProvider->GetDownloadLink(QStringLiteral("/root/setup.exe"), link, error));
	QCOMPARE(error, QStringLiteral("Unable to get a download link for '/root/setup.exe'"));

	imtfile::IFileSystemStructureProvider::FileSystemQuery query;
	query.path = QStringLiteral("/root");
	imtfile::IFileSystemStructureProvider::FileSystemListing listing;
	QVERIFY(!fixture.remoteProvider->GetEntries(query, listing, error));
	QCOMPARE(error, QStringLiteral("Unable to get the entries of '/root'"));

	imtfile::IFileSystemStructureProvider::FileSystemEntry entry;
	QVERIFY(!fixture.remoteProvider->Stat(QStringLiteral("/root/setup.exe"), entry, error));
	QCOMPARE(error, QStringLiteral("Unable to get the entry '/root/setup.exe'"));
}


// Without an API client the settings are wrong: the caller does not learn them
void CRemoteFileSystemStructureProviderTest::MissingApiClientGivesAGeneralErrorTest()
{
	icomp::TSimSharedComponentPtr<imtclientgql::CRemoteFileSystemStructureProviderComp> remoteProvider;
	remoteProvider->InitComponent();

	imtfile::IFileDownloadLinkProvider::DownloadLink link;
	QString error;
	QVERIFY(!remoteProvider->GetDownloadLink(QStringLiteral("/root/setup.exe"), link, error));
	QCOMPARE(error, QStringLiteral("Unable to get a download link for '/root/setup.exe'"));
}


// The path of a new folder reaches the remote creator, and the path of the folder comes back
void CRemoteFileSystemStructureProviderTest::FolderSurvivesTheWireTest()
{
	CLoopbackFixture fixture;
	fixture.folderCreator.nextFolderPath = QStringLiteral("/Releases/1.1");

	QString folderPath;
	QString error;
	QVERIFY2(fixture.remoteProvider->CreateFolder(QStringLiteral("/Releases/1.1/"), folderPath, error), qPrintable(error));
	QCOMPARE(fixture.folderCreator.lastPath, QStringLiteral("/Releases/1.1/"));
	QCOMPARE(folderPath, QStringLiteral("/Releases/1.1"));
}


void CRemoteFileSystemStructureProviderTest::FolderErrorReachesTheCallerTest()
{
	CLoopbackFixture fixture;
	fixture.folderCreator.failNext = true;
	fixture.folderCreator.failMessage = QStringLiteral("NameConflict: the name '1.1' is taken in the folder");

	QString folderPath;
	QString error;
	QVERIFY(!fixture.remoteProvider->CreateFolder(QStringLiteral("/Releases/1.1"), folderPath, error));
	QCOMPARE(error, fixture.folderCreator.failMessage);
	QVERIFY(folderPath.isEmpty());
}


// Every field of the request of an upload reaches the remote provider of the uploads unchanged
void CRemoteFileSystemStructureProviderTest::UploadRequestSurvivesTheWireTest()
{
	CLoopbackFixture fixture;
	fixture.uploadProvider.nextUpload.uploadId = QByteArrayLiteral("upload-1");
	fixture.uploadProvider.nextUpload.target.ticket = QByteArrayLiteral("ticket-1");
	fixture.uploadProvider.nextUpload.target.url = QStringLiteral("http://storage-1:7391/storage/v1/uploads/upload-1");

	imtfile::IFileUploadProvider::UploadRequest request;
	request.path = QStringLiteral("/Releases/1.1/setup.exe");
	request.isNewVersion = true;
	request.size = Q_INT64_C(5) * 1024 * 1024 * 1024;
	request.sha256 = QStringLiteral("9f86d081884c7d659a2feaa0c55ad015a3bf4f1b2b0b822cd15d6c15b0f00a08");
	request.mimeType = QStringLiteral("application/zip");
	request.description = QStringLiteral("The setup");
	request.versionComment = QStringLiteral("Build 42");
	request.isSameContentAllowed = true;
	request.idempotencyKey = QByteArrayLiteral("3f2c8d0e-6a1b-4c5d-9e8f-7a6b5c4d3e2f");

	imtfile::IFileUploadProvider::UploadDescriptor upload;
	QString message;
	QCOMPARE(fixture.remoteProvider->BeginUpload(request, upload, message), imtfile::IFileUploadProvider::Status::Ok);

	const imtfile::IFileUploadProvider::UploadRequest& received = fixture.uploadProvider.lastRequest;
	QCOMPARE(received.path, request.path);
	QVERIFY(received.isNewVersion);
	QCOMPARE(received.size, request.size);
	QCOMPARE(received.sha256, request.sha256);
	QCOMPARE(received.mimeType, request.mimeType);
	QCOMPARE(received.description, request.description);
	QCOMPARE(received.versionComment, request.versionComment);
	QVERIFY(received.isSameContentAllowed);
	QCOMPARE(received.idempotencyKey, request.idempotencyKey);
}


// Every field of the descriptor of an upload reaches the caller unchanged
void CRemoteFileSystemStructureProviderTest::UploadDescriptorSurvivesTheWireTest()
{
	CLoopbackFixture fixture;
	imtfile::IFileUploadProvider::UploadDescriptor& sent = fixture.uploadProvider.nextUpload;
	sent.uploadId = QByteArrayLiteral("c90e8ac8-48de-4977-aa4d-ed1088f1c48f");
	sent.versionNumber = 4;
	sent.target.ticket = QByteArrayLiteral("dgt0.eyJ2IjoxfQ");
	sent.target.url = QStringLiteral("http://storage-1:7391/storage/v1/uploads/c90e8ac8");
	sent.target.alternativeUrls = QStringList{QStringLiteral("http://10.0.0.5:7391/storage/v1/uploads/c90e8ac8")};
	sent.target.ticketExpiresAt = QDateTime(QDate(2026, 12, 9), QTime(13, 0), QTimeZone::utc());
	sent.chunkSize = Q_INT64_C(8) * 1024 * 1024;
	sent.maxChunkSize = Q_INT64_C(5) * 1024 * 1024 * 1024;
	sent.expiresAt = QDateTime(QDate(2026, 12, 10), QTime(12, 0), QTimeZone::utc());

	imtfile::IFileUploadProvider::UploadRequest request;
	request.path = QStringLiteral("/Releases/1.1/setup.exe");
	request.size = 1;

	imtfile::IFileUploadProvider::UploadDescriptor upload;
	QString message;
	QCOMPARE(fixture.remoteProvider->BeginUpload(request, upload, message), imtfile::IFileUploadProvider::Status::Ok);
	QVERIFY(message.isEmpty());
	QCOMPARE(upload.uploadId, sent.uploadId);
	QCOMPARE(upload.versionNumber, sent.versionNumber);
	QCOMPARE(upload.target.ticket, sent.target.ticket);
	QCOMPARE(upload.target.url, sent.target.url);
	QCOMPARE(upload.target.alternativeUrls, sent.target.alternativeUrls);
	QCOMPARE(upload.target.ticketExpiresAt, sent.target.ticketExpiresAt);
	QCOMPARE(upload.chunkSize, sent.chunkSize);
	QCOMPARE(upload.maxChunkSize, sent.maxChunkSize);
	QCOMPARE(upload.expiresAt, sent.expiresAt);
}


// The server sees every field of the descriptor among the requested ones
void CRemoteFileSystemStructureProviderTest::RequestsEveryFieldOfTheDescriptorTest()
{
	CLoopbackFixture fixture;
	fixture.uploadProvider.nextUpload.uploadId = QByteArrayLiteral("upload-1");
	fixture.uploadProvider.nextUpload.target.ticket = QByteArrayLiteral("ticket-1");
	fixture.uploadProvider.nextUpload.target.url = QStringLiteral("http://storage-1/uploads/upload-1");

	imtfile::IFileUploadProvider::UploadRequest request;
	request.path = QStringLiteral("/Releases/1.1/setup.exe");
	request.size = 1;
	imtfile::IFileUploadProvider::UploadDescriptor upload;
	QString message;
	QCOMPARE(fixture.remoteProvider->BeginUpload(request, upload, message), imtfile::IFileUploadProvider::Status::Ok);

	imtgql::CGqlRequest receivedRequest;
	qsizetype errorPosition = -1;
	QVERIFY(receivedRequest.ParseQuery(fixture.client->lastQuery, errorPosition));
	const sdl::V1_0::imtbase::CBeginFileUploadGqlRequest typedRequest(receivedRequest, false);
	QVERIFY(typedRequest.IsValid());

	const sdl::V1_0::imtbase::BeginFileUploadRequestInfo requestInfo = typedRequest.GetRequestInfo();
	QVERIFY(requestInfo.isStatusRequested);
	QVERIFY(requestInfo.isMessageRequested);
	QVERIFY(requestInfo.isUploadRequested);
	QVERIFY(requestInfo.upload.isUploadIdRequested);
	QVERIFY(requestInfo.upload.isVersionNumberRequested);
	QVERIFY(requestInfo.upload.isTicketRequested);
	QVERIFY(requestInfo.upload.isUrlRequested);
	QVERIFY(requestInfo.upload.isAlternativeUrlsRequested);
	QVERIFY(requestInfo.upload.isChunkSizeRequested);
	QVERIFY(requestInfo.upload.isMaxChunkSizeRequested);
	QVERIFY(requestInfo.upload.isExpiresAtRequested);
	QVERIFY(requestInfo.upload.isTicketExpiresAtRequested);
}


// A refusal of the remote service reaches the caller as its status and its message
void CRemoteFileSystemStructureProviderTest::UploadRefusalReachesTheCallerTest()
{
	CLoopbackFixture fixture;
	fixture.uploadProvider.nextStatus = imtfile::IFileUploadProvider::Status::SameContent;
	fixture.uploadProvider.nextMessage = QStringLiteral("SameContent: the content is the same as in the version 1");

	imtfile::IFileUploadProvider::UploadRequest request;
	request.path = QStringLiteral("/Releases/1.1/setup.exe");
	request.isNewVersion = true;
	request.size = 1;
	imtfile::IFileUploadProvider::UploadDescriptor upload;
	QString message;
	QCOMPARE(fixture.remoteProvider->BeginUpload(request, upload, message), imtfile::IFileUploadProvider::Status::SameContent);
	QCOMPARE(message, fixture.uploadProvider.nextMessage);
	QVERIFY(upload.uploadId.isEmpty());
}


void CRemoteFileSystemStructureProviderTest::RenewedTicketSurvivesTheWireTest()
{
	CLoopbackFixture fixture;
	imtfile::IFileUploadProvider::UploadTarget& sent = fixture.uploadProvider.nextTarget;
	sent.ticket = QByteArrayLiteral("ticket-2");
	sent.url = QStringLiteral("http://storage-1:7391/storage/v1/uploads/upload-1");
	sent.alternativeUrls = QStringList{QStringLiteral("http://10.0.0.5:7391/storage/v1/uploads/upload-1")};
	sent.ticketExpiresAt = QDateTime(QDate(2026, 12, 9), QTime(14, 0), QTimeZone::utc());

	imtfile::IFileUploadProvider::UploadTarget target;
	QString message;
	QCOMPARE(fixture.remoteProvider->RenewUploadTicket(QByteArrayLiteral("upload-1"), target, message), imtfile::IFileUploadProvider::Status::Ok);
	QCOMPARE(fixture.uploadProvider.lastUploadId, QByteArrayLiteral("upload-1"));
	QCOMPARE(target.ticket, sent.ticket);
	QCOMPARE(target.url, sent.url);
	QCOMPARE(target.alternativeUrls, sent.alternativeUrls);
	QCOMPARE(target.ticketExpiresAt, sent.ticketExpiresAt);
}


void CRemoteFileSystemStructureProviderTest::CancelSurvivesTheWireTest()
{
	CLoopbackFixture fixture;
	fixture.uploadProvider.nextStatus = imtfile::IFileUploadProvider::Status::InvalidRequest;
	fixture.uploadProvider.nextMessage = QStringLiteral("The upload is committed");

	QString message;
	QCOMPARE(fixture.remoteProvider->CancelUpload(QByteArrayLiteral("upload-1"), message), imtfile::IFileUploadProvider::Status::InvalidRequest);
	QCOMPARE(fixture.uploadProvider.lastUploadId, QByteArrayLiteral("upload-1"));
	QCOMPARE(message, fixture.uploadProvider.nextMessage);
}


void CRemoteFileSystemStructureProviderTest::UploadStateSurvivesTheWireTest()
{
	CLoopbackFixture fixture;
	fixture.uploadProvider.nextUploadStatus.state = imtfile::IFileUploadProvider::UploadState::Expired;
	fixture.uploadProvider.nextUploadStatus.expiresAt = QDateTime(QDate(2026, 12, 10), QTime(12, 0), QTimeZone::utc());

	imtfile::IFileUploadProvider::UploadStatus status;
	QString message;
	QCOMPARE(fixture.remoteProvider->GetUploadStatus(QByteArrayLiteral("upload-1"), status, message), imtfile::IFileUploadProvider::Status::Ok);
	QCOMPARE(fixture.uploadProvider.lastUploadId, QByteArrayLiteral("upload-1"));
	QCOMPARE(status.state, imtfile::IFileUploadProvider::UploadState::Expired);
	QCOMPARE(status.expiresAt, fixture.uploadProvider.nextUploadStatus.expiresAt);
}


// An error of GraphQL (here: no provider of the uploads on the remote side) is an internal error with its message
void CRemoteFileSystemStructureProviderTest::UploadErrorOfTheServiceIsAnInternalErrorTest()
{
	CLoopbackFixture fixture;
	fixture.uploadController.SetUploadProvider(nullptr);

	imtfile::IFileUploadProvider::UploadStatus status;
	QString message;
	QCOMPARE(fixture.remoteProvider->GetUploadStatus(QByteArrayLiteral("upload-1"), status, message), imtfile::IFileUploadProvider::Status::InternalError);
	QCOMPARE(message, QStringLiteral("Uploads are not supported"));
}


// A service that cannot be asked gives an internal error with the general message: the reason stays in the log
void CRemoteFileSystemStructureProviderTest::UnreachableServiceGivesAnInternalErrorTest()
{
	CLoopbackFixture fixture;
	fixture.client->networkError = QStringLiteral("Connection to storage-1:7390 refused");

	imtfile::IFileUploadProvider::UploadRequest request;
	request.path = QStringLiteral("/Releases/1.1/setup.exe");
	request.size = 1;
	imtfile::IFileUploadProvider::UploadDescriptor upload;
	QString message;
	QCOMPARE(fixture.remoteProvider->BeginUpload(request, upload, message), imtfile::IFileUploadProvider::Status::InternalError);
	QCOMPARE(message, QStringLiteral("Unable to begin the upload of '/Releases/1.1/setup.exe'"));
	QVERIFY(!message.contains(QStringLiteral("storage-1")));

	QString folderPath;
	QString error;
	QVERIFY(!fixture.remoteProvider->CreateFolder(QStringLiteral("/Releases/1.1"), folderPath, error));
	QCOMPARE(error, QStringLiteral("Unable to create the folder '/Releases/1.1'"));
}


// The operations of writing go with the context of the session, as the listings do
void CRemoteFileSystemStructureProviderTest::UploadsGoWithTheSessionTest()
{
	CLoopbackFixture fixture(true);
	fixture.session->tokens = QByteArrayList{QByteArrayLiteral("session-token")};
	fixture.folderCreator.nextFolderPath = QStringLiteral("/Releases/1.1");

	QString folderPath;
	QString error;
	QVERIFY2(fixture.remoteProvider->CreateFolder(QStringLiteral("/Releases/1.1"), folderPath, error), qPrintable(error));
	QCOMPARE(fixture.client->sentTokens, QByteArrayList{QByteArrayLiteral("session-token")});
	QCOMPARE(fixture.client->sentProductIds, QByteArrayList{QByteArrayLiteral("RemoteProduct")});
}


// The operations of writing go as mutations and the reading ones as queries, as the schemas declare them: a server that checks
// the type of an operation against the schema accepts each of them
void CRemoteFileSystemStructureProviderTest::WritingOperationsGoAsMutationsTest()
{
	CLoopbackFixture fixture;
	fixture.folderCreator.nextFolderPath = QStringLiteral("/Releases/1.1");
	fixture.uploadProvider.nextUpload.uploadId = QByteArrayLiteral("upload-1");
	fixture.uploadProvider.nextUpload.target.ticket = QByteArrayLiteral("ticket-1");
	fixture.uploadProvider.nextUpload.target.url = QStringLiteral("http://storage-1/uploads/upload-1");
	fixture.uploadProvider.nextTarget = fixture.uploadProvider.nextUpload.target;
	fixture.linkProvider.nextLink.url = QStringLiteral("http://storage-1:7390/blobs/1?t=ticket");

	QString folderPath;
	QString error;
	QVERIFY2(fixture.remoteProvider->CreateFolder(QStringLiteral("/Releases/1.1"), folderPath, error), qPrintable(error));

	imtfile::IFileUploadProvider::UploadRequest request;
	request.path = QStringLiteral("/Releases/1.1/setup.exe");
	request.size = 1;
	imtfile::IFileUploadProvider::UploadDescriptor upload;
	QString message;
	QCOMPARE(fixture.remoteProvider->BeginUpload(request, upload, message), imtfile::IFileUploadProvider::Status::Ok);

	imtfile::IFileUploadProvider::UploadTarget target;
	QCOMPARE(fixture.remoteProvider->RenewUploadTicket(QByteArrayLiteral("upload-1"), target, message), imtfile::IFileUploadProvider::Status::Ok);
	QCOMPARE(fixture.remoteProvider->CancelUpload(QByteArrayLiteral("upload-1"), message), imtfile::IFileUploadProvider::Status::Ok);

	imtfile::IFileUploadProvider::UploadStatus status;
	QCOMPARE(fixture.remoteProvider->GetUploadStatus(QByteArrayLiteral("upload-1"), status, message), imtfile::IFileUploadProvider::Status::Ok);
	QVERIFY2(fixture.ListRoot(error), qPrintable(error));
	imtfile::IFileDownloadLinkProvider::DownloadLink link;
	QVERIFY2(fixture.remoteProvider->GetDownloadLink(QStringLiteral("/root/setup.exe"), link, error), qPrintable(error));

	using RequestType = imtgql::IGqlRequest::RequestType;
	const QList<RequestType> expectedTypes{
				imtgql::IGqlRequest::RT_MUTATION,
				imtgql::IGqlRequest::RT_MUTATION,
				imtgql::IGqlRequest::RT_MUTATION,
				imtgql::IGqlRequest::RT_MUTATION,
				imtgql::IGqlRequest::RT_QUERY,
				imtgql::IGqlRequest::RT_QUERY,
				imtgql::IGqlRequest::RT_QUERY};
	QCOMPARE(fixture.client->receivedRequestTypes, expectedTypes);
}


I_ADD_TEST(CRemoteFileSystemStructureProviderTest);
