// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ImtCore includes
#include <imtbase/IRevisionObjectLink.h>


namespace imtbase
{


/**
	Standard implementation of \ref IRevisionObjectLink.

	The collection is not stored with the link: the reader sets it, usually with \ref CObjectChangeFactory.

	\ingroup Collection
*/
class CRevisionObjectLink: virtual public IRevisionObjectLink
{
public:
	CRevisionObjectLink();

	/**
		Set the collection of the linked object. It is not owned and must exist as long as the link is used.
	*/
	void SetCollectionPtr(const imtbase::IObjectCollection* collectionPtr);
	void SetRevision(qlonglong revision);
	void SetValuePath(const QByteArrayList& valuePath);
	void SetLinkedTypeId(const QByteArray& linkedTypeId);

	// reimplemented (imtbase::IRevisionObjectLink)
	virtual qlonglong GetRevision() const override;
	virtual QByteArrayList GetValuePath() const override;
	virtual QByteArray GetLinkedTypeId() const override;
	virtual bool GetRevisionObject(imtbase::IObjectCollection::DataPtr& objectPtr) const override;

	// reimplemented (imtbase::ICollectionObjectLink)
	virtual const imtbase::IObjectCollection* GetCollection() const override;

	// reimplemented (imtbase::IIdentifiable)
	virtual QByteArray GetObjectUuid() const override;
	virtual bool SetObjectUuid(const QByteArray& objectUuid) override;

	// reimplemented (iser::IObject)
	virtual QByteArray GetFactoryId() const override;

	// reimplemented (iser::ISerializable)
	virtual bool Serialize(iser::IArchive& archive) override;

	// reimplemented (istd::IChangeable)
	virtual int GetSupportedOperations() const override;
	virtual bool CopyFrom(const IChangeable& object, CompatibilityMode mode = CM_WITHOUT_REFS) override;
	virtual bool IsEqual(const IChangeable& object) const override;
	virtual istd::IChangeableUniquePtr CloneMe(CompatibilityMode mode = CM_WITHOUT_REFS) const override;
	virtual bool ResetData(CompatibilityMode mode = CM_WITHOUT_REFS) override;

	// static methods
	static QByteArray GetTypeName();

private:
	const imtbase::IObjectCollection* m_collectionPtr;

	QByteArray m_objectUuid;
	qlonglong m_revision;
	QByteArrayList m_valuePath;
	QByteArray m_linkedTypeId;
};


} // namespace imtbase


