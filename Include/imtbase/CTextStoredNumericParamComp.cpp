// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtbase/CTextStoredNumericParamComp.h>


// Qt includes
#include <QtCore/QMutexLocker>

// ACF includes
#include <istd/CChangeNotifier.h>
#include <iser/IArchive.h>
#include <iser/CArchiveTag.h>

// ACF-Solutions includes
#include <imath/IUnitInfo.h>
#include <imeas/INumericConstraints.h>


namespace imtbase
{


// public methods

// reimplemented (imeas::INumericValue)

imath::CVarVector CTextStoredNumericParamComp::GetComponentValue(ValueTypeId valueTypeId) const
{
	QMutexLocker locker(&m_mutex);

	return BaseClass::GetComponentValue(valueTypeId);
}


imath::CVarVector CTextStoredNumericParamComp::GetValues() const
{
	QMutexLocker locker(&m_mutex);

	return BaseClass::GetValues();
}


bool CTextStoredNumericParamComp::SetValues(const imath::CVarVector& values)
{
	QMutexLocker locker(&m_mutex);

	return BaseClass::SetValues(values);
}


// reimplemented (iser::ISerializable)

bool CTextStoredNumericParamComp::Serialize(iser::IArchive& archive)
{
	QMutexLocker locker(&m_mutex);

	static iser::CArchiveTag textTag("Text", "Text", iser::CArchiveTag::TT_LEAF);

	QString text;
	if (archive.IsStoring() && (m_values.GetElementsCount() > 0)){
		text = QString::number(m_values[0], 'g', 15);
	}

	bool retVal = archive.BeginTag(textTag);
	retVal = retVal && archive.Process(text);
	retVal = retVal && archive.EndTag(textTag);

	if (!retVal || archive.IsStoring()){
		return retVal;
	}

	// a text that is not a number keeps the default value instead of failing the whole settings file
	bool isNumber = false;
	double value = text.trimmed().toDouble(&isNumber);
	if (!isNumber){
		return true;
	}

	const imeas::INumericConstraints* constraintsPtr = GetNumericConstraints();
	const imath::IUnitInfo* unitInfoPtr = (constraintsPtr != nullptr) ? constraintsPtr->GetNumericValueUnitInfo(0) : nullptr;
	if ((unitInfoPtr != nullptr) && unitInfoPtr->GetValueRange().IsValid()){
		value = unitInfoPtr->GetValueRange().GetClipped(value);
	}

	istd::CChangeNotifier notifier(this);
	Q_UNUSED(notifier);

	if (m_values.GetElementsCount() < 1){
		m_values.SetElementsCount(1, 0);
	}

	m_values[0] = value;

	return true;
}


// reimplemented (istd::IChangeable)

bool CTextStoredNumericParamComp::CopyFrom(const istd::IChangeable& object, CompatibilityMode mode)
{
	QMutexLocker locker(&m_mutex);

	return BaseClass::CopyFrom(object, mode);
}


// protected methods

// reimplemented (imod::CSingleModelObserverBase)

void CTextStoredNumericParamComp::OnUpdate(const istd::IChangeable::ChangeSet& changeSet)
{
	QMutexLocker locker(&m_mutex);

	BaseClass::OnUpdate(changeSet);
}


} // namespace imtbase


