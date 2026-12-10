// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtbase/CThreadSafeTextParamComp.h>


// Qt includes
#include <QtCore/QMutexLocker>


namespace imtbase
{


// public methods

// reimplemented (iprm::ITextParam)

QString CThreadSafeTextParamComp::GetText() const
{
	QMutexLocker locker(&m_mutex);

	return BaseClass::GetText();
}


void CThreadSafeTextParamComp::SetText(const QString& text)
{
	QMutexLocker locker(&m_mutex);

	BaseClass::SetText(text);
}


// reimplemented (iser::ISerializable)

bool CThreadSafeTextParamComp::Serialize(iser::IArchive& archive)
{
	QMutexLocker locker(&m_mutex);

	return BaseClass::Serialize(archive);
}


// reimplemented (istd::IChangeable)

bool CThreadSafeTextParamComp::CopyFrom(const istd::IChangeable& object, CompatibilityMode mode)
{
	QMutexLocker locker(&m_mutex);

	return BaseClass::CopyFrom(object, mode);
}


bool CThreadSafeTextParamComp::IsEqual(const istd::IChangeable& object) const
{
	QMutexLocker locker(&m_mutex);

	return BaseClass::IsEqual(object);
}


istd::IChangeableUniquePtr CThreadSafeTextParamComp::CloneMe(CompatibilityMode mode) const
{
	QMutexLocker locker(&m_mutex);

	return BaseClass::CloneMe(mode);
}


bool CThreadSafeTextParamComp::ResetData(CompatibilityMode mode)
{
	QMutexLocker locker(&m_mutex);

	return BaseClass::ResetData(mode);
}


} // namespace imtbase


