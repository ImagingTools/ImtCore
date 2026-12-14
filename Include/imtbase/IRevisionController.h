// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QDateTime>

// ACF includes
#include <idoc/IDocumentMetaInfo.h>
#include <istd/IChangeable.h>
#include <istd/IPolymorphic.h>

// ImtCore includes
#include <imtbase/ICollectionInfo.h>


namespace imtbase
{


class IObjectCollection;


/**
	Common interface for management revisions of the objects and the whole object collection.
	\ingroup Collection
*/
class IRevisionController: virtual public istd::IPolymorphic
{
public:
	struct RevisionInfo
	{
		RevisionInfo()
			:revision(0),
			isRevisionAvailable(false),
			isDataAvailable(false)
		{
		}

		qlonglong revision;
		QDateTime timestamp;
		QString user;
		QString comment;
		QString softwareVersion;

		/**
			Changelog of the revision: the changes of the operation that created it, as JSON.
			Empty if the revision has no stored changes. Read it with imtbase::COperationChanges::FromJson.
		*/
		QByteArray changes;

		/**
			State of the revision as the backend defines it. Database collections set it for the active
			revision only; file collections set it when the revision package exists.
			Do not use it to decide whether the revision's data can be loaded: see isDataAvailable.
		*/
		bool isRevisionAvailable;

		/**
			True if the data of the revision is stored and can be loaded with GetRevisionData
			(and so exported), whether or not the revision is the active one.
		*/
		bool isDataAvailable;
	};

	typedef QVector<RevisionInfo> RevisionInfoList;

	/**
		Get list of revisions available for restore for a given data object in the collection.
	*/
	virtual RevisionInfoList GetRevisionInfoList(
				const IObjectCollection& collection,
				const ICollectionInfo::Id& objectId) const = 0;

	/**
		Create backup of the given object in the collection.
		\return Revision of the saved object if the operation was successfull, or a negative value otherwise.
	*/
	virtual int BackupRevision(
				const IObjectCollection& collection,
				const ICollectionInfo::Id& objectId,
				const QString& userComment = QString()) const = 0;

	/**
		Restore the data of an object in the collection from a given revision.
	*/
	virtual bool RestoreRevision(
				IObjectCollection& collection,
				const ICollectionInfo::Id& objectId,
				int revision) const = 0;

	/**
		Exporting object data of a given revision from a collection to a file
	*/
	virtual bool ExportRevision(
				const IObjectCollection& collection,
				const ICollectionInfo::Id& objectId,
				int revision,
				const QString& filePath) const = 0;

	/**
		Load a stored revision without changing the collection; outputs reset on failure and meta info is invalid if unavailable.
	*/
	virtual bool GetRevisionData(
				const IObjectCollection& collection,
				const ICollectionInfo::Id& objectId,
				int revision,
				istd::IChangeableSharedPtr& dataPtr,
				idoc::MetaInfoPtr& dataMetaInfoPtr) const = 0;

	/**
		Deleting object data of a given revision from a collection
	*/
	virtual bool DeleteRevision(
				IObjectCollection& collection,
				const ICollectionInfo::Id& objectId,
				int revision) const = 0;
};


} // namespace imtbase


