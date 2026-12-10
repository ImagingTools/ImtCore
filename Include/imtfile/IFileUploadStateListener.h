// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QByteArray>
#include <QtCore/QString>

// ACF includes
#include <istd/IPolymorphic.h>

// ImtCore includes
#include <imtfile/IFileUploadProvider.h>


namespace imtfile
{


/**
	Receiver of the changes of the states of the watched uploads.
*/
class IFileUploadStateListener: virtual public istd::IPolymorphic
{
public:
	/**
		\brief The state of a watched upload changed. It may be called from any thread.
		\param watchId [INPUT] - the watch, as IFileUploadStateNotifier::AddUploadWatch gave it
		\param uploadId [INPUT] - the upload of the watch
		\param state [INPUT] - the new state
		\param message [INPUT] - why the upload ended (Failed, Expired, Cancelled); may be empty
	*/
	virtual void OnFileUploadStateChanged(
				const QByteArray& watchId,
				const QByteArray& uploadId,
				IFileUploadProvider::UploadState state,
				const QString& message) = 0;
};


} // namespace imtfile
