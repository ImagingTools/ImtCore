// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QList>

// ImtCore includes
#include <imtbase/ICompositeDifference.h>
#include <imtbase/CObjectChange.h>


namespace imtbase
{


/**
	Standard implementation of \ref ICompositeDifference: a list of \ref CObjectChange entries.

	\sa CObjectChangeFactory
	\ingroup Collection
*/
class CCompositeDifference: virtual public ICompositeDifference
{
public:
	/**
		\param factoryPtr	Factory of the values and differences of the entries, see \ref CObjectChange. An entry sets
							its own factory for the composite differences it reads.
	*/
	explicit CCompositeDifference(const iser::IObjectFactory* factoryPtr = nullptr);

	void SetObjectFactory(const iser::IObjectFactory* factoryPtr);

	/**
		Add a copy of the change \a change.
		\return \c false if the change cannot be copied (see \ref CObjectChange::CopyFrom); nothing is added then.
	*/
	bool AddChange(const IObjectChange& change);

	// reimplemented (imtbase::ICompositeDifference)
	virtual int GetChangesCount() const override;
	virtual const IObjectChange* GetChange(int index) const override;

	// reimplemented (imtbase::IObjectDifference)
	virtual bool HasDifferences() const override;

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
	typedef istd::TSharedInterfacePtr<CObjectChange> ChangePtr;
	typedef QList<ChangePtr> Changes;

	bool AppendCopy(const IObjectChange& change, Changes& changes) const;

	const iser::IObjectFactory* m_factoryPtr;

	Changes m_changes;
};


} // namespace imtbase


