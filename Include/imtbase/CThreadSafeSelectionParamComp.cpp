// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtbase/CThreadSafeSelectionParamComp.h>


// Qt includes
#include <QtCore/QMutexLocker>


namespace imtbase
{


// public methods

// reimplemented (iprm::ISelectionParam)

int CThreadSafeSelectionParamComp::GetSelectedOptionIndex() const
{
	QMutexLocker locker(&m_mutex);

	return BaseClass::GetSelectedOptionIndex();
}


bool CThreadSafeSelectionParamComp::SetSelectedOptionIndex(int index)
{
	QMutexLocker locker(&m_mutex);

	return BaseClass::SetSelectedOptionIndex(index);
}


// reimplemented (iser::ISerializable)

bool CThreadSafeSelectionParamComp::Serialize(iser::IArchive& archive)
{
	QMutexLocker locker(&m_mutex);

	return BaseClass::Serialize(archive);
}


// reimplemented (istd::IChangeable)

bool CThreadSafeSelectionParamComp::CopyFrom(const istd::IChangeable& object, CompatibilityMode mode)
{
	QMutexLocker locker(&m_mutex);

	return BaseClass::CopyFrom(object, mode);
}


istd::IChangeableUniquePtr CThreadSafeSelectionParamComp::CloneMe(CompatibilityMode mode) const
{
	QMutexLocker locker(&m_mutex);

	return BaseClass::CloneMe(mode);
}


} // namespace imtbase
