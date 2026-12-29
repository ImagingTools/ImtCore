// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QCoreApplication>
#include <QtCore/QTimer>
#include <QtNetwork/QNetworkAccessManager>


namespace imtcom
{


/**
*	Helper implementation for executing network requests.
*/
class CRequestSender: public QObject
{
public:
	static QNetworkReply* DoSyncGet(const QNetworkRequest& request, int timeout);
	static QNetworkReply* DoSyncPut(const QNetworkRequest& request, const QByteArray& data, int timeout);
	static QNetworkReply* DoSyncPost(const QNetworkRequest& request, const QByteArray& data, int timeout);
	static QNetworkReply* DoSyncCustomRequest(const QNetworkRequest& request, const QByteArray& verb, const QByteArray& data, int timeout);

	/**
		Prime Qt network/SSL global objects on the application thread.

		Qt installs several process-wide QObjects as children of QCoreApplication
		on the first QNetworkAccessManager / SSL touch. If that first touch is on
		a CWorkerThread, Qt logs once:
		  QObject: Cannot create children for a parent that is in a different thread
		  (Parent is QCoreApplication..., current thread is CWorkerThread...)
		Subsequent requests are quiet because globals already exist.

		Call from main-thread component setup (e.g. CWorkerManagerComp) before any
		worker runs. Safe to call repeatedly / from any thread.
	*/
	static void InitializeNetworkBackend();

private:
	static void EnsureNetworkAccessManager();
	static void EnsureNetworkBackendInitialized();

private:
	class NetworkOperation
	{
	public:
		NetworkOperation() = delete;
		NetworkOperation(int timeout);
		~NetworkOperation();

		QEventLoop connectionLoop;

	private:
		/**
			Ends with the operation. A QTimer::singleShot would run on until the timeout after the answer has come, and
			Windows limits the number of the timers and windows of a process: a busy server would run out of them.
		*/
		QTimer m_timeoutTimer;
	};

	// Deleted when the thread finishes, see EnsureNetworkAccessManager(): each manager runs a thread of its own, and a
	// server has a new thread for each connection of a client. Not a std::unique_ptr: that registers a dynamic TLS/atexit
	// destructor that can run after Qt's own thread/event infrastructure has already been torn down at process exit, which
	// crashes (c0000409) when ~QNetworkAccessManager touches it. The manager of the main thread stays until the process ends.
	static thread_local QNetworkAccessManager* s_networkManagerPtr;
};


} // namespace imtcom


