// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ImtCore includes
#include <imtfile/IFileSystemFolderCreator.h>
#include <imtrest/IFileUploadManager.h>
#include <GeneratedFiles/imtbasesdl/SDL/1.0/CPP/FileSystemUpload_fwd.h>


namespace imtservergql
{


/**
	GraphQL controller of the writing into a file system (FileSystemUpload.sdl).
	'CreateFileSystemFolder' goes to IFileSystemFolderCreator, and its refusal is an error of GraphQL. The operations of the uploads
	('BeginFileUpload', 'RenewFileUploadTicket', 'CancelFileUpload', 'GetFileUploadStatus') go to IFileUploadManager, and their
	refusal is the status of the payload, except for an upstream 401 for the caller, which is forwarded as an HTTP error.
	An operation whose creator or manager is not set is refused as not supported.
	The rights on the folders and the files are checked by the creator and the manager, for the user of the current request.
*/
class CFileSystemUploadControllerComp: public sdl::V1_0::imtbase::CFileSystemUploadGqlHandlerCompBase
{
public:
	typedef sdl::V1_0::imtbase::CFileSystemUploadGqlHandlerCompBase BaseClass;

	I_BEGIN_COMPONENT(CFileSystemUploadControllerComp);
		I_ASSIGN(m_folderCreatorCompPtr, "FolderCreator", "Creator of the folders; without it 'CreateFileSystemFolder' is refused", false, "FolderCreator");
		I_ASSIGN(m_uploadManagerCompPtr, "UploadManager", "Manager of the uploads; without it the operations of the uploads are refused", false, "UploadManager");
	I_END_COMPONENT;

protected:
	// reimplemented (sdl::V1_0::imtbase::CFileSystemUploadGqlHandlerCompBase)
	virtual sdl::V1_0::imtbase::CFileUploadStatusPayload OnGetFileUploadStatus(
				const sdl::V1_0::imtbase::CGetFileUploadStatusGqlRequest& getFileUploadStatusRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtbase::CCreateFileSystemFolderPayload OnCreateFileSystemFolder(
				const sdl::V1_0::imtbase::CCreateFileSystemFolderGqlRequest& createFileSystemFolderRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtbase::CBeginFileUploadPayload OnBeginFileUpload(
				const sdl::V1_0::imtbase::CBeginFileUploadGqlRequest& beginFileUploadRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtbase::CFileUploadTicketPayload OnRenewFileUploadTicket(
				const sdl::V1_0::imtbase::CRenewFileUploadTicketGqlRequest& renewFileUploadTicketRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtbase::CCancelFileUploadPayload OnCancelFileUpload(
				const sdl::V1_0::imtbase::CCancelFileUploadGqlRequest& cancelFileUploadRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;

	// Hooks for unit tests (default: component references).
	virtual imtfile::IFileSystemFolderCreator* GetFolderCreator() const;
	virtual imtrest::IFileUploadManager* GetUploadManager() const;

protected:
	I_REF(imtfile::IFileSystemFolderCreator, m_folderCreatorCompPtr);
	I_REF(imtrest::IFileUploadManager, m_uploadManagerCompPtr);
};


} // namespace imtservergql
