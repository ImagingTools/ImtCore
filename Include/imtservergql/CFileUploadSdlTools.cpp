// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtservergql/CFileUploadSdlTools.h>


namespace imtservergql
{


// public static methods

sdl::V1_0::imtbase::FileUploadRequestStatus CFileUploadSdlTools::ToSdlStatus(imtfile::IFileUploadProvider::Status status)
{
	using Status = imtfile::IFileUploadProvider::Status;
	using SdlStatus = sdl::V1_0::imtbase::FileUploadRequestStatus;

	switch (status){
	case Status::Ok:
		return SdlStatus::Ok;
	case Status::InvalidRequest:
		return SdlStatus::InvalidRequest;
	case Status::NotFound:
		return SdlStatus::NotFound;
	case Status::AccessDenied:
		return SdlStatus::AccessDenied;
	case Status::NameConflict:
		return SdlStatus::NameConflict;
	case Status::FileTooLarge:
		return SdlStatus::FileTooLarge;
	case Status::QuotaExceeded:
		return SdlStatus::QuotaExceeded;
	case Status::SameContent:
		return SdlStatus::SameContent;
	case Status::NoStorageAvailable:
		return SdlStatus::NoStorageAvailable;
	case Status::UploadExpired:
		return SdlStatus::UploadExpired;
	case Status::InternalError:
		break;
	}

	return SdlStatus::InternalError;
}


imtfile::IFileUploadProvider::Status CFileUploadSdlTools::FromSdlStatus(sdl::V1_0::imtbase::FileUploadRequestStatus status)
{
	using Status = imtfile::IFileUploadProvider::Status;
	using SdlStatus = sdl::V1_0::imtbase::FileUploadRequestStatus;

	switch (status){
	case SdlStatus::Ok:
		return Status::Ok;
	case SdlStatus::InvalidRequest:
		return Status::InvalidRequest;
	case SdlStatus::NotFound:
		return Status::NotFound;
	case SdlStatus::AccessDenied:
		return Status::AccessDenied;
	case SdlStatus::NameConflict:
		return Status::NameConflict;
	case SdlStatus::FileTooLarge:
		return Status::FileTooLarge;
	case SdlStatus::QuotaExceeded:
		return Status::QuotaExceeded;
	case SdlStatus::SameContent:
		return Status::SameContent;
	case SdlStatus::NoStorageAvailable:
		return Status::NoStorageAvailable;
	case SdlStatus::UploadExpired:
		return Status::UploadExpired;
	case SdlStatus::InternalError:
		break;
	}

	return Status::InternalError;
}


sdl::V1_0::imtbase::FileUploadState CFileUploadSdlTools::ToSdlState(imtfile::IFileUploadProvider::UploadState state)
{
	using UploadState = imtfile::IFileUploadProvider::UploadState;
	using SdlState = sdl::V1_0::imtbase::FileUploadState;

	switch (state){
	case UploadState::Reserved:
		return SdlState::Reserved;
	case UploadState::Receiving:
		return SdlState::Receiving;
	case UploadState::Committing:
		return SdlState::Committing;
	case UploadState::Committed:
		return SdlState::Committed;
	case UploadState::Cancelled:
		return SdlState::Cancelled;
	case UploadState::Expired:
		return SdlState::Expired;
	case UploadState::Failed:
		break;
	}

	return SdlState::Failed;
}


imtfile::IFileUploadProvider::UploadState CFileUploadSdlTools::FromSdlState(sdl::V1_0::imtbase::FileUploadState state)
{
	using UploadState = imtfile::IFileUploadProvider::UploadState;
	using SdlState = sdl::V1_0::imtbase::FileUploadState;

	switch (state){
	case SdlState::Reserved:
		return UploadState::Reserved;
	case SdlState::Receiving:
		return UploadState::Receiving;
	case SdlState::Committing:
		return UploadState::Committing;
	case SdlState::Committed:
		return UploadState::Committed;
	case SdlState::Cancelled:
		return UploadState::Cancelled;
	case SdlState::Expired:
		return UploadState::Expired;
	case SdlState::Failed:
		break;
	}

	return UploadState::Failed;
}


} // namespace imtservergql
