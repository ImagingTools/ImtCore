// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtsettings/CScriptedParamCompBase.h>


// ACF includes
#include <imod/IModel.h>
#include <istd/CChangeNotifier.h>


namespace imtsettings
{


// protected methods

QJsonValue CScriptedParamCompBase::GetSettingsValue() const
{
	if (!m_settingsCompPtr.IsValid()){
		return QJsonValue(QJsonValue::Undefined);
	}

	return m_settingsCompPtr->GetValue(*m_pathAttrPtr);
}


bool CScriptedParamCompBase::SetSettingsValue(const QJsonValue& value)
{
	if (!m_settingsCompPtr.IsValid()){
		return false;
	}

	// The settings notify the change, this object passes it on (OnUpdate)
	return m_settingsCompPtr->SetValue(*m_pathAttrPtr, value);
}


QJsonObject CScriptedParamCompBase::GetSettingsParameterInfo() const
{
	if (!m_settingsCompPtr.IsValid()){
		return QJsonObject();
	}

	return m_settingsCompPtr->GetParameterInfo(*m_pathAttrPtr);
}


QString CScriptedParamCompBase::GetSettingsDataLocation() const
{
	if (!m_settingsCompPtr.IsValid()){
		return QString();
	}

	return m_settingsCompPtr->GetDataLocation();
}


// reimplemented (imod::CSingleModelObserverBase)

void CScriptedParamCompBase::OnUpdate(const istd::IChangeable::ChangeSet& /*changeSet*/)
{
	istd::CChangeNotifier notifier(dynamic_cast<istd::IChangeable*>(this));
	Q_UNUSED(notifier);
}


// reimplemented (icomp::CComponentBase)

void CScriptedParamCompBase::OnComponentCreated()
{
	BaseClass::OnComponentCreated();

	if (!m_settingsCompPtr.IsValid()){
		return;
	}

	imod::IModel* settingsModelPtr = dynamic_cast<imod::IModel*>(m_settingsCompPtr.GetPtr());
	if (settingsModelPtr != nullptr){
		settingsModelPtr->AttachObserver(this);
	}
}


void CScriptedParamCompBase::OnComponentDestroyed()
{
	EnsureModelDetached();

	BaseClass::OnComponentDestroyed();
}


} // namespace imtsettings


