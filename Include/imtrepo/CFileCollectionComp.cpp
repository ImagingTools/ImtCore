// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtrepo/CFileCollectionComp.h>


// Qt includes
#include <QtCore/QUuid>

// ACF includes
#include <ifile/CCompactXmlFileReadArchive.h>
#include <ifile/CCompactXmlFileWriteArchive.h>
#include <ifile/CFileListProviderComp.h>
#include <ilog/CMessage.h>
#include <iser/CArchiveTag.h>
#include <iser/CPrimitiveTypesSerializer.h>
#include <iser/IArchive.h>
#include <istd/CChangeNotifier.h>
#include <istd/CCrcCalculator.h>
#include <istd/CSystem.h>

// ImtCore includes
#include <imtcore/Version.h>


namespace imtrepo
{


// public methods

CFileCollectionComp::CFileCollectionComp()
{
}


// reimplemented (imtbase::IRevisionController)

imtbase::IRevisionController::RevisionInfoList CFileCollectionComp::GetRevisionInfoList(
			const imtbase::IObjectCollection& collection,
			const QByteArray& objectId) const
{
	imtbase::IRevisionController::RevisionInfoList revisionInfoList;

	const IFileObjectCollection* collectionPtr = dynamic_cast<const IFileObjectCollection*>(&collection);
	if (collectionPtr == nullptr){
		return revisionInfoList;
	}

	RevisionsContents revisionsContents;
	if (!LoadRevisionsContents(*collectionPtr, objectId, revisionsContents)){
		return revisionInfoList;
	}

	CFileCollectionItem fileItemInfo;
	if (!GetFileInfo(objectId, fileItemInfo)){
		return revisionInfoList;
	}

	QString revisionsPath = QFileInfo(fileItemInfo.GetFilePath()).path() + "/Revisions";

	for (int key : revisionsContents.keys()){
		RevisionInfo revisionInfoListItem;
		RevisionsContentsItem revisionsContentsItem = revisionsContents.value(key);
		revisionInfoListItem = revisionsContentsItem;

		revisionInfoListItem.isRevisionAvailable = QFile::exists(revisionsPath + "/" + revisionsContents[key].path);
		revisionInfoListItem.isDataAvailable = revisionInfoListItem.isRevisionAvailable;

		revisionInfoList.append(revisionInfoListItem);
	}

	return revisionInfoList;
}


int CFileCollectionComp::BackupRevision(
			const imtbase::IObjectCollection& collection,
			const Id& objectId,
			const QString& userComment) const
{
	const IFileObjectCollection* collectionPtr = dynamic_cast<const IFileObjectCollection*>(&collection);
	if (collectionPtr == nullptr || !m_compressorCompPtr.IsValid()){
		return -1;
	}

	if (objectId.isEmpty()){
		return -1;
	}

	CFileCollectionItem fileItemInfo;
	if (!GetFileInfo(objectId, fileItemInfo)){
		return -1;
	}

	QFileInfo fileInfo = QFileInfo(fileItemInfo.GetFilePath());
	if (!fileInfo.exists()){
		return -1;
	}

	QString revisionsPath = fileInfo.path() + "/Revisions";

	if (istd::CSystem::EnsurePathExists(revisionsPath)){
		int newRevision = 0;

		RevisionsContents revisionsContents;
		LoadRevisionsContents(*collectionPtr, objectId, revisionsContents);
		for (int revision : revisionsContents.keys()){
			if (newRevision < revision){
				newRevision = revision;
			}
		}

		idoc::MetaInfoPtr metaInfoPtr = GetElementMetaInfo(objectId);
		Q_ASSERT(metaInfoPtr.IsValid());
		QVariant currentRevision = metaInfoPtr->GetMetaInfo(imtbase::IObjectCollectionInfo::MIT_REVISION);
		if (currentRevision.isValid()){
			int revision = currentRevision.toInt();
			if (revision >= newRevision){
				newRevision = revision;
			}
		}

		newRevision++;

		QString tempPath = CreateWorkingDir();
		QDir tempDir(tempPath);

		if (!tempPath.isEmpty()){
			QString sourceFilePath = collectionPtr->GetFile(objectId, tempPath + "/object.data");
			QFile sourceFile(sourceFilePath);

			QString fileName = QStringLiteral("revision.%1.zip").arg(newRevision);
			QString targetFilePath = revisionsPath + "/" + fileName;
			QFile targetFile(targetFilePath);

			if (sourceFile.exists()){
				if (m_compressorCompPtr->CompressFile(sourceFilePath, targetFilePath)){
					RevisionsContentsItem revisionItem;

					revisionItem.revision = newRevision;
					revisionItem.timestamp = QDateTime::currentDateTime();
					revisionItem.comment = userComment;
					revisionItem.repositoryRevision = collectionPtr->GetRepositoryRevision();
					revisionItem.path = fileName;

					if (m_loginProviderCompPtr.IsValid()){
						iauth::CUser* userPtr = m_loginProviderCompPtr->GetLoggedUser();
						if (userPtr != nullptr){
							revisionItem.user = userPtr->GetUserName();
						}
					}

					if (m_versionInfoCompPtr.IsValid()){
						quint32 versionNummer = 0;
						int versionId = *m_productVersionIdAttrPtr;
						m_versionInfoCompPtr->GetVersionNumber(versionId, versionNummer);
						QString versionTxt = m_versionInfoCompPtr->GetEncodedVersionName(versionId, versionNummer);
						revisionItem.softwareVersion = versionTxt;
					}

					revisionsContents[newRevision] = revisionItem;

					if (SaveRevisionsContents(*collectionPtr, objectId, revisionsContents)){
						// TODO: remove dirty code
						QReadLocker readLocker(&m_filesLock);

						int fileIndex = GetFileIndexById(objectId);
						if (fileIndex < 0){
							return -1;
						}

						CFileCollectionItem& collectionItem = m_files[fileIndex];

						readLocker.unlock();

						collectionItem.SetCollectionMetaInfo(imtbase::IObjectCollectionInfo::MIT_REVISION, newRevision);
						collectionItem.SetCollectionMetaInfo(imtbase::IObjectCollectionInfo::MIT_LAST_OPERATION_TIME, QDateTime::currentDateTime());

						QWriteLocker writeLocker(&m_filesLock);

						SaveCollectionItem(collectionItem);

						writeLocker.unlock();

						ChangeSet changes(CF_OBJECT_DATA_CHANGED);
						changes.SetChangeInfo(CN_OBJECT_DATA_CHANGED, objectId);
						istd::CChangeNotifier changeNotifier(const_cast<CFileCollectionComp*>(this), &changes);

						tempDir.removeRecursively();
						return newRevision;
					}

					QFile(targetFilePath).remove();
				}
			}
			else{
				SendErrorMessage(0, QT_TR_NOOP(QStringLiteral("Target file '%1' could not be created").arg(targetFilePath)));
			}

			tempDir.removeRecursively();
		}
		else{
			SendErrorMessage(0, QT_TR_NOOP(QStringLiteral("Target folder '%1' could not be created").arg(tempPath)));
		}
	}
	else{
		SendErrorMessage(0, QT_TR_NOOP(QStringLiteral("Target folder '%1' could not be created").arg(revisionsPath)));
	}

	return -1;
}


bool CFileCollectionComp::RestoreRevision(
			imtbase::IObjectCollection&,
			const Id& objectId,
			int revision) const
{
	if (!m_compressorCompPtr.IsValid()){
		return false;
	}

	CFileCollectionItem fileItemInfo;
	if (!GetFileInfo(objectId, fileItemInfo)){
		return false;
	}

	RevisionsContents revisionsContents;
	if (LoadRevisionsContents(*this, objectId, revisionsContents)){
		if (revisionsContents.contains(revision)){
			QString revisionsPath = QFileInfo(fileItemInfo.GetFilePath()).path() + "/Revisions";
			QString revisionFilePath = revisionsPath + "/" + revisionsContents[revision].path;

			if (QFile(revisionFilePath).exists()){
				QString tempPath = CreateWorkingDir();
				QDir tempDir(tempPath);

				if (!tempPath.isEmpty()){
					if (m_compressorCompPtr->DecompressFolder(revisionFilePath, tempPath)){
						QString objectDataFilePath = tempPath + "/object.data";
						QFile objectDataFile(objectDataFilePath);
						if (objectDataFile.exists()){
							if (revisionsContents[revision].repositoryRevision != *m_revisionAttrPtr){
								RepositoryItemInfo repositoryItemInfo;
								repositoryItemInfo.SetRepositoryItemFilePath(IRepositoryItemInfo::RFT_DATA, objectDataFilePath);

								if (!TransformRepositoryItem(repositoryItemInfo, revisionsContents[revision].repositoryRevision, *m_revisionAttrPtr)){
									tempDir.removeRecursively();
									return false;
								}
							}

							QString fileFromCollectionPath = GetFile(objectId);
							QFile fileFromCollection(fileFromCollectionPath);
							if (fileFromCollection.exists()){
								QString newObjectDataFilePath = objectDataFilePath + "." + QFileInfo(fileFromCollection).suffix();
								fileFromCollection.remove();

								if (objectDataFile.rename(newObjectDataFilePath)){
									QWriteLocker writeLocker(&m_filesLock);

									int fileIndex = GetFileIndexById(objectId);
									if (fileIndex < 0){
										tempDir.removeRecursively();
										return false;
									}

									CFileCollectionItem& collectionItem = m_files[fileIndex];

									collectionItem.SetCollectionMetaInfo(imtbase::IObjectCollectionInfo::MIT_REVISION, revision);
									collectionItem.SetCollectionMetaInfo(imtbase::IObjectCollectionInfo::MIT_LAST_OPERATION_TIME, QDateTime::currentDateTime());

									writeLocker.unlock();

									ChangeSet changes(CF_OBJECT_DATA_CHANGED);
									changes.SetChangeInfo(CN_OBJECT_DATA_CHANGED, objectId);
									istd::CChangeNotifier changeNotifier(const_cast<CFileCollectionComp*>(this), &changes);

									bool result = const_cast<CFileCollectionComp*>(this)->UpdateFile(newObjectDataFilePath, objectId);
									tempDir.removeRecursively();
									return result;
								}
							}
						}
					}
					else{
						SendErrorMessage(0, QT_TR_NOOP(QStringLiteral("Revision '%1' could not be decompressed").arg(revisionFilePath)));
					}

					tempDir.removeRecursively();
				}
				else{
					SendErrorMessage(0, QT_TR_NOOP(QStringLiteral("Target folder '%1' could not be created").arg(tempPath)));
				}
			}
		}
	}

	return false;
}


bool CFileCollectionComp::ExportRevision(
			const imtbase::IObjectCollection& collection,
			const Id& objectId,
			int revision,
			const QString& filePath) const
{
	QString workingDirectoryPath;
	QString objectDataFilePath;
	if (!ExtractRevisionDataFile(collection, objectId, revision, workingDirectoryPath, objectDataFilePath)) {
		return false;
	}

	const bool exportSucceeded = istd::CSystem::FileCopy(objectDataFilePath, filePath);
	QDir(workingDirectoryPath).removeRecursively();
	return exportSucceeded;
}


bool CFileCollectionComp::GetRevisionData(
			const imtbase::IObjectCollection& collection,
			const Id& objectId,
			int revision,
			istd::IChangeableSharedPtr& dataPtr,
			idoc::MetaInfoPtr& dataMetaInfoPtr) const
{
	dataPtr.Reset();
	dataMetaInfoPtr.Reset();

	QString workingDirectoryPath;
	QString objectDataFilePath;
	if (!ExtractRevisionDataFile(collection, objectId, revision, workingDirectoryPath, objectDataFilePath)) {
		return false;
	}

	// A revision keeps the data as "object.data", but the persistence of the object chooses a file by its extension
	CFileCollectionItem fileItemInfo;
	const IFileObjectCollection* collectionPtr = dynamic_cast<const IFileObjectCollection*>(&collection);
	if ((collectionPtr != nullptr) && collectionPtr->GetFileInfo(objectId, fileItemInfo)){
		const QString typedFilePath = objectDataFilePath + QStringLiteral(".") + QFileInfo(fileItemInfo.GetFilePath()).suffix();
		if (QFile::rename(objectDataFilePath, typedFilePath)){
			objectDataFilePath = typedFilePath;
		}
	}

	dataPtr.FromUnique(CreateObjectFromFile(objectDataFilePath, collection.GetObjectTypeId(objectId)));
	QDir(workingDirectoryPath).removeRecursively();
	return dataPtr.IsValid();
}


bool CFileCollectionComp::ExtractRevisionDataFile(
			const imtbase::IObjectCollection& collection,
			const Id& objectId,
			int revision,
			QString& workingDirectoryPath,
			QString& objectDataFilePath) const
{
	workingDirectoryPath.clear();
	objectDataFilePath.clear();
	if (!m_compressorCompPtr.IsValid() || revision <= 0 || objectId.isEmpty()) {
		return false;
	}

	const IFileObjectCollection* collectionPtr = dynamic_cast<const IFileObjectCollection*>(&collection);
	if (collectionPtr == nullptr) {
		return false;
	}

	CFileCollectionItem fileItemInfo;
	if (!collectionPtr->GetFileInfo(objectId, fileItemInfo)) {
		return false;
	}

	RevisionsContents revisionsContents;
	if (!LoadRevisionsContents(*collectionPtr, objectId, revisionsContents) || !revisionsContents.contains(revision)) {
		return false;
	}

	const QString revisionFilePath =
		QFileInfo(fileItemInfo.GetFilePath()).path() + "/Revisions/" + revisionsContents[revision].path;
	if (!QFile::exists(revisionFilePath)) {
		return false;
	}

	workingDirectoryPath = CreateWorkingDir();
	if (workingDirectoryPath.isEmpty()) {
		SendErrorMessage(0, QT_TR_NOOP(QStringLiteral("Target folder '%1' could not be created").arg(workingDirectoryPath)));
		return false;
	}

	QDir workingDirectory(workingDirectoryPath);
	if (!m_compressorCompPtr->DecompressFolder(revisionFilePath, workingDirectoryPath)) {
		SendErrorMessage(0, QT_TR_NOOP(QStringLiteral("Revision '%1' could not be decompressed").arg(revisionFilePath)));
		workingDirectory.removeRecursively();
		workingDirectoryPath.clear();
		return false;
	}

	objectDataFilePath = workingDirectoryPath + "/object.data";
	if (!QFile::exists(objectDataFilePath)) {
		workingDirectory.removeRecursively();
		workingDirectoryPath.clear();
		objectDataFilePath.clear();
		return false;
	}

	if (revisionsContents[revision].repositoryRevision != *m_revisionAttrPtr) {
		RepositoryItemInfo repositoryItemInfo;
		repositoryItemInfo.SetRepositoryItemFilePath(IRepositoryItemInfo::RFT_DATA, objectDataFilePath);
		if (!TransformRepositoryItem(
				repositoryItemInfo, revisionsContents[revision].repositoryRevision, *m_revisionAttrPtr))
		{
			workingDirectory.removeRecursively();
			workingDirectoryPath.clear();
			objectDataFilePath.clear();
			return false;
		}
	}

	return true;
}


bool CFileCollectionComp::DeleteRevision(
			IObjectCollection& /*collection*/,
			const ICollectionInfo::Id& /*objectId*/,
			int /*revision*/) const
{
	Q_ASSERT_X(false, "Method not implemented", "CFileCollectionComp");
	return false;
}


// reimplemented (IFileCollectionInfo)

IFileCollectionInfo::FileCollectionLayout CFileCollectionComp::GetCollectionFileLayout() const
{
	return FCL_FOLDER;
}


// reimplemented (IObjectCollection)

const imtbase::IRevisionController* CFileCollectionComp::GetRevisionController() const
{
	return this;
}


bool CFileCollectionComp::RemoveElements(
			const Ids& elementIds,
			const imtbase::IOperationContext* /*operationContextPtr*/)
{
	if (elementIds.isEmpty()){
		SendErrorMessage(0, "Object-ID is empty. Unknown resource could not be removed");

		return false;
	}

	MultiElementNotifierInfo notifierInfo;

	QWriteLocker repositoryDataLocker(&m_filesLock);

	istd::IChangeable::ChangeSet changeSet(CF_REMOVED);
	changeSet.SetChangeInfo(CN_ELEMENTS_REMOVED, QVariant::fromValue(notifierInfo));
	istd::CChangeNotifier changeNotifier(this, &changeSet);
	istd::IChangeable::ChangeInfoMap changeInfoMap;

	for (const Id& elementId : elementIds){
		{
			QWriteLocker cacheLocker(&m_objectCacheLock);

			if (m_objectCache.contains(elementId)){
				m_objectCache.remove(elementId);
			}
		}

		int fileIndex = GetFileIndexById(elementId);
		if (fileIndex >= 0){
			// If the file was copied into the repository, remove also the file from repository folder:
			const CFileCollectionItem& itemToRemove = m_files[fileIndex];

			QFileInfo fileInfo(itemToRemove.GetFilePath());

			QString dataFilePath = GetDataItemFilePath(itemToRemove);
			QFile dataFile(dataFilePath);
			if (!dataFile.remove()){
				SendErrorMessage(0, QT_TR_NOOP(QStringLiteral("File '%1' could not be removed. Error status: %2").arg(dataFilePath, dataFile.errorString())));
			}

			QString metaDataFilePath = GetMetaInfoFilePath(itemToRemove);
			QFile metaDataFile(metaDataFilePath);
			if (!metaDataFile.remove()){
				SendErrorMessage(0, QT_TR_NOOP(QStringLiteral("File '%1' could not be removed. Error status: %2").arg(metaDataFilePath, metaDataFile.errorString())));
			}

			QString parentDirectory = fileInfo.absolutePath();

			if (!istd::CSystem::RemoveDirectory(parentDirectory)){
				SendErrorMessage(0, QT_TR_NOOP(QStringLiteral("Folder containing file '%1'could not be removed").arg(itemToRemove.GetFilePath())));
			}

			notifierInfo.elementIds << elementId;
			m_files.removeAt(fileIndex);
		}
		else{
			SendInfoMessage(0, QT_TR_NOOP(QStringLiteral("Resource '%1' doesn't exist").arg(elementId)));
		}
	}

	changeInfoMap.insert(CN_ELEMENTS_REMOVED, QVariant::fromValue(notifierInfo));
	changeSet.SetChangeInfoMap(changeInfoMap);

	repositoryDataLocker.unlock();

	return true;
}


bool CFileCollectionComp::RemoveElementSet(
			const iprm::IParamsSet* /*selectionParamsPtr*/,
			const imtbase::IOperationContext* /*operationContextPtr*/)
{
	return false;
}


// reimplemented (ICollectionInfo)

bool CFileCollectionComp::SetElementName(
			const Id& elementId,
			const QString& name,
			ilog::IMessageConsumer* /*logPtr*/)
{
	QWriteLocker locker(&m_filesLock);

	int fileIndex = GetFileIndexById(elementId);
	if (fileIndex >= 0){
		CFileCollectionItem& item = m_files[fileIndex];

		if (item.GetName() != name){
			int foundIndex = GetFileIndexByName(name);
			if (foundIndex >= 0){
				bool isSameResourceType = (m_files[fileIndex].GetTypeId() == m_files[foundIndex].GetTypeId());

				if (isSameResourceType){
					SendErrorMessage(0, QT_TR_NOOP(QStringLiteral("Resource with the name '%1' already exists").arg(name)));

					return false;
				}
			}

			ChangeSet changes(CF_ELEMENT_RENAMED);
			changes.SetChangeInfo(CN_ELEMENT_RENAMED, elementId);
			istd::CChangeNotifier changeNotifier(this, &changes);

			QFileInfo fileInfo(item.GetFilePath());
			QDir resourceDir = fileInfo.absoluteDir();

			QString resouceDirPath = resourceDir.absolutePath();
			QString targetFolderPath = resouceDirPath;

			QString fileName = fileInfo.fileName();

			QString newPhysicalName = name;
		#if _WIN32
			QString newFullName = name + "." + fileInfo.suffix();
			newPhysicalName = CalculateShortFileName(newFullName, QFileInfo(newFullName), "");
			newPhysicalName = QFileInfo(newPhysicalName).completeBaseName();
		#endif
			QString newFileName = newPhysicalName + "." + fileInfo.suffix();

			// Remove old data file:
			QString oldDataItemFilePath = GetDataItemFilePath(item);
			if (!QFile::remove(oldDataItemFilePath)){
				SendWarningMessage(0, QT_TR_NOOP(QStringLiteral("Data file '%1' could not be removed").arg(oldDataItemFilePath)));
			}

			// Rename meta info file:
			QString oldMetaInfoFilePath = GetMetaInfoFilePath(item);
			QFileInfo metaFileInfo(oldMetaInfoFilePath);
			if (metaFileInfo.exists()){
				QString newMetaInfoFilePath = metaFileInfo.absolutePath() + "/" + newFileName + "." + GetRepositoryInfo().metaInfoFileSuffix;

				if (!QFile::rename(oldMetaInfoFilePath, newMetaInfoFilePath)){
					SendWarningMessage(0, QT_TR_NOOP(QStringLiteral("Meta-info file '%1' could not be removed").arg(oldMetaInfoFilePath)));

					QFile::remove(oldMetaInfoFilePath);
				}
			}

			targetFolderPath = GetCollectionRootFolder();

			if (!item.GetTypeId().isEmpty()){
				Q_ASSERT(m_resourceTypesCompPtr.IsValid());

				if (m_resourceTypesCompPtr->GetOptionsCount() > 1){
					targetFolderPath += "/" + QString(item.GetTypeId().constData());
				}
			}

			targetFolderPath += "/" + newPhysicalName;

			if (!resourceDir.rename(resouceDirPath, targetFolderPath)){
				SendErrorMessage(0, QT_TR_NOOP(QStringLiteral("Resource path could not be renamed from '%1' into '%2'. Resource could not be renamed to '%3'").arg(resouceDirPath, targetFolderPath, name)));

				locker.unlock();

				return false;
			}

			QString newFileRepositoryPath = targetFolderPath + "/" + newFileName;
			QFile::rename(targetFolderPath + "/" + fileName, newFileRepositoryPath);

			item.SetObjectName(name);
			item.SetPathInRepository(newFileRepositoryPath);

			SaveCollectionItem(item);

			locker.unlock();

			return true;
		}

		return true;
	}

	SendErrorMessage(0, QT_TR_NOOP(QStringLiteral("Resource with the ID '%1' doesn't exist").arg(elementId.constData())));

	return false;
}


// reimplemented (ICollectionDataController)

bool CFileCollectionComp::ExportFile(
			const imtbase::IObjectCollection& /*collection*/,
			const Id& objectId,
			const QString& targetFilePath) const
{
	if (targetFilePath.isEmpty()){
		return false;
	}

	if (QFileInfo(targetFilePath).suffix() != "zip"){ // normal file save - taking the implementation of the base class
		return BaseClass::ExportFile(*this, objectId, targetFilePath);
	}

	CFileCollectionItem item;
	if (!GetFileInfo(objectId, item)){
		return false;
	}

	// Compressing and exporting the whole directory:
	if (!m_compressorCompPtr.IsValid() || !IsPathInsideRepository(item.GetFilePath())){
		return false;
	}

	QString objectPath = QFileInfo(item.GetFilePath()).path();

	return m_compressorCompPtr->CompressFolder(objectPath, targetFilePath, true);
}


QByteArray CFileCollectionComp::ImportFile(
			imtbase::IObjectCollection& /*collection*/,
			const QByteArray& typeId,
			const QString& sourceFilePath,
			const QString& objectName) const
{
	int repositoryRevision = *m_revisionAttrPtr;

	if (sourceFilePath.isEmpty()){
		return QByteArray();
	}

	if (QFileInfo(sourceFilePath).suffix() == "zip"){
		QString workingPath = CreateWorkingDir();
		QDir workingDir(workingPath);

		if (istd::CSystem::EnsurePathExists(workingPath)){
			if (m_compressorCompPtr->DecompressFolder(sourceFilePath, workingPath)){
				QString itemSuffix = GetRepositoryInfo().dataFileSuffix;
				workingDir.setFilter(QDir::Files);
				workingDir.setNameFilters({"*." + GetRepositoryInfo().dataFileSuffix});
				QStringList list = workingDir.entryList();
				if (!list.isEmpty()){
					QString itemFile = workingDir.filePath(list[0]);
					CFileCollectionItem collectionItem(GetCollectionRootFolder(), repositoryRevision);
					if (ReadItemFile(collectionItem, itemFile)){
						QString dataFile = workingDir.filePath(QFileInfo(collectionItem.GetFilePath()).fileName());
						if (QFile(dataFile).exists()){
							if (collectionItem.GetRepositoryRevision() != repositoryRevision){
								if (m_transformationStepsProviderCompPtr.IsValid()){
									RepositoryItemInfo itemInfo;
									itemInfo.SetRepositoryItemFilePath(IRepositoryItemInfo::RFT_INFO, itemFile);
									itemInfo.SetRepositoryItemFilePath(IRepositoryItemInfo::RFT_DATA, dataFile);

									if (!TransformRepositoryItem(itemInfo, collectionItem.GetRepositoryRevision(), repositoryRevision)){
										workingDir.removeRecursively();
										return QByteArray();
									}

									if (!ReadItemFile(collectionItem, itemFile)){
										workingDir.removeRecursively();
										return QByteArray();
									}
								}
							}

							QFileInfo dataFileInfo(dataFile);
							QFileInfo itemFileInfo(itemFile);

							QFile(dataFile + "." + GetRepositoryInfo().metaInfoFileSuffix).remove();

							QWriteLocker locker(&m_filesLock);

							QString targetDirPath = CalculateFolderPathInRepository(dataFile, dataFileInfo.completeBaseName(), typeId, nullptr);
							QString newObjectName = objectName.isEmpty() ? QDir(targetDirPath).dirName() : objectName;
							ResourceLocker(const_cast<CFileCollectionComp&>(*this), QByteArray(), newObjectName);

							locker.unlock();

							QString newDataFile = dataFileInfo.dir().path() + "/" + newObjectName + "." + dataFileInfo.suffix();
							QString newItemFile = newDataFile + "." + GetRepositoryInfo().dataFileSuffix;
							QString newMetaInfoFile = newDataFile + "." + GetRepositoryInfo().metaInfoFileSuffix;

							QFile(dataFile).rename(newDataFile);
							QFile(itemFile).rename(newItemFile);

							idoc::MetaInfoPtr metaInfoPtr = CreateItemMetaInfo(newDataFile, typeId);
							if (!metaInfoPtr.IsValid()){
								workingDir.removeRecursively();
								return QByteArray();
							}

							collectionItem.SetContentsMetaInfo(metaInfoPtr);
							SaveMetaInfo(*metaInfoPtr, newMetaInfoFile);

							collectionItem.SetObjectName(newObjectName);
							collectionItem.SetFileId(QUuid::createUuid().toByteArray(QUuid::WithoutBraces));
							collectionItem.SetPathInRepository(targetDirPath + QDir::separator() + QFileInfo(newDataFile).fileName());
							collectionItem.SetRepositoryRevision(repositoryRevision);

							collectionItem.SetCollectionMetaInfo(MIT_LAST_OPERATION_TIME, QDateTime::currentDateTime());
							collectionItem.SetCollectionMetaInfo(MIT_INSERTION_TIME, QDateTime::currentDateTime());

							QString savedPath = SaveCollectionItem(collectionItem, newItemFile);
							if (!savedPath.isEmpty()){
								if ((const_cast<CFileCollectionComp*>(this))->FinishInsertFileTransaction(workingPath, targetDirPath, collectionItem.GetFileId(), collectionItem)){
									QDir(workingPath).removeRecursively();

									return collectionItem.GetFileId();
								}
								else{
									SendErrorMessage(0, QT_TR_NOOP("File could not be inserted into the repository"));
								}
							}
							else{
								SendErrorMessage(0, QT_TR_NOOP(QStringLiteral("Item file '%1' could not be saved").arg(newItemFile)));
							}
						}
						else{
							SendErrorMessage(0, QT_TR_NOOP(QStringLiteral("Data file '%1' not found").arg(dataFile)));
						}
					}
					else{
						SendErrorMessage(0, QT_TR_NOOP(QStringLiteral("Unable read item file '%1'").arg(itemFile)));
					}
				}
				else{
					SendErrorMessage(0, QT_TR_NOOP(QStringLiteral("Item file not found in '%1'").arg(workingPath)));
				}
			}
			else{
				SendErrorMessage(0, QT_TR_NOOP(QStringLiteral("Unable to uncompress '%1'").arg(sourceFilePath)));
			}

			workingDir.removeRecursively();
		}
		else{
			SendErrorMessage(0, QT_TR_NOOP(QStringLiteral("Target folder '%1' could not be created").arg(workingPath)));
		}
	}
	else if (!IsPathInsideRepository(sourceFilePath)){
		istd::IChangeableUniquePtr dataObjectPtr = CreateObjectFromFile(sourceFilePath, typeId);
		if (dataObjectPtr.IsValid()){
			QByteArray objectId = (const_cast<CFileCollectionComp*>(this))->InsertFile(sourceFilePath, typeId, QFileInfo(sourceFilePath).completeBaseName());

			return objectId;
		}
	}

	return QByteArray();
}


// reimplemented (istd::IChangeable)

int CFileCollectionComp::GetSupportedOperations() const
{
	return SO_COPY | SO_RESET;
}


bool CFileCollectionComp::CopyFrom(const istd::IChangeable& object, CompatibilityMode /*mode*/)
{
	const CFileCollectionComp* sourcePtr = dynamic_cast<const CFileCollectionComp*>(&object);
	if (sourcePtr != nullptr){
		istd::CChangeNotifier changeNotifier(this);

		{
			QWriteLocker locker(&m_filesLock);

			m_files = sourcePtr->m_files;
		}

		return true;
	}

	return false;
}


bool CFileCollectionComp::ResetData(CompatibilityMode /*mode*/)
{
	if (!m_files.isEmpty()){
		istd::CChangeNotifier changeNotifier(this);

		m_files.clear();
	}

	return true;
}


// protected methods

bool CFileCollectionComp::LoadRevisionsContents(
			const IFileObjectCollection& collection,
			const QByteArray& objectId,
			RevisionsContents& revisionsContents) const
{
	CFileCollectionItem item;
	if (!GetFileInfo(objectId, item)){
		return false;
	}

	QString objectName = collection.GetElementInfo(objectId, EIT_NAME).toString();
	QString revisionsContentsPath = QFileInfo(item.GetFilePath()).path() + "/Revisions/contents.xml";

	ifile::CCompactXmlFileReadArchive archive(revisionsContentsPath, m_versionInfoCompPtr.GetPtr());
	return revisionsContents.Serialize(archive);
}


bool CFileCollectionComp::SaveRevisionsContents(
			const IFileObjectCollection& collection,
			const QByteArray& objectId,
			RevisionsContents& revisionsContents) const
{
	CFileCollectionItem item;
	if (!collection.GetFileInfo(objectId, item)){
		return false;
	}

	QString objectName = collection.GetElementInfo(objectId, EIT_NAME).toString();
	QString revisionsContentsPath = QFileInfo(item.GetFilePath()).path() + "/Revisions/contents.xml";

	ifile::CCompactXmlFileWriteArchive archive(revisionsContentsPath, m_versionInfoCompPtr.GetPtr());
	return revisionsContents.Serialize(archive);
}


bool CFileCollectionComp::UpdateRepositoryFormat()
{
	int currentRevision = 0;
	int targetRevision = *m_revisionAttrPtr;
	QString revisionFilePath;

	QString path = GetCollectionRootFolder();
	if (!path.isEmpty()){
		if (!istd::CSystem::EnsurePathExists(path)){
			SendCriticalMessage(0, QT_TR_NOOP(QStringLiteral("Root folder for the file collection could not be created in '%1'").arg(path)));
		}

		revisionFilePath = path + "/Revision";

		if (!QFileInfo(revisionFilePath).exists()){
			QFile revisionFile(revisionFilePath);
			QTextStream textStream(&revisionFile);

			if (revisionFile.open(QIODevice::Text | QIODevice::ReadWrite)){
				textStream << currentRevision;

				revisionFile.close();
			}
		}
		else{
			QFile revisionFile(revisionFilePath);
			QTextStream textStream(&revisionFile);

			if (revisionFile.open(QIODevice::Text | QIODevice::ReadWrite)){
				textStream >> currentRevision;

				revisionFile.close();
			}
		}
	}

	if (targetRevision != currentRevision){
		if (m_transformationControllerCompPtr.IsValid()){
			bool retVal = m_transformationControllerCompPtr->TransformRepository(*this, currentRevision, targetRevision);
			if (retVal){
				QFile revisionFile(revisionFilePath);
				QTextStream textStream(&revisionFile);

				if (revisionFile.open(QIODevice::Text | QIODevice::ReadWrite)){
					textStream << targetRevision;

					revisionFile.close();

					return true;
				}
			}
		}
	}

	return false;
}


bool CFileCollectionComp::TransformRepositoryItem(
			const RepositoryItemInfo& repositoryItemInfo,
			int fromRepositoryRevision,
			int toRepositoryRevision) const
{
	if (m_transformationStepsProviderCompPtr.IsValid()){
		IRepositoryFileTransformationStepsProvider::TransformationSteps steps =
					m_transformationStepsProviderCompPtr->GetTransformationSteps(fromRepositoryRevision, toRepositoryRevision);

		if (steps.isEmpty()){
			return false;
		}

		for (const IRepositoryFileTransformationStepsProvider::TransformationStep& step : steps){
			if (!step.transformationPtr->TransformFile(repositoryItemInfo, step.from, step.to)){
				return false;
			}
		}
	}

	return true;
}


// reimplemented (CFileCollectionCompBase)

QString CFileCollectionComp::CalculateFolderPathInRepository(
			const QString& localFilePath,
			const QString& objectName,
			const QByteArray& typeId,
			ilog::IMessageConsumer* messageConsumerPtr) const
{
	QFileInfo inputFileInfo(localFilePath);
	if (!inputFileInfo.isFile()){
		SendErrorMessage(0, QT_TR_NOOP(QStringLiteral("Path '%1' is not a valid path to an existing file").arg(localFilePath)));

		return QString();
	}

	QString targetDirPath = inputFileInfo.absoluteDir().absolutePath();

	QString repositoryDirPath = GetCollectionRootFolder();
	if (repositoryDirPath.isEmpty()){
		return QString();
	}

	targetDirPath = repositoryDirPath;

	// If object-ID is non empty, create subfolder for this:
	if (!typeId.isEmpty()){
		Q_ASSERT(m_resourceTypesCompPtr.IsValid());

		if (m_resourceTypesCompPtr->GetOptionsCount() > 1){
			targetDirPath += QStringLiteral("/") + typeId.constData();
		}
	}

	QString subfolderName = objectName;
#ifdef Q_OS_WIN
	if (inputFileInfo.fileName() == objectName){
		subfolderName = inputFileInfo.completeBaseName();
	}
#endif
	targetDirPath += QStringLiteral("/") + subfolderName;

	int count = 0;
	QString newDirPath = targetDirPath;
	while (QFileInfo::exists(newDirPath)){
		newDirPath = QStringLiteral("%1 - %2").arg(targetDirPath).arg(++count);
	}

	if (newDirPath != targetDirPath){
		QString warning = QT_TR_NOOP(QStringLiteral("Input file name %1 renamed to %2").arg(QDir(targetDirPath).dirName(), QDir(newDirPath).dirName()));

		SendWarningMessage(0, warning);

		if (messageConsumerPtr != nullptr){
			messageConsumerPtr->AddMessage(ilog::IMessageConsumer::MessagePtr(new ilog::CMessage(istd::IInformationProvider::IC_WARNING, 0, warning, "File Collection")));
		}
	}

	targetDirPath = newDirPath;

	return targetDirPath;
}


QString CFileCollectionComp::CalculateTargetFilePath(
			const QString& filePath,
			const QString& objectName,
			const QByteArray& typeId) const
{
	ilog::IMessageConsumer* logPtr = GetLogPtr();

	if (QFile(filePath).exists()){
		QString targetFolderPath = CalculateFolderPathInRepository(filePath, objectName, typeId, logPtr);
		if (!targetFolderPath.isEmpty()){
			return CalculateTargetFilePath(targetFolderPath, filePath);
		}
		else{
			SendErrorMessage(0, QT_TR_NOOP(QStringLiteral("Collection folder for the input file '%1' could not be calculated").arg(filePath)));
		}
	}
	else{
		SendErrorMessage(0, QT_TR_NOOP(QStringLiteral("Input file '%1' doesn't exist").arg(filePath)));
	}

	return QString();
}


QString CFileCollectionComp::CalculateTargetFilePath(
			const QString& targetFolderPath,
			const QString& localFilePath) const
{
	QFileInfo inputFileInfo(localFilePath);

	QString targetFilePath;

	Q_ASSERT(inputFileInfo.fileName().size() <= 255); // would be an invalid filename!

	QString targetFileName = inputFileInfo.fileName();
	QString dirName = QDir(targetFolderPath).dirName();
	if (!dirName.isEmpty() && (dirName != ".")){
		targetFileName = dirName + "." + inputFileInfo.suffix();
	}

#ifdef Q_OS_WIN
	targetFileName = CalculateShortFileName(targetFileName, inputFileInfo, "");
#endif
	targetFilePath = targetFolderPath + QStringLiteral("/") + targetFileName;

	return targetFilePath;
}


// reimplemented (icomp::CComponentBase)

void CFileCollectionComp::OnComponentCreated()
{
	BaseClass::OnComponentCreated();

	if (UpdateRepositoryFormat()){
		ReadRepositoryItems();

		const imtbase::IRevisionController* revisionControllerPtr = GetRevisionController();
		if (revisionControllerPtr != nullptr){
			imtbase::ICollectionInfo::Ids ids = GetElementIds();
			for (const QByteArray& id : ids){
				revisionControllerPtr->BackupRevision(*this, id, tr("Revision number updated to %1").arg(*m_revisionAttrPtr));
			}
		}
	}
	else{
		if (*m_asynchronousReadingAttrPtr){
			StartRepositoryLoader();
		}
		else{
			ReadRepositoryItems();
		}
	}
}


void CFileCollectionComp::OnComponentDestroyed()
{
	BaseClass::OnComponentDestroyed();
}


// reimplemented (imtbase::ICollectionInfo)

int CFileCollectionCompBase::RepositoryItemInfoProvider::GetElementsCount(
			const iprm::IParamsSet* /*selectionParamPtr*/,
			ilog::IMessageConsumer* /*logPtr*/) const
{
	QReadLocker locker(&m_lock);

	return m_repositoryItems.count();
}


imtbase::ICollectionInfo::Ids CFileCollectionComp::RepositoryItemInfoProvider::GetElementIds(
			int offset,
			int count,
			const iprm::IParamsSet* /*selectionParamsPtr*/,
			ilog::IMessageConsumer* /*logPtr*/) const
{
	QReadLocker locker(&m_lock);

	imtbase::ICollectionInfo::Ids ids;

	Q_ASSERT(offset >= 0);

	int elementsCount = count >= 0 ? qMin(count, m_repositoryItems.count()) : m_repositoryItems.count();

	for (int i = offset; i < elementsCount; ++i){
		ids.append(m_repositoryItems[i].id);
	}

	return ids;
}


bool CFileCollectionCompBase::RepositoryItemInfoProvider::GetSubsetInfo(
			imtbase::ICollectionInfo& /*subsetInfo*/,
			int /*offset*/,
			int /*count*/,
			const iprm::IParamsSet* /*selectionParamsPtr*/,
			ilog::IMessageConsumer* /*logPtr*/) const
{
	return false;
}


QVariant CFileCollectionComp::RepositoryItemInfoProvider::GetElementInfo(
			const QByteArray& /*elementId*/,
			int /*infoType*/,
			ilog::IMessageConsumer* /*logPtr*/) const
{
	return QVariant();
}


idoc::MetaInfoPtr CFileCollectionCompBase::RepositoryItemInfoProvider::GetElementMetaInfo(
			const Id& /*elementId*/,
			ilog::IMessageConsumer* /*logPtr*/) const
{
	return idoc::MetaInfoPtr();
}


bool CFileCollectionCompBase::RepositoryItemInfoProvider::SetElementName(
			const Id& /*elementId*/,
			const QString& /*name*/,
			ilog::IMessageConsumer* /*logPtr*/)
{
	return false;
}


bool CFileCollectionCompBase::RepositoryItemInfoProvider::SetElementDescription(
			const Id& /*elementId*/,
			const QString& /*description*/,
			ilog::IMessageConsumer* /*logPtr*/)
{
	return false;
}


bool CFileCollectionCompBase::RepositoryItemInfoProvider::SetElementEnabled(
			const Id& /*elementId*/,
			bool /*isEnabled*/,
			ilog::IMessageConsumer* /*logPtr*/)
{
	return false;
}


// public methods of embedded class RevisionArchiveContents

// reimplement (iser::ISerializable)

bool CFileCollectionComp::RevisionsContents::Serialize(iser::IArchive& archive)
{
	int revisionCount = count();

	if (!archive.IsStoring()){
		revisionCount = 0;

		clear();
	}

	static iser::CArchiveTag revisionListTag("RevisionList", "List of revisions", iser::CArchiveTag::TT_MULTIPLE);
	static iser::CArchiveTag revisionItemTag("RevisionItem", "Revision item", iser::CArchiveTag::TT_GROUP, &revisionListTag);

	bool retVal = true;

	retVal = retVal && archive.BeginMultiTag(revisionListTag, revisionItemTag, revisionCount);

	QList<int> keysList(keys());

	for (int i = 0; i < revisionCount; i++){
		RevisionsContentsItem revisionsContentsItem;

		if (archive.IsStoring()){
			revisionsContentsItem = value(keysList[i]);
		}

		retVal = retVal && archive.BeginTag(revisionItemTag);

		static iser::CArchiveTag revisionTag("Revision", "File revision");
		retVal = retVal && archive.BeginTag(revisionTag);
		retVal = retVal && archive.Process(revisionsContentsItem.revision);
		retVal = retVal && archive.EndTag(revisionTag);

		static iser::CArchiveTag timestampTag("Timestamp", "Revision timestamp");
		retVal = retVal && archive.BeginTag(timestampTag);
		retVal = retVal && iser::CPrimitiveTypesSerializer::SerializeDateTime(archive, revisionsContentsItem.timestamp);
		retVal = retVal && archive.EndTag(timestampTag);

		static iser::CArchiveTag userTag("User", "User");
		retVal = retVal && archive.BeginTag(userTag);
		retVal = retVal && archive.Process(revisionsContentsItem.user);
		retVal = retVal && archive.EndTag(userTag);

		static iser::CArchiveTag commentTag("Comment", "Comment");
		retVal = retVal && archive.BeginTag(commentTag);
		retVal = retVal && archive.Process(revisionsContentsItem.comment);
		retVal = retVal && archive.EndTag(commentTag);

		quint32 imtCoreVersion = 0xffffffff;
		bool imtCoreVersionExists = archive.GetVersionInfo().GetVersionNumber(imtcore::VI_IMTCORE, imtCoreVersion);
		if ((archive.IsStoring() || imtCoreVersionExists) && (imtCoreVersion >= 2776)){
			static iser::CArchiveTag repositoryRevisionTag("RepositoryRevision", "RepositoryRevision");
			retVal = retVal && archive.BeginTag(repositoryRevisionTag);
			retVal = retVal && archive.Process(revisionsContentsItem.repositoryRevision);
			retVal = retVal && archive.EndTag(repositoryRevisionTag);
		}

		static iser::CArchiveTag repositoryFileNameTag("Path", "Path");
		retVal = retVal && archive.BeginTag(repositoryFileNameTag);
		retVal = retVal && archive.Process(revisionsContentsItem.path);
		retVal = retVal && archive.EndTag(repositoryFileNameTag);

		static iser::CArchiveTag appVersionTag("AppVersion", "AppVersion");
		if (!archive.IsStoring()){
			bool isOk = archive.BeginTag(appVersionTag);
			if (isOk){
				retVal = retVal && archive.Process(revisionsContentsItem.softwareVersion);
				retVal = retVal && archive.EndTag(appVersionTag);
			}
			else{
				revisionsContentsItem.softwareVersion = "";
			}
		}
		else{
			retVal = retVal && archive.BeginTag(appVersionTag);
			retVal = retVal && archive.Process(revisionsContentsItem.softwareVersion);
			retVal = retVal && archive.EndTag(appVersionTag);
		}

		if (retVal && !archive.IsStoring()){
			insert(revisionsContentsItem.revision, revisionsContentsItem);
		}

		retVal = retVal && archive.EndTag(revisionItemTag);
	}

	retVal = retVal && archive.EndTag(revisionListTag);

	return retVal;
}


} // namespace imtrepo


