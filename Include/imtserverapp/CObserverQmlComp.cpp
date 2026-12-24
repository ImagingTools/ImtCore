// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtserverapp/CObserverQmlComp.h>


// ImtCore includes
#include <GeneratedFiles/imtbasesdl/SDL/1.0/CPP/Settings.h>

// ACF includes
#include <istd/CChangeGroup.h>

// ImtCore includes
#include <imtserverapp/IJsonRepresentationValidator.h>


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
	
	// Checked first, as the import of the configurator: the log tells the parameter and the reason of a refusal
	const IJsonRepresentationValidator* validatorPtr =
				dynamic_cast<const IJsonRepresentationValidator*>(m_settingsRepresentationControllerCompPtr.GetPtr());
	QString refusalReason;
	if ((validatorPtr != nullptr) && !validatorPtr->CheckRepresentation(jsonDocument.object(), *m_settingsCompPtr, refusalReason)){
		SendErrorMessage(0, QStringLiteral("The settings were not saved: %1").arg(refusalReason));

		QMetaObject::invokeMethod(quickItem, "settingsSaveFailed");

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

	// The check passed: the application refused a value when it was set
	SendErrorMessage(0, QStringLiteral("The settings were not saved: the application refused a value"));

	if (!hasPreviousRepresentation || !m_settingsRepresentationControllerCompPtr->GetDataModelFromRepresentation(previousRepresentation, *m_settingsCompPtr)){
		SendCriticalMessage(0, QStringLiteral("The settings could not be restored after a failed save"));
	}

	QMetaObject::invokeMethod(quickItem, "settingsSaveFailed");
}


} // namespace imtserverapp


