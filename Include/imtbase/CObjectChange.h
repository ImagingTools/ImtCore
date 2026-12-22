// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ImtCore includes
#include <imtbase/IObjectChange.h>


namespace imtbase
{


/**
	Standard implementation of \ref IObjectChange.

	The values and the difference are stored with their factory ID, each in a data block of its own with its own
	version information. When the entry is read, the object factory creates them again. An object that the factory
	does not know, or whose data cannot be read, becomes a \ref CUnknownObject (a difference:
	\ref CUnknownObjectDifference) and is written back unchanged.

	The values and the difference must not be changed after they were set: copies of the entry share them.

	\sa CObjectChangeFactory
	\ingroup Collection
*/
class CObjectChange: virtual public IObjectChange
{
public:
	/**
		\param factoryPtr	Factory of the values and differences, needed for reading only. It is not owned and must
							exist as long as the entry is read.
	*/
	explicit CObjectChange(const iser::IObjectFactory* factoryPtr = nullptr);

	void SetObjectFactory(const iser::IObjectFactory* factoryPtr);

	void SetChangeTypeId(const QByteArray& changeTypeId);
	void SetKey(const QByteArray& key);
	void SetKeyName(const QString& keyName);

	/**
		Set the value before the change, or an invalid pointer if there was none.
		The entry can be stored only if the value has a factory ID.
	*/
	void SetOldValue(iser::IObjectUniquePtr valuePtr);

	/**
		Set the value after the change, or an invalid pointer if there is none any more.
		The entry can be stored only if the value has a factory ID.
	*/
	void SetNewValue(iser::IObjectUniquePtr valuePtr);

	/**
		Set the difference between the values, or an invalid pointer if it is not stored.
		The entry can be stored only if the difference has a factory ID.
	*/
	void SetDifference(IObjectDifferenceUniquePtr differencePtr);

	// reimplemented (imtbase::IObjectChange)
	virtual QByteArray GetChangeTypeId() const override;
	virtual QByteArray GetKey() const override;
	virtual QString GetKeyName() const override;
	virtual const iser::IObject* GetOldValue() const override;
	virtual const iser::IObject* GetNewValue() const override;
	virtual const IObjectDifference* GetDifference() const override;

	// reimplemented (iser::IObject)
	virtual QByteArray GetFactoryId() const override;

	// reimplemented (iser::ISerializable)
	virtual bool Serialize(iser::IArchive& archive) override;

	// reimplemented (istd::IChangeable)
	virtual int GetSupportedOperations() const override;
	virtual bool CopyFrom(const IChangeable& object, CompatibilityMode mode = CM_WITHOUT_REFS) override;
	virtual istd::IChangeableUniquePtr CloneMe(CompatibilityMode mode = CM_WITHOUT_REFS) const override;
	virtual bool ResetData(CompatibilityMode mode = CM_WITHOUT_REFS) override;

	// static methods
	static QByteArray GetTypeName();

private:
	typedef istd::TSharedInterfacePtr<IObjectDifference> DifferencePtr;

	const iser::IObjectFactory* m_factoryPtr;

	QByteArray m_changeTypeId;
	QByteArray m_key;
	QString m_keyName;
	iser::IObjectSharedPtr m_oldValuePtr;
	iser::IObjectSharedPtr m_newValuePtr;
	DifferencePtr m_differencePtr;
};


} // namespace imtbase


