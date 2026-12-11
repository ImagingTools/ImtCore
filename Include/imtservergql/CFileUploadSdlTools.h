// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ImtCore includes
#include <imtfile/IFileUploadManager.h>
#include <GeneratedFiles/imtbasesdl/SDL/1.0/CPP/FileSystemUpload.h>


namespace imtservergql
{


/**
	Conversions between the types of imtfile::IFileUploadManager and of FileSystemUpload.sdl, for the server and for the clients
	of the schema.
*/
class CFileUploadSdlTools
{
public:
	static sdl::V1_0::imtbase::FileUploadRequestStatus ToSdlStatus(imtfile::IFileUploadManager::Status status);
	static imtfile::IFileUploadManager::Status FromSdlStatus(sdl::V1_0::imtbase::FileUploadRequestStatus status);
	static sdl::V1_0::imtbase::FileUploadState ToSdlState(imtfile::IFileUploadManager::UploadState state);
	static imtfile::IFileUploadManager::UploadState FromSdlState(sdl::V1_0::imtbase::FileUploadState state);
};


} // namespace imtservergql
