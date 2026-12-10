// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ImtCore includes
#include <imtfile/IFileUploadProvider.h>
#include <GeneratedFiles/imtbasesdl/SDL/1.0/CPP/FileSystemUpload.h>


namespace imtservergql
{


/**
	Conversions between the types of imtfile::IFileUploadProvider and of FileSystemUpload.sdl, for the server and for the clients
	of the schema.
*/
class CFileUploadSdlTools
{
public:
	static sdl::V1_0::imtbase::FileUploadRequestStatus ToSdlStatus(imtfile::IFileUploadProvider::Status status);
	static imtfile::IFileUploadProvider::Status FromSdlStatus(sdl::V1_0::imtbase::FileUploadRequestStatus status);
	static sdl::V1_0::imtbase::FileUploadState ToSdlState(imtfile::IFileUploadProvider::UploadState state);
	static imtfile::IFileUploadProvider::UploadState FromSdlState(sdl::V1_0::imtbase::FileUploadState state);
};


} // namespace imtservergql
