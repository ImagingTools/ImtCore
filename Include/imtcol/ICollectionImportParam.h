// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ACF includes
#include <iser/ISerializable.h>

// Qt includes
#include <QtCore/QString>
#include <QtCore/QByteArray>

// ImtCore includes
#include <imtbase/TenantType.h>


namespace imtcol
{


class ICollectionImportParam: virtual public iser::ISerializable
{
public:
	struct FileImportInfo
	{
		QString filePath;
		QByteArray objectTypeId;
		QByteArray proposedId;
	};

	virtual QByteArray GetCollectionId() const = 0;
	virtual bool SetCollectionId(const QByteArray& collectionId) = 0;

	virtual int GetFileCount() const = 0;
	virtual FileImportInfo* GetFileImportInfo(int index) const = 0;
	virtual bool InsertFileImportInfo(const FileImportInfo& info, int index = -1) = 0;
	virtual bool RemoveFileImportInfo(int index) = 0;

	/**
		The organization or the personal space the imported documents belong to: the one of the request that started the import.
		The job has no request of its own, so the importer creates the documents in this space.
		Empty tenant ID means an import without a space.
	*/
	virtual QByteArray GetTenantId() const = 0;
	virtual imtbase::TenantType GetTenantType() const = 0;
	virtual void SetTenant(const QByteArray& tenantId, imtbase::TenantType tenantType) = 0;
};


} // namespace imtcol


