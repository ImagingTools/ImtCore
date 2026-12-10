// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QObject>
#include <QtTest/QtTest>

// ImtCore includes
#include <imtfile/IFileSystemFolderCreator.h>
#include <imtfile/IFileUploadProvider.h>
#include <imtservergql/CFileSystemUploadControllerComp.h>
#include <imtgql/CGqlRequest.h>
#include <GeneratedFiles/imtbasesdl/SDL/1.0/CPP/FileSystemUpload.h>


class CMockFolderCreator: virtual public imtfile::IFileSystemFolderCreator
{
public:
	bool failNext = false;
	QString failMessage = QStringLiteral("mock failure");
	QString nextFolderPath;
	QString lastPath;

	virtual bool CreateFolder(const QString& path, QString& folderPath, QString& error) override
	{
		lastPath = path;
		if (failNext){
			error = failMessage;

			return false;
		}

		folderPath = nextFolderPath;

		return true;
	}
};


class CMockUploadProvider: virtual public imtfile::IFileUploadProvider
{
public:
	// The answer to every operation
	Status nextStatus = Status::Ok;
	QString nextMessage;
	UploadDescriptor nextUpload;
	UploadTarget nextTarget;
	UploadStatus nextUploadStatus;

	UploadRequest lastRequest;
	mutable QByteArray lastUploadId;

	virtual Status BeginUpload(const UploadRequest& request, UploadDescriptor& upload, QString& message) override
	{
		lastRequest = request;
		message = nextMessage;
		if (nextStatus == Status::Ok){
			upload = nextUpload;
		}

		return nextStatus;
	}

	virtual Status RenewUploadTicket(const QByteArray& uploadId, UploadTarget& target, QString& message) override
	{
		lastUploadId = uploadId;
		message = nextMessage;
		if (nextStatus == Status::Ok){
			target = nextTarget;
		}

		return nextStatus;
	}

	virtual Status CancelUpload(const QByteArray& uploadId, QString& message) override
	{
		lastUploadId = uploadId;
		message = nextMessage;

		return nextStatus;
	}

	virtual Status GetUploadStatus(const QByteArray& uploadId, UploadStatus& status, QString& message) const override
	{
		lastUploadId = uploadId;
		message = nextMessage;
		if (nextStatus == Status::Ok){
			status = nextUploadStatus;
		}

		return nextStatus;
	}
};


class CTestableFileSystemUploadController: public imtservergql::CFileSystemUploadControllerComp
{
public:
	void SetFolderCreator(imtfile::IFileSystemFolderCreator* creatorPtr)
	{
		m_creatorPtr = creatorPtr;
	}

	void SetUploadProvider(imtfile::IFileUploadProvider* providerPtr)
	{
		m_providerPtr = providerPtr;
	}

	// Expose the command handlers for direct unit testing
	using BaseClass::OnGetFileUploadStatus;
	using BaseClass::OnCreateFileSystemFolder;
	using BaseClass::OnBeginFileUpload;
	using BaseClass::OnRenewFileUploadTicket;
	using BaseClass::OnCancelFileUpload;

	// reimplemented (CPermissibleGqlRequestHandlerComp)
	virtual bool CheckPermissions(const imtgql::CGqlRequest& /*gqlRequest*/, QString& /*errorMessage*/) const override
	{
		return true;
	}

protected:
	virtual imtfile::IFileSystemFolderCreator* GetFolderCreator() const override
	{
		return m_creatorPtr;
	}

	virtual imtfile::IFileUploadProvider* GetUploadProvider() const override
	{
		return m_providerPtr;
	}

private:
	imtfile::IFileSystemFolderCreator* m_creatorPtr = nullptr;
	imtfile::IFileUploadProvider* m_providerPtr = nullptr;
};


class CFileSystemUploadControllerTest: public QObject
{
	Q_OBJECT

private slots:
	void FolderWithoutCreatorIsRefusedTest();
	void FolderPathIsGivenBackTest();
	void FolderErrorIsPropagatedTest();
	void FolderFailureWithoutMessageIsAnErrorTest();
	void UploadsWithoutProviderAreRefusedTest();
	void BeginUploadPassesTheRequestTest();
	void BeginUploadMapsTheDescriptorTest();
	void BeginUploadOmitsUnknownFieldsTest();
	void RefusalIsTheStatusOfThePayloadTest();
	void RenewedTicketIsMappedTest();
	void CancelGivesTheStatusTest();
	void UploadStatusIsMappedTest();
	void RefusedUploadStatusEchoesTheUploadTest();
	void DescriptorIsWrittenAsJsonTest();
	void StatusesSurviveTheConversionTest();
	void StatesSurviveTheConversionTest();
};
