// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtserverapp/CObserverQmlComp.h>


// ImtCore includes
#include <GeneratedFiles/imtbasesdl/SDL/1.0/CPP/Settings.h>

// ACF includes
#include <istd/CChangeGroup.h>


namespace imtserverapp
{


// protected methods

// reimplemented (icomp::CComponentBase)

void CObserverQmlComp::OnComponentCreated()
{
	BaseClass::OnComponentCreated();
	
	if (!m_quickObjectCompPtr.IsValid()){
		return;
	}
	
	if (!m_settingsRepresentationControllerCompPtr.IsValid()){
		return;
	}
	
	QQuickItem* quickItem = m_quickObjectCompPtr->GetQuickItem();
	if (quickItem == nullptr){
		return;
	}

	connect(quickItem, SIGNAL(saveSettings(QString)), this, SLOT(OnSettingsChanged(QString)));
	
	QJsonObject jsonRepresentation;
	if (m_settingsRepresentationControllerCompPtr->GetRepresentationFromDataModel(*m_settingsCompPtr, jsonRepresentation)){
		QJsonDocument jsonDocument(jsonRepresentation);
		quickItem->setProperty("localSettings", jsonDocument.toJson(QJsonDocument::Compact));
	}
}


void CObserverQmlComp::OnSettingsChanged(QString jsonData)
{
	if (!m_settingsRepresentationControllerCompPtr.IsValid()){
		return;
	}
	
	if (!m_settingsCompPtr.IsValid()){
		return;
	}
	
	if (!m_quickObjectCompPtr.IsValid()){
		return;
	}

	QQuickItem* quickItem = m_quickObjectCompPtr->GetQuickItem();
	if (quickItem == nullptr){
		return;
	}
	
	QJsonParseError jsonParseError;
	QJsonDocument jsonDocument = QJsonDocument::fromJson(jsonData.toUtf8(), &jsonParseError);
	if (jsonParseError.error != QJsonParseError::NoError){
		qDebug() << jsonParseError.errorString();
		return;
	}
	
	// Params are applied one by one: a refused value must not leave the ones before it applied, the persistence would write them
	QJsonObject previousRepresentation;
	const bool hasPreviousRepresentation = m_settingsRepresentationControllerCompPtr->GetRepresentationFromDataModel(*m_settingsCompPtr, previousRepresentation);

	istd::CChangeGroup changeGroup(m_settingsCompPtr.GetPtr());

	if (m_settingsRepresentationControllerCompPtr->GetDataModelFromRepresentation(jsonDocument.object(), *m_settingsCompPtr)){
		QMetaObject::invokeMethod(quickItem, "settingsSaved");

		return;
	}

	SendErrorMessage(0, QStringLiteral("The settings were not saved: a value was refused"));

	if (!hasPreviousRepresentation || !m_settingsRepresentationControllerCompPtr->GetDataModelFromRepresentation(previousRepresentation, *m_settingsCompPtr)){
		SendCriticalMessage(0, QStringLiteral("The settings could not be restored after a failed save"));
	}

	QMetaObject::invokeMethod(quickItem, "settingsSaveFailed");
}


} // namespace imtserverapp


