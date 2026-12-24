// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtsettings/CScriptedNumericParamComp.h>


// Qt includes
#include <QtCore/QJsonObject>

// ACF includes
#include <imath/CFixedPointManip.h>
#include <imath/CGeneralUnitInfo.h>
#include <iser/CArchiveTag.h>
#include <iser/IArchive.h>


namespace imtsettings
{


namespace
{


// Integer values of the GUI (ConstrainedIntegerParam): no decimals
const imath::CFixedPointManip s_integerManip(0);


} // namespace


// public methods

// reimplemented (imeas::INumericValue)

bool CScriptedNumericParamComp::IsValueTypeSupported(ValueTypeId valueTypeId) const
{
	return valueTypeId == VTI_AUTO;
}


const imeas::INumericConstraints* CScriptedNumericParamComp::GetNumericConstraints() const
{
	EnsureConstraints();

	QMutexLocker locker(&m_constraintsMutex);

	return m_hasConstraints ? &m_constraints : nullptr;
}


imath::CVarVector CScriptedNumericParamComp::GetComponentValue(ValueTypeId valueTypeId) const
{
	if (valueTypeId != VTI_AUTO){
		return imath::CVarVector();
	}

	return GetValues();
}


imath::CVarVector CScriptedNumericParamComp::GetValues() const
{
	imath::CVarVector values(1);
	values[0] = GetValue();

	return values;
}


bool CScriptedNumericParamComp::SetValues(const imath::CVarVector& values)
{
	if (values.GetElementsCount() != 1){
		return false;
	}

	return SetSettingsValue(QJsonValue(values[0]));
}


// reimplemented (iser::ISerializable)

bool CScriptedNumericParamComp::Serialize(iser::IArchive& archive)
{
	static iser::CArchiveTag textTag("Text", "Text", iser::CArchiveTag::TT_LEAF);

	QString text;
	if (archive.IsStoring()){
		text = QString::number(GetValue(), 'g', 15);
	}

	bool retVal = archive.BeginTag(textTag);
	retVal = retVal && archive.Process(text);
	retVal = retVal && archive.EndTag(textTag);

	return retVal;
}


// reimplemented (istd::IChangeable)

bool CScriptedNumericParamComp::CopyFrom(const istd::IChangeable& object, CompatibilityMode /*mode*/)
{
	const imeas::INumericValue* numericValuePtr = dynamic_cast<const imeas::INumericValue*>(&object);
	if (numericValuePtr == nullptr){
		return false;
	}

	return SetValues(numericValuePtr->GetValues());
}


// private methods

double CScriptedNumericParamComp::GetValue() const
{
	const QJsonValue value = GetSettingsValue();
	if (value.isDouble()){
		return value.toDouble();
	}

	return *m_defaultValueAttrPtr;
}


void CScriptedNumericParamComp::EnsureConstraints() const
{
	QMutexLocker locker(&m_constraintsMutex);

	if (m_hasConstraints){
		return;
	}

	// Empty while the settings are not available: asked again at the next request
	const QJsonObject info = GetSettingsParameterInfo();
	if (!info.contains(QStringLiteral("min")) || !info.contains(QStringLiteral("max"))){
		return;
	}

	const istd::CRange range(info.value(QStringLiteral("min")).toDouble(), info.value(QStringLiteral("max")).toDouble());
	const bool isInteger = info.value(QStringLiteral("type")).toString() == QStringLiteral("integer");
	const imath::CGeneralUnitInfo unitInfo(imath::IUnitInfo::UT_UNKNOWN, QString(), 1.0, range, isInteger ? &s_integerManip : nullptr);

	m_constraints.InsertValueInfo(
				info.value(QStringLiteral("name")).toString(),
				info.value(QStringLiteral("description")).toString(),
				info.value(QStringLiteral("id")).toString().toUtf8(),
				unitInfo);
	m_hasConstraints = true;
}


} // namespace imtsettings


