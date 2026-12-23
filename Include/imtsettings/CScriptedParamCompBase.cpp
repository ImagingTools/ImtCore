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
	return m_settingsCompPtr.IsValid() ? m_settingsCompPtr->GetValue(*m_pathAttrPtr) : QJsonValue(QJsonValue::Undefined);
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


QJsonValue CScriptedParamCompBase::GetSettingsValueAt(const QByteArray& relativePath) const
{
	if (!m_settingsCompPtr.IsValid()){
		return QJsonValue(QJsonValue::Undefined);
	}

	return m_settingsCompPtr->GetValue(*m_pathAttrPtr + '/' + relativePath);
}


bool CScriptedParamCompBase::SetSettingsValueAt(const QByteArray& relativePath, const QJsonValue& value, QString* errorMessagePtr)
{
	if (!m_settingsCompPtr.IsValid()){
		return false;
	}

	return m_settingsCompPtr->SetValue(*m_pathAttrPtr + '/' + relativePath, value, errorMessagePtr);
}


void CScriptedParamCompBase::OnSettingsValueChanged(const QJsonValue& /*value*/)
{
}


void CScriptedParamCompBase::TakeUnreadSettingsValue() const
{
	{
		QMutexLocker locker(&m_notifiedValueMutex);

		// Not read yet (the adapter is being created) or read: the settings notify the changes
		if (!m_isNotifiedValueKnown || !m_isFirstValuePending){
			return;
		}
	}

	const QJsonValue value = GetSettingsValue();
	if (value.isUndefined()){
		return;
	}

	{
		QMutexLocker locker(&m_notifiedValueMutex);

		// Taken by another thread meanwhile
		if (!m_isFirstValuePending){
			return;
		}

		m_notifiedValue = value;
		m_isFirstValuePending = false;
	}

	// Until now the adapter gave the defaults
	const_cast<CScriptedParamCompBase*>(this)->OnSettingsValueChanged(value);
}


// reimplemented (imod::IObserver)

void CScriptedParamCompBase::BeforeUpdate(imod::IModel* modelPtr)
{
	CSingleModelObserverBase::BeforeUpdate(modelPtr);

	// The settings still have the values before the change: a first value read only after it would look unchanged
	TakeUnreadSettingsValue();
}


// reimplemented (imod::CSingleModelObserverBase)

void CScriptedParamCompBase::OnUpdate(const istd::IChangeable::ChangeSet& /*changeSet*/)
{
	const QJsonValue value = GetSettingsValue();
	{
		QMutexLocker locker(&m_notifiedValueMutex);

		// Another parameter changed: the observers of this one are not disturbed
		if (m_isNotifiedValueKnown && (value == m_notifiedValue)){
			return;
		}

		m_notifiedValue = value;
		m_isNotifiedValueKnown = true;
		if (!value.isUndefined()){
			m_isFirstValuePending = false;
		}
	}

	istd::CChangeNotifier notifier(dynamic_cast<istd::IChangeable*>(this));
	Q_UNUSED(notifier);

	OnSettingsValueChanged(value);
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


