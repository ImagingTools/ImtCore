// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QJsonObject>

// ACF includes
#include <ilog/TLoggerCompWrap.h>

// ImtCore includes
#include <imtfile/IFileSystemStructureProvider.h>
#include <imtfile/IFileDownloadLinkProvider.h>
#include <imtfile/IFileSystemFolderCreator.h>
#include <imtfile/IFileUploadProvider.h>
#include <imtclientgql/IGqlClient.h>
#include <imtclientgql/IRemoteSession.h>
#include <imtbase/IUrlParam.h>
#include <imtgql/CGqlRequest.h>


namespace imtclientgql
{


/**
	Remote implementation of IFileSystemStructureProvider, IFileDownloadLinkProvider, IFileSystemFolderCreator and
	IFileUploadProvider. Forwards GetEntries/Stat/GetDownloadLink through IGqlClient to a remote FileSystem controller
	(FileSystem.sdl), CreateFolder and the operations of the uploads to a remote FileSystemUpload controller (FileSystemUpload.sdl).
	The requests go with the context of the current request, or with the context of the session
	with the remote server when 'Session' is set.
	An error of the remote file service (e.g. a folder that does not exist) reaches the caller as it is. When the
	service cannot be asked (settings, connection, sign-in, an answer that cannot be read), the caller gets a general
	message and the reason goes to the log: the callers pass the message on to their clients.
	A refusal of an upload operation is the status of the remote service with its message; an error of the remote service
	(e.g. uploads not supported) or a service that cannot be asked is IFileUploadProvider::Status::InternalError.
 */
class CRemoteFileSystemStructureProviderComp:
			virtual public imtfile::IFileSystemStructureProvider,
			virtual public imtfile::IFileDownloadLinkProvider,
			virtual public imtfile::IFileSystemFolderCreator,
			virtual public imtfile::IFileUploadProvider,
			public ilog::CLoggerComponentBase
{
public:
	typedef ilog::CLoggerComponentBase BaseClass;

	I_BEGIN_COMPONENT(CRemoteFileSystemStructureProviderComp);
		I_REGISTER_INTERFACE(imtfile::IFileSystemStructureProvider);
		I_REGISTER_INTERFACE(imtfile::IFileDownloadLinkProvider);
		I_REGISTER_INTERFACE(imtfile::IFileSystemFolderCreator);
		I_REGISTER_INTERFACE(imtfile::IFileUploadProvider);
		I_ASSIGN(m_apiClientCompPtr, "ApiClient", "API client connected to the remote file service", true, "ApiClient");
		I_ASSIGN(m_urlParamCompPtr, "UrlParam", "Optional URL override for the remote file service", false, "UrlParam");
		I_ASSIGN(m_sessionCompPtr, "Session", "Session with the remote file service; when set, the requests go with its context instead of the context of the current request", false, "Session");
	I_END_COMPONENT;

	// reimplemented (imtfile::IFileSystemStructureProvider)
	virtual bool GetEntries(
				const FileSystemQuery& query,
				FileSystemListing& result,
				QString& error) const override;
	virtual bool Stat(
				const QString& path,
				FileSystemEntry& entry,
				QString& error) const override;

	// reimplemented (imtfile::IFileDownloadLinkProvider)
	virtual bool GetDownloadLink(
				const QString& path,
				DownloadLink& link,
				QString& error) const override;

	// reimplemented (imtfile::IFileSystemFolderCreator)
	virtual bool CreateFolder(const QString& path, QString& folderPath, QString& error) override;

	// reimplemented (imtfile::IFileUploadProvider)
	virtual Status BeginUpload(const UploadRequest& request, UploadDescriptor& upload, QString& message) override;
	virtual Status RenewUploadTicket(const QByteArray& uploadId, UploadTarget& target, QString& message) override;
	virtual Status CancelUpload(const QByteArray& uploadId, QString& message) override;
	virtual Status GetUploadStatus(const QByteArray& uploadId, UploadStatus& status, QString& message) const override;

private:
	/**
		\param failureMessage [INPUT] - the error for the caller when the remote file service cannot be asked
	*/
	bool SendGetEntries(
				const FileSystemQuery& query,
				const QString& failureMessage,
				FileSystemListing& result,
				QString& error) const;
	/**
		Sends the request to the remote file service.
		\param failureMessage [INPUT] - the error for the caller when the remote file service cannot be asked
		\param commandData [OUTPUT] - the answer to the command of the request
		\param error [OUTPUT] - the error of the remote file service, or failureMessage
	*/
	bool SendRequest(
				const imtgql::CGqlRequest& gqlRequest,
				const QString& failureMessage,
				QJsonObject& commandData,
				QString& error) const;
	/**
		Logs the reason of a failure and gives the caller the general message.
	*/
	void ReportFailure(const QString& details, const QString& failureMessage, QString& error) const;
	/**
		Sends a copy of the request with the given context, or with the context of the current request when it is invalid.
		\param error [INPUT] - the error output of the request being handled: an upstream 401 for the token of that request
			is reported with it (imtgql::CGqlRequestContextManager::SetForwardedError)
	*/
	IGqlClient::GqlResult SendWithContext(
				const imtgql::CGqlRequest& gqlRequest,
				const imtgql::IGqlContextSharedPtr& contextPtr,
				const QString& error) const;
	static imtfile::IFileSystemStructureProvider::FileSystemEntry::Type FromSdlEntryType(int sdlEntryType);

protected:
	I_REF(imtclientgql::IGqlClient, m_apiClientCompPtr);
	I_REF(imtbase::IUrlParam, m_urlParamCompPtr);
	I_REF(imtclientgql::IRemoteSession, m_sessionCompPtr);
};


} // namespace imtclientgql
