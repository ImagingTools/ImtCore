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


/**
	Source of the changes of the states of the uploads of IFileUploadProvider, for a provider that can report them.
	The names of the methods differ from those of IFileSystemChangeNotifier: one provider may implement both.
*/
class IFileUploadStateNotifier: virtual public istd::IPolymorphic
{
public:
	/**
		\brief Starts to watch an upload of the user of the current request (e.g. of the request of a subscription).
		The watch reports the changes after it starts, not the current state: a watcher that needs the state asks
		IFileUploadProvider::GetUploadStatus after AddUploadWatch, and so misses no change. AddUploadWatch itself does not call the
		listener.
		\param uploadId [INPUT] - the upload
		\param listener [INPUT] - gets the changes; it must stay alive until RemoveUploadWatch returns
		\param watchId [OUTPUT] - ID of the new watch
		\param error [OUTPUT] - why the upload cannot be watched (e.g. the user has no such upload). It may reach a client of the
			server as it is: no internal details.
		\return \c true if the watch is started
	*/
	virtual bool AddUploadWatch(
				const QByteArray& uploadId,
				IFileUploadStateListener& listener,
				QByteArray& watchId,
				QString& error) = 0;

	/**
		\brief Stops a watch. After it returns, the listener of the watch is not called any more; the only exception is
		the listener that stops its own watch: the call in progress goes on until it returns.
		Do not call it while holding a lock the listener takes.
	*/
	virtual void RemoveUploadWatch(const QByteArray& watchId) = 0;
};


} // namespace imtfile
