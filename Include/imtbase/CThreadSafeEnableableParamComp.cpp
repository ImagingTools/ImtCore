// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtbase/CThreadSafeEnableableParamComp.h>


// Qt includes
#include <QtCore/QMutexLocker>


namespace imtbase
{


// public methods

// reimplemented (iprm::IEnableableParam)

bool CThreadSafeEnableableParamComp::IsEnabled() const
{
	QMutexLocker locker(&m_mutex);

	return BaseClass::IsEnabled();
}


bool CThreadSafeEnableableParamComp::SetEnabled(bool isEnabled)
{
	QMutexLocker locker(&m_mutex);

	return BaseClass::SetEnabled(isEnabled);
}


// reimplemented (iser::ISerializable)

bool CThreadSafeEnableableParamComp::Serialize(iser::IArchive& archive)
{
	QMutexLocker locker(&m_mutex);

	return BaseClass::Serialize(archive);
}


// reimplemented (istd::IChangeable)

bool CThreadSafeEnableableParamComp::CopyFrom(const istd::IChangeable& object, CompatibilityMode mode)
{
	QMutexLocker locker(&m_mutex);

	return BaseClass::CopyFrom(object, mode);
}


istd::IChangeableUniquePtr CThreadSafeEnableableParamComp::CloneMe(CompatibilityMode mode) const
{
	QMutexLocker locker(&m_mutex);

	return BaseClass::CloneMe(mode);
}


} // namespace imtbase


