// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QString>

// ACF includes
#include <istd/IPolymorphic.h>


namespace imtfile
{


/**
	Interface for creating the folders of a file system, addressed by the paths of IFileSystemStructureProvider.
	A folder is an entry of the type IFileSystemStructureProvider::FileSystemEntry::Type::Dir. It has no content, so it is created in
	one call. A file has content: it is written through imtrest::IFileUploadManager, in two stages, and the content goes to an upload resource.
	Links and drives are not created through these interfaces.
	Separate from IFileSystemStructureProvider: that one only reads, and not every source can be written. Separate from
	imtrest::IFileUploadManager: a source can create folders without having an upload resource.
*/
class IFileSystemFolderCreator: virtual public istd::IPolymorphic
{
public:
	/**
		\brief Creates a folder in an existing folder, for the user of the current request.
		\param path [INPUT] - the path of an existing folder as IFileSystemStructureProvider lists it (empty or "/" for the root),
			then '/' and the name of the new folder
		\param folderPath [OUTPUT] - the path of the new folder as IFileSystemStructureProvider lists it
		\param error [OUTPUT] - why the folder is not created, e.g. its name is taken by a folder or a file. It may reach a client
			of the server as it is: no internal details (addresses, settings, accounts); the provider logs those itself.
		\return \c true if the folder is created
	*/
	virtual bool CreateFolder(const QString& path, QString& folderPath, QString& error) = 0;
};


} // namespace imtfile
