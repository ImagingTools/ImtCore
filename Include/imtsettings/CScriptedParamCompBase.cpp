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
	return ReadSettingsValue();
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
		QMutexLocker locker(&m_lastValueMutex);

		// Not read yet (the adapter is being created) or read: the settings notify the changes
		if (!m_isLastValueKnown || !m_lastValue.isUndefined()){
			return;
		}
	}

	const QJsonValue value = ReadSettingsValue();
	if (value.isUndefined()){
		return;
	}

	// Until now the adapter gave the defaults
	const_cast<CScriptedParamCompBase*>(this)->OnSettingsValueChanged(value);
}


// reimplemented (imod::CSingleModelObserverBase)

void CScriptedParamCompBase::OnUpdate(const istd::IChangeable::ChangeSet& /*changeSet*/)
{
	QJsonValue lastValue;
	bool isLastValueKnown = false;
	{
		QMutexLocker locker(&m_lastValueMutex);

		lastValue = m_lastValue;
		isLastValueKnown = m_isLastValueKnown;
	}

	// Another parameter changed: the observers of this one are not disturbed
	const QJsonValue value = ReadSettingsValue();
	if (isLastValueKnown && (value == lastValue)){
		return;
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


// private methods

QJsonValue CScriptedParamCompBase::ReadSettingsValue() const
{
	const QJsonValue value = m_settingsCompPtr.IsValid() ? m_settingsCompPtr->GetValue(*m_pathAttrPtr) : QJsonValue(QJsonValue::Undefined);

	QMutexLocker locker(&m_lastValueMutex);

	m_lastValue = value;
	m_isLastValueKnown = true;

	return value;
}


} // namespace imtsettings


