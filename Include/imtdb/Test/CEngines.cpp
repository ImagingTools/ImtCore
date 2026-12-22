// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "CEngines.h"


// Qt includes
#include <QtSql/QSqlDatabase>

// ACF includes
#include <iattr/TAttribute.h>


// The SQL scripts of the engine (the revision tables) and of the document table are resources of the static library
static void InitImtDbResources()
{
	Q_INIT_RESOURCE(imtdb);
}

static const bool s_isResourcesInitialized = (InitImtDbResources(), true);


// public methods

CEngines::CEngines(const QVariantMap& settings)
{
	SetSetting(m_settingsElement, "ConfiguredDatabasePath", m_dir.filePath(QStringLiteral("configured.sqlite")));
	SetSetting(m_settingsElement, "CommonDatabasePath", m_dir.filePath(QStringLiteral("common.sqlite")));

	for (auto iter = settings.constBegin(); iter != settings.constEnd(); ++iter){
		SetSetting(m_settingsElement, iter.key().toUtf8(), iter.value());
	}

	m_compositionPtr.reset(new CDatabaseEnginesTest(&m_settingsElement));
}


CEngines::~CEngines()
{
	m_compositionPtr.reset();

	const QStringList names = QSqlDatabase::connectionNames();
	for (const QString& name : names){
		if (name.startsWith(QStringLiteral("configured.sqlite")) || name.startsWith(QStringLiteral("common.sqlite"))){
			{
				QSqlDatabase database = QSqlDatabase::database(name, false);
				database.close();
			}

			QSqlDatabase::removeDatabase(name);
		}
	}
}


bool CEngines::IsValid() const
{
	return m_dir.isValid();
}


imtdb::IDatabaseEngine* CEngines::GetConfiguredEngine()
{
	return m_compositionPtr->GetInterface<imtdb::IDatabaseEngine>("ConfiguredEngine");
}


imtdb::IDatabaseEngine* CEngines::GetCommonEngine()
{
	return m_compositionPtr->GetInterface<imtdb::IDatabaseEngine>("CommonEngine");
}


imtdb::IDatabaseEngine* CEngines::GetFailingEngine()
{
	return m_compositionPtr->GetInterface<imtdb::IDatabaseEngine>("FailingEngine");
}


imtdb::IDatabaseConnectionConfigurator* CEngines::GetConfigurator()
{
	return m_compositionPtr->GetInterface<imtdb::IDatabaseConnectionConfigurator>("ConnectionConfigurator");
}


imtbase::IObjectCollection* CEngines::GetDocuments()
{
	return m_compositionPtr->GetInterface<imtbase::IObjectCollection>("Documents");
}


QString CEngines::GetConfiguredDatabasePath() const
{
	return m_dir.filePath(QStringLiteral("configured.sqlite"));
}


// private static methods

template <class Value>
void CEngines::SetSetting(icomp::CRegistryElement& element, const QByteArray& attributeId, const Value& value)
{
	icomp::IRegistryElement::AttributeInfo* infoPtr = element.InsertAttributeInfo(attributeId, iattr::TAttribute<Value>::GetTypeName());
	Q_ASSERT(infoPtr != nullptr);

	infoPtr->attributePtr.SetPtr(new iattr::TAttribute<Value>(value));
}


void CEngines::SetSetting(icomp::CRegistryElement& element, const QByteArray& attributeId, const QVariant& value)
{
	switch (value.typeId()){
	case QMetaType::Bool:
		SetSetting<bool>(element, attributeId, value.toBool());
		break;

	case QMetaType::QString:
		SetSetting<QString>(element, attributeId, value.toString());
		break;

	default:
		SetSetting<int>(element, attributeId, value.toInt());
		break;
	}
}

