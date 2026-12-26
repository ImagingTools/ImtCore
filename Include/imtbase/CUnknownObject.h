// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ACF includes
#include <iser/IObject.h>


namespace imtbase
{


/**
	Placeholder of a stored object that cannot be created again: its type is not known to the reader or its data
	cannot be read.

	It keeps the type and the stored data, so the entry that holds it stays readable, and \ref CObjectChange
	writes the data back unchanged. The factory ID is the ID of the stored type, not of this class.

	\sa CObjectChange, CUnknownObjectDifference
	\ingroup Collection
*/
class CUnknownObject: virtual public iser::IObject
{
public:
	CUnknownObject(const QByteArray& typeId, const QByteArray& data);

	/**
		Data of the object as it was stored by \ref CObjectChange.
	*/
	const QByteArray& GetStoredData() const;

	// reimplemented (iser::IObject)
	virtual QByteArray GetFactoryId() const override;

	// reimplemented (iser::ISerializable)
	/**
		Always fails: only \ref CObjectChange can write the stored data back.
	*/
	virtual bool Serialize(iser::IArchive& archive) override;

private:
	QByteArray m_typeId;
	QByteArray m_data;
};


} // namespace imtbase


