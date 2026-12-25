// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "CScriptedSettingsTest.h"


// Qt includes
#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QTemporaryDir>

// ACF includes
#include <icomp/CComponentBase.h>
#include <icomp/TModelCompWrap.h>
#include <icomp/TSimComponentWrap.h>
#include <ifile/CFileNameParam.h>
#include <imod/CSingleModelObserverBase.h>
#include <imod/IModel.h>
#include <iprm/COptionsManager.h>
#include <iprm/CSelectionParam.h>
#include <iser/CCompactXmlMemReadArchive.h>
#include <iser/CCompactXmlMemWriteArchive.h>
#include <iser/CMemoryReadArchive.h>
#include <iser/CMemoryWriteArchive.h>
#include <istd/CChangeNotifier.h>
#include <itest/CStandardTestExecutor.h>

// QuaZip includes
#include <quazip/quazip.h>
#include <quazip/quazipfile.h>
#include <quazip/quazipnewinfo.h>

// ImtCore includes
#include <imtapp/CSchedulerParams.h>
#include <imtsettings/CSettingsResources.h>
#include <imtsettings/CScriptedFileNameParamComp.h>
#include <imtsettings/CScriptedSchedulerParamsComp.h>
#include <imtsettings/CScriptedSelectionParamComp.h>
#include <imtsettings/CScriptedSettingsComp.h>
#include <imtsettings/CSettingsScript.h>
#include <imtsettings/IScriptedSettings.h>


namespace
{


const QByteArray s_path = QByteArrayLiteral("Smtp/Encryption");
const QByteArray s_folderPath = QByteArrayLiteral("Backup/Folder");
const QByteArray s_schedulePath = QByteArrayLiteral("Backup/Schedule");

// Absolute folders of the platform
#ifdef Q_OS_WIN
const QString s_location = QStringLiteral("C:/Data");
const QString s_otherFolder = QStringLiteral("D:/Archive");
#else
const QString s_location = QStringLiteral("/data");
const QString s_otherFolder = QStringLiteral("/archive");
#endif


/**
	Settings with one enum parameter, as ScriptedSettings gives it: the value of the settings file (the default for
	an unknown option is the business of the settings) and the description of the schema.
*/
class CTestScriptedSettingsComp:
			public icomp::CComponentBase,
			virtual public imtsettings::IScriptedSettings
{
public:
	typedef icomp::CComponentBase BaseClass;

	I_BEGIN_COMPONENT(CTestScriptedSettingsComp);
		I_REGISTER_INTERFACE(imtsettings::IScriptedSettings);
		I_REGISTER_INTERFACE(istd::IChangeable);
	I_END_COMPONENT;

	CTestScriptedSettingsComp()
	{
		m_info = QJsonDocument::fromJson(R"({
			"id": "Encryption",
			"type": "enum",
			"default": "startTls",
			"options": [
				{"id": "none", "name": "None"},
				{"id": "ssl", "name": "SSL/TLS", "description": "Implicit TLS"},
				{"id": "startTls"}
			]
		})").object();
		m_value = QJsonValue(QStringLiteral("ssl"));
	}

	// reimplemented (imtsettings::IScriptedSettings)
	virtual QJsonValue GetValue(const QByteArray& path) const override
	{
		return (isAvailable && (path == s_path)) ? m_value : QJsonValue(QJsonValue::Undefined);
	}

	virtual bool SetValue(const QByteArray& path, const QJsonValue& value, QString* /*errorMessagePtr*/ = nullptr) override
	{
		if (!isAvailable || (path != s_path)){
			return false;
		}

		++setCount;

		istd::CChangeNotifier notifier(this);

		m_value = value;

		return true;
	}

	virtual QJsonObject GetParameterInfo(const QByteArray& path) const override
	{
		return (isAvailable && (path == s_path)) ? m_info : QJsonObject();
	}

	virtual QString GetDataLocation() const override
	{
		return QString();
	}

	/// The value as the settings file holds it, without a notification
	void SetFileValue(const QJsonValue& value)
	{
		m_value = value;
	}

	QJsonValue GetFileValue() const
	{
		return m_value;
	}

	/// A change of the settings as by another parameter or a file read again: notified, the value as it is now
	void NotifyChange()
	{
		istd::CChangeNotifier notifier(this);
	}

	bool isAvailable = true;
	int setCount = 0;

private:
	QJsonObject m_info;
	QJsonValue m_value;
};


/// Settings with one path parameter, as ScriptedSettings gives it; the value is kept as given (the schema is not run)
class CTestPathSettingsComp:
			public icomp::CComponentBase,
			virtual public imtsettings::IScriptedSettings
{
public:
	typedef icomp::CComponentBase BaseClass;

	I_BEGIN_COMPONENT(CTestPathSettingsComp);
		I_REGISTER_INTERFACE(imtsettings::IScriptedSettings);
		I_REGISTER_INTERFACE(istd::IChangeable);
	I_END_COMPONENT;

	// reimplemented (imtsettings::IScriptedSettings)
	virtual QJsonValue GetValue(const QByteArray& path) const override
	{
		return (isAvailable && (path == s_folderPath)) ? value : QJsonValue(QJsonValue::Undefined);
	}

	virtual bool SetValue(const QByteArray& path, const QJsonValue& newValue, QString* /*errorMessagePtr*/ = nullptr) override
	{
		if (!isAvailable || isRefusing || (path != s_folderPath)){
			return false;
		}

		++setCount;

		istd::CChangeNotifier notifier(this);

		value = newValue;

		return true;
	}

	virtual QJsonObject GetParameterInfo(const QByteArray& path) const override
	{
		if (!isAvailable || (path != s_folderPath)){
			return QJsonObject();
		}

		return QJsonObject{{"id", "Folder"}, {"type", "path"}, {"pathType", pathType}};
	}

	virtual QString GetDataLocation() const override
	{
		return isAvailable ? s_location : QString();
	}

	bool isAvailable = true;
	bool isRefusing = false;
	int setCount = 0;
	QString pathType = QStringLiteral("directory");
	QJsonValue value = QJsonValue(QStringLiteral("Backups"));
};


/**
	Settings with one schedule parameter, as ScriptedSettings gives it; the value is kept as given, the schema is not
	run, except that it refuses an interval without a start time
*/
class CTestScheduleSettingsComp:
			public icomp::CComponentBase,
			virtual public imtsettings::IScriptedSettings
{
public:
	typedef icomp::CComponentBase BaseClass;

	I_BEGIN_COMPONENT(CTestScheduleSettingsComp);
		I_REGISTER_INTERFACE(imtsettings::IScriptedSettings);
		I_REGISTER_INTERFACE(istd::IChangeable);
	I_END_COMPONENT;

	// reimplemented (imtsettings::IScriptedSettings)
	virtual QJsonValue GetValue(const QByteArray& path) const override
	{
		return (isAvailable && (path == s_schedulePath)) ? value : QJsonValue(QJsonValue::Undefined);
	}

	virtual bool SetValue(const QByteArray& path, const QJsonValue& newValue, QString* /*errorMessagePtr*/ = nullptr) override
	{
		if (!isAvailable || (path != s_schedulePath)){
			return false;
		}

		const QJsonObject schedule = newValue.toObject();
		if ((schedule.value("interval").toInt() > 0) && schedule.value("startTime").toString().isEmpty()){
			return false;
		}

		++setCount;

		istd::CChangeNotifier notifier(this);

		value = newValue;

		return true;
	}

	virtual QJsonObject GetParameterInfo(const QByteArray& path) const override
	{
		if (!isAvailable || (path != s_schedulePath)){
			return QJsonObject();
		}

		return QJsonObject{{"id", "Schedule"}, {"type", "schedule"}};
	}

	virtual QString GetDataLocation() const override
	{
		return QString();
	}

	bool isAvailable = true;
	int setCount = 0;
	QJsonValue value = QJsonObject{{"startTime", "2020-01-01T04:00"}, {"interval", 86400}};
};


/// A folder, e.g. the company data folder
class CTestFolderComp:
			public icomp::CComponentBase,
			public ifile::CFileNameParam
{
public:
	typedef icomp::CComponentBase BaseClass;

	I_BEGIN_COMPONENT(CTestFolderComp);
		I_REGISTER_INTERFACE(ifile::IFileNameParam);
		I_REGISTER_INTERFACE(iser::ISerializable);
		I_REGISTER_INTERFACE(istd::IChangeable);
	I_END_COMPONENT;
};


/// Options of a parameter before the schema
class CTestOptionsComp:
			public icomp::CComponentBase,
			public iprm::COptionsManager
{
public:
	typedef icomp::CComponentBase BaseClass;

	I_BEGIN_COMPONENT(CTestOptionsComp);
		I_REGISTER_INTERFACE(iprm::IOptionsList);
		I_REGISTER_INTERFACE(istd::IChangeable);
	I_END_COMPONENT;
};


class CChangeCounter: public imod::CSingleModelObserverBase
{
public:
	int count = 0;

protected:
	// reimplemented (imod::CSingleModelObserverBase)
	virtual void OnUpdate(const istd::IChangeable::ChangeSet& /*changeSet*/) override
	{
		++count;
	}
};


/**
	Ends a simulated component while its wrapper is whole. TSimComponentWrap is destroyed before TComponentWrap ends
	the component (OnComponentDestroyed); a component observing a model through a virtual base (the adapters) is then
	called with a wrong this (MSVC, no vtordisp). A component of an application is a TComponentWrap.
*/
class CComponentEnd
{
public:
	explicit CComponentEnd(icomp::IComponent& component)
		:m_component(component)
	{
	}

	~CComponentEnd()
	{
		m_component.SetComponentContext(icomp::IComponentContextSharedPtr(), nullptr, false);
	}

private:
	icomp::IComponent& m_component;
};


typedef icomp::TSimSharedComponentPtr<icomp::TModelCompWrap<CTestScriptedSettingsComp>> SettingsPtr;
typedef icomp::TSimSharedComponentPtr<icomp::TModelCompWrap<imtsettings::CScriptedSelectionParamComp>> SelectionPtr;
typedef icomp::TSimSharedComponentPtr<CTestOptionsComp> OptionsPtr;
typedef icomp::TSimSharedComponentPtr<icomp::TModelCompWrap<CTestPathSettingsComp>> PathSettingsPtr;
typedef icomp::TSimSharedComponentPtr<icomp::TModelCompWrap<imtsettings::CScriptedFileNameParamComp>> FileNamePtr;
typedef icomp::TSimSharedComponentPtr<CTestFolderComp> FolderPtr;
typedef icomp::TSimSharedComponentPtr<icomp::TModelCompWrap<CTestScheduleSettingsComp>> ScheduleSettingsPtr;
typedef icomp::TSimSharedComponentPtr<icomp::TModelCompWrap<imtsettings::CScriptedSchedulerParamsComp>> SchedulePtr;


/**
	ScriptedSettings with its settings resources and its settings file in a temporary folder. The folder of the settings
	file (Product) does not exist before the settings are read.
*/
class CSettingsFixture
{
public:
	typedef icomp::TSimSharedComponentPtr<icomp::TModelCompWrap<imtsettings::CScriptedSettingsComp>> ScriptedSettingsPtr;

	CSettingsFixture()
	{
		if (!m_folder.isValid() || !CreateArchive()){
			return;
		}

		m_locationPtr->InitComponent();
		m_locationPtr->SetPath(m_folder.path());

		settingsPtr->SetRef("DataLocation", m_locationPtr);
		settingsPtr->SetStringAttr("ArchivePath", GetArchivePath());
		settingsPtr->InitComponent();
		m_isInitialized = true;
	}

	/// The component ends while its wrapper and its data location are whole (see CComponentEnd)
	~CSettingsFixture()
	{
		if (m_isInitialized){
			settingsPtr->SetComponentContext(icomp::IComponentContextSharedPtr(), nullptr, false);
		}
	}

	QString GetFilePath() const
	{
		return m_folder.filePath(QStringLiteral("Product/Settings.json"));
	}

	int GetValue(const QByteArray& path)
	{
		const imtsettings::IScriptedSettings& settings = *settingsPtr;

		return settings.GetValue(path).toInt(-1);
	}

	bool SetValue(const QByteArray& path, int value, QString* errorMessagePtr = nullptr)
	{
		imtsettings::IScriptedSettings& settings = *settingsPtr;

		return settings.SetValue(path, QJsonValue(value), errorMessagePtr);
	}

	QByteArray ReadFile() const
	{
		QFile file(GetFilePath());

		return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
	}

	/// As another program
	bool WriteFile(const QByteArray& content) const
	{
		QFile file(GetFilePath());

		return file.open(QIODevice::WriteOnly) && (file.write(content) == content.size());
	}

	QJsonObject GetFileGroup() const
	{
		return QJsonDocument::fromJson(ReadFile()).object().value("values").toObject().value("Group").toObject();
	}

	/// A parameter of the settings file changed by another program
	bool ChangeFileValue(const QString& id, int value) const
	{
		QJsonObject document = QJsonDocument::fromJson(ReadFile()).object();
		QJsonObject values = document.value("values").toObject();
		QJsonObject group = values.value("Group").toObject();
		if (!group.contains(id)){
			return false;
		}

		group[id] = value;
		values["Group"] = group;
		document["values"] = values;

		return WriteFile(QJsonDocument(document).toJson());
	}

	ScriptedSettingsPtr settingsPtr;

private:
	QString GetArchivePath() const
	{
		return m_folder.filePath(QStringLiteral("Test.settingsResources.zip"));
	}

	bool CreateArchive() const
	{
		QFile scriptFile(QStringLiteral(SETTINGS_MODEL_SCRIPT_PATH));
		if (!scriptFile.open(QIODevice::ReadOnly)){
			return false;
		}

		const QByteArray schema = R"({"schemaVersion": 1, "file": "Product/Settings.json", "parameters": [
			{"id": "Group", "type": "group", "parameters": [
				{"id": "First", "type": "integer", "default": 1},
				{"id": "Second", "type": "integer", "default": 2}
			]}
		]})";

		QuaZip archive(GetArchivePath());
		if (!archive.open(QuaZip::mdCreate)){
			return false;
		}

		const bool retVal = AddFile(archive, imtsettings::CSettingsScript::s_modelFileName, scriptFile.readAll())
					&& AddFile(archive, imtsettings::CSettingsScript::s_schemaFileName, schema);
		archive.close();

		return retVal && (archive.getZipError() == 0);
	}

	static bool AddFile(QuaZip& archive, const QString& fileName, const QByteArray& content)
	{
		QuaZipFile file(&archive);

		return file.open(QIODevice::WriteOnly, QuaZipNewInfo(fileName)) && (file.write(content) == content.size());
	}

private:
	QTemporaryDir m_folder;
	FolderPtr m_locationPtr;
	bool m_isInitialized = false;
};


SchedulePtr CreateSchedule(ScheduleSettingsPtr& settingsPtr)
{
	SchedulePtr retVal;
	retVal->SetRef("Settings", settingsPtr);
	retVal->SetIdAttr("Path", s_schedulePath);
	retVal->SetStringAttr("DefaultStartTime", QStringLiteral("01-01-2021 03:30"));
	retVal->SetIntAttr("DefaultInterval", 604800);
	retVal->InitComponent();

	return retVal;
}


QDateTime StartTime(const QString& text)
{
	return QDateTime::fromString(text, QStringLiteral("dd-MM-yyyy HH:mm"));
}


FileNamePtr CreateFileName(PathSettingsPtr& settingsPtr, FolderPtr* referencePtr = nullptr)
{
	FileNamePtr retVal;
	retVal->SetRef("Settings", settingsPtr);
	retVal->SetIdAttr("Path", s_folderPath);
	retVal->SetStringAttr("DefaultPath", QStringLiteral("Logs/SecurityAudit.log"));
	retVal->SetIntAttr("PathType", ifile::IFileNameParam::PT_FILE);
	if (referencePtr != nullptr){
		retVal->SetRef("ReferencePath", *referencePtr);
	}

	retVal->InitComponent();

	return retVal;
}


SelectionPtr CreateSelection(SettingsPtr& settingsPtr, const QByteArray& defaultOptionId = QByteArray(), OptionsPtr* fallbackPtr = nullptr, bool archiveOptions = false)
{
	SelectionPtr retVal;
	retVal->SetRef("Settings", settingsPtr);
	retVal->SetIdAttr("Path", s_path);
	retVal->SetBoolAttr("ArchiveOptions", archiveOptions);
	if (!defaultOptionId.isEmpty()){
		retVal->SetIdAttr("DefaultOptionId", defaultOptionId);
	}

	if (fallbackPtr != nullptr){
		retVal->SetRef("FallbackOptions", *fallbackPtr);
	}

	retVal->InitComponent();

	return retVal;
}


QByteArray Write(iser::ISerializable& object)
{
	iser::CMemoryWriteArchive archive;
	if (!object.Serialize(archive)){
		return QByteArray();
	}

	return QByteArray(static_cast<const char*>(archive.GetBuffer()), archive.GetBufferSize());
}


bool Read(iser::ISerializable& object, const QByteArray& data)
{
	iser::CMemoryReadArchive archive(data.constData(), data.size());

	return object.Serialize(archive);
}


} // namespace


void CScriptedSettingsTest::testSelection_OptionsOfTheSchema()
{
	SettingsPtr settingsPtr;
	settingsPtr->InitComponent();
	SelectionPtr selectionPtr = CreateSelection(settingsPtr);
	CComponentEnd selectionEnd(*selectionPtr);

	const iprm::IOptionsList* optionsPtr = selectionPtr->GetSelectionConstraints();
	QVERIFY(optionsPtr != nullptr);
	QCOMPARE(optionsPtr->GetOptionsCount(), 3);
	QVERIFY((optionsPtr->GetOptionsFlags() & iprm::IOptionsList::SCF_SUPPORT_UNIQUE_ID) != 0);

	QCOMPARE(optionsPtr->GetOptionId(0), QByteArray("none"));
	QCOMPARE(optionsPtr->GetOptionId(1), QByteArray("ssl"));
	QCOMPARE(optionsPtr->GetOptionName(1), QStringLiteral("SSL/TLS"));
	QCOMPARE(optionsPtr->GetOptionDescription(1), QStringLiteral("Implicit TLS"));
	QVERIFY(optionsPtr->IsOptionEnabled(2));

	// Without a name the ID is shown
	QCOMPARE(optionsPtr->GetOptionName(2), QStringLiteral("startTls"));

	// Out of the options
	QVERIFY(optionsPtr->GetOptionId(3).isEmpty());
	QVERIFY(!optionsPtr->IsOptionEnabled(-1));
}


void CScriptedSettingsTest::testSelection_ReadAndWrite()
{
	SettingsPtr settingsPtr;
	settingsPtr->InitComponent();
	SelectionPtr selectionPtr = CreateSelection(settingsPtr);
	CComponentEnd selectionEnd(*selectionPtr);

	QCOMPARE(selectionPtr->GetSelectedOptionIndex(), 1);

	// The ID of the option is written
	QVERIFY(selectionPtr->SetSelectedOptionIndex(2));
	QCOMPARE(settingsPtr->GetFileValue().toString(), QStringLiteral("startTls"));
	QCOMPARE(selectionPtr->GetSelectedOptionIndex(), 2);
	QCOMPARE(settingsPtr->setCount, 1);

	// The selected option again writes nothing
	QVERIFY(selectionPtr->SetSelectedOptionIndex(2));
	QCOMPARE(settingsPtr->setCount, 1);

	// A change of the settings file is seen at once
	settingsPtr->SetFileValue(QJsonValue(QStringLiteral("none")));
	QCOMPARE(selectionPtr->GetSelectedOptionIndex(), 0);
	QVERIFY(selectionPtr->GetSubselection(0) == nullptr);
}


void CScriptedSettingsTest::testSelection_RefusedIndex()
{
	SettingsPtr settingsPtr;
	settingsPtr->InitComponent();
	SelectionPtr selectionPtr = CreateSelection(settingsPtr);
	CComponentEnd selectionEnd(*selectionPtr);

	// An enum always has an option
	QVERIFY(!selectionPtr->SetSelectedOptionIndex(iprm::ISelectionParam::NO_SELECTION));
	QVERIFY(!selectionPtr->SetSelectedOptionIndex(3));
	QVERIFY(!selectionPtr->SetSelectedOptionIndex(-5));
	QCOMPARE(settingsPtr->setCount, 0);
	QCOMPARE(settingsPtr->GetFileValue().toString(), QStringLiteral("ssl"));
}


void CScriptedSettingsTest::testSelection_DefaultForUnknownValue()
{
	SettingsPtr settingsPtr;
	settingsPtr->InitComponent();
	SelectionPtr selectionPtr = CreateSelection(settingsPtr);
	CComponentEnd selectionEnd(*selectionPtr);

	// The default of the schema, e.g. for a damaged value given by the settings
	settingsPtr->SetFileValue(QJsonValue(QStringLiteral("tls13")));
	QCOMPARE(selectionPtr->GetSelectedOptionIndex(), 2);

	settingsPtr->SetFileValue(QJsonValue(7));
	QCOMPARE(selectionPtr->GetSelectedOptionIndex(), 2);
}


void CScriptedSettingsTest::testSelection_FallbackWithoutSettings()
{
	SettingsPtr settingsPtr;
	settingsPtr->isAvailable = false;
	settingsPtr->InitComponent();

	OptionsPtr fallbackPtr;
	fallbackPtr->InitComponent();
	fallbackPtr->InsertOption(QStringLiteral("No encryption"), "none");
	fallbackPtr->InsertOption(QStringLiteral("STARTTLS"), "startTls");

	SelectionPtr selectionPtr = CreateSelection(settingsPtr, "startTls", &fallbackPtr);
	CComponentEnd selectionEnd(*selectionPtr);

	const iprm::IOptionsList* optionsPtr = selectionPtr->GetSelectionConstraints();
	QCOMPARE(optionsPtr->GetOptionsCount(), 2);
	QCOMPARE(optionsPtr->GetOptionName(0), QStringLiteral("No encryption"));
	QCOMPARE(selectionPtr->GetSelectedOptionIndex(), 1);

	// Nothing can be selected without the settings
	QVERIFY(!selectionPtr->SetSelectedOptionIndex(0));
	QCOMPARE(selectionPtr->GetSelectedOptionIndex(), 1);

	// The settings available later: their options
	settingsPtr->isAvailable = true;
	QCOMPARE(optionsPtr->GetOptionsCount(), 3);
	QCOMPARE(selectionPtr->GetSelectedOptionIndex(), 1);
	QCOMPARE(optionsPtr->GetOptionId(1), QByteArray("ssl"));
}


void CScriptedSettingsTest::testSelection_NoOptionsWithoutSettings()
{
	SettingsPtr settingsPtr;
	settingsPtr->isAvailable = false;
	settingsPtr->InitComponent();
	SelectionPtr selectionPtr = CreateSelection(settingsPtr, "ssl");
	CComponentEnd selectionEnd(*selectionPtr);

	QCOMPARE(selectionPtr->GetSelectionConstraints()->GetOptionsCount(), 0);
	QCOMPARE(selectionPtr->GetSelectedOptionIndex(), int(iprm::ISelectionParam::NO_SELECTION));
	QVERIFY(!selectionPtr->SetSelectedOptionIndex(0));
}


void CScriptedSettingsTest::testSelection_ChangeIsNotified()
{
	SettingsPtr settingsPtr;
	settingsPtr->InitComponent();
	SelectionPtr selectionPtr = CreateSelection(settingsPtr);
	CComponentEnd selectionEnd(*selectionPtr);

	imod::IModel* modelPtr = dynamic_cast<imod::IModel*>(selectionPtr.get());
	QVERIFY(modelPtr != nullptr);

	CChangeCounter counter;
	QVERIFY(modelPtr->AttachObserver(&counter));

	// A change of the settings, also by another adapter or by the file, is a change of the parameter
	QVERIFY(settingsPtr->SetValue(s_path, QJsonValue(QStringLiteral("none"))));
	QVERIFY(counter.count > 0);

	const int count = counter.count;
	QVERIFY(selectionPtr->SetSelectedOptionIndex(2));
	QVERIFY(counter.count > count);

	modelPtr->DetachObserver(&counter);
}


void CScriptedSettingsTest::testSelection_OnlyItsChangeIsNotified()
{
	SettingsPtr settingsPtr;
	settingsPtr->InitComponent();
	SelectionPtr selectionPtr = CreateSelection(settingsPtr);
	CComponentEnd selectionEnd(*selectionPtr);

	imod::IModel* modelPtr = dynamic_cast<imod::IModel*>(selectionPtr.get());
	QVERIFY(modelPtr != nullptr);

	// ACF calls OnUpdate of a new observer once; the adapter read the value when it was attached to the settings
	CChangeCounter counter;
	QVERIFY(modelPtr->AttachObserver(&counter));
	QCOMPARE(counter.count, 1);

	// A change of another parameter does not reach the observers of this one
	settingsPtr->NotifyChange();
	QCOMPARE(counter.count, 1);
	QCOMPARE(selectionPtr->GetSelectedOptionIndex(), 1);
	settingsPtr->NotifyChange();
	QCOMPARE(counter.count, 1);

	// Its own change, by the settings, by the adapter or by the file read again
	QVERIFY(settingsPtr->SetValue(s_path, QJsonValue(QStringLiteral("none"))));
	QCOMPARE(counter.count, 2);
	settingsPtr->NotifyChange();
	QCOMPARE(counter.count, 2);

	QVERIFY(selectionPtr->SetSelectedOptionIndex(2));
	QCOMPARE(counter.count, 3);

	settingsPtr->SetFileValue(QJsonValue(QStringLiteral("ssl")));
	settingsPtr->NotifyChange();
	QCOMPARE(counter.count, 4);

	// The settings becoming unavailable and available again change the value given
	settingsPtr->isAvailable = false;
	settingsPtr->NotifyChange();
	QCOMPARE(counter.count, 5);
	settingsPtr->isAvailable = true;
	settingsPtr->NotifyChange();
	QCOMPARE(counter.count, 6);

	modelPtr->DetachObserver(&counter);
}


void CScriptedSettingsTest::testSelection_ReadBeforeItsNotification()
{
	SettingsPtr settingsPtr;
	settingsPtr->InitComponent();
	SelectionPtr selectionPtr = CreateSelection(settingsPtr);
	CComponentEnd selectionEnd(*selectionPtr);

	imod::IModel* modelPtr = dynamic_cast<imod::IModel*>(selectionPtr.get());
	QVERIFY(modelPtr != nullptr);

	CChangeCounter counter;
	QVERIFY(modelPtr->AttachObserver(&counter));
	QCOMPARE(counter.count, 1);

	// An observer of another adapter reads this one before it is notified, e.g. the audit of the settings
	settingsPtr->SetFileValue(QJsonValue(QStringLiteral("none")));
	QCOMPARE(selectionPtr->GetSelectedOptionIndex(), 0);
	settingsPtr->NotifyChange();
	QCOMPARE(counter.count, 2);

	// Once
	settingsPtr->NotifyChange();
	QCOMPARE(counter.count, 2);

	modelPtr->DetachObserver(&counter);
}


void CScriptedSettingsTest::testSelection_FirstValueReadLate()
{
	// The adapter is created before the settings can be read, which then become available without a notification
	SettingsPtr settingsPtr;
	settingsPtr->InitComponent();
	settingsPtr->isAvailable = false;
	SelectionPtr selectionPtr = CreateSelection(settingsPtr);
	CComponentEnd selectionEnd(*selectionPtr);

	imod::IModel* modelPtr = dynamic_cast<imod::IModel*>(selectionPtr.get());
	QVERIFY(modelPtr != nullptr);

	CChangeCounter counter;
	QVERIFY(modelPtr->AttachObserver(&counter));
	QCOMPARE(counter.count, 1);

	settingsPtr->isAvailable = true;

	// A change of another parameter is still none of this one
	settingsPtr->NotifyChange();
	QCOMPARE(counter.count, 1);

	QVERIFY(settingsPtr->SetValue(s_path, QJsonValue(QStringLiteral("none"))));
	QCOMPARE(counter.count, 2);

	modelPtr->DetachObserver(&counter);
}


void CScriptedSettingsTest::testSelection_SerializedAsSelectionParam()
{
	SettingsPtr settingsPtr;
	settingsPtr->InitComponent();
	SelectionPtr selectionPtr = CreateSelection(settingsPtr);
	CComponentEnd selectionEnd(*selectionPtr);

	// An older version reads the selection as iprm::CSelectionParam
	iprm::COptionsManager options;
	options.InsertOption(QStringLiteral("None"), "none");
	options.InsertOption(QStringLiteral("SSL/TLS"), "ssl");
	options.InsertOption(QStringLiteral("STARTTLS"), "startTls");

	iprm::CSelectionParam legacy;
	legacy.SetSelectionConstraints(&options);
	QVERIFY(Read(legacy, Write(*selectionPtr)));
	QCOMPARE(legacy.GetSelectedOptionIndex(), 1);

	// A selection read from such a file is ignored: the settings file holds the selection
	legacy.SetSelectedOptionIndex(0);
	QVERIFY(Read(*selectionPtr, Write(legacy)));
	QCOMPARE(selectionPtr->GetSelectedOptionIndex(), 1);
	QCOMPARE(settingsPtr->setCount, 0);
}


void CScriptedSettingsTest::testSelection_OptionsForAnOlderVersion()
{
	SettingsPtr settingsPtr;
	settingsPtr->InitComponent();
	SelectionPtr selectionPtr = CreateSelection(settingsPtr, QByteArray(), nullptr, true);
	CComponentEnd selectionEnd(*selectionPtr);

	// An older version keeps the options with the selection (imtcom::CStaticOptionList): it reads them from the file
	iprm::COptionsManager legacy;
	legacy.SetSelectionSerialized(true);

	iser::CCompactXmlMemWriteArchive writeArchive(nullptr, false);
	QVERIFY(selectionPtr->Serialize(writeArchive));
	const QByteArray xml = writeArchive.GetString();

	iser::CCompactXmlMemReadArchive readArchive(xml, false);
	QVERIFY(legacy.Serialize(readArchive));
	QCOMPARE(legacy.GetOptionsCount(), selectionPtr->GetOptionsCount());
	for (int index = 0; index < legacy.GetOptionsCount(); ++index){
		QCOMPARE(legacy.GetOptionId(index), selectionPtr->GetOptionId(index));
		QCOMPARE(legacy.GetOptionName(index), selectionPtr->GetOptionName(index));
	}
	QCOMPARE(legacy.GetSelectedOptionIndex(), selectionPtr->GetSelectedOptionIndex());

	// The file of the older version is read; its selection and options are ignored
	QVERIFY(legacy.SetSelectedOptionIndex(0));
	iser::CCompactXmlMemWriteArchive legacyWriteArchive(nullptr, false);
	QVERIFY(legacy.Serialize(legacyWriteArchive));
	iser::CCompactXmlMemReadArchive legacyReadArchive(legacyWriteArchive.GetString(), false);
	QVERIFY(selectionPtr->Serialize(legacyReadArchive));
	QCOMPARE(selectionPtr->GetSelectedOptionIndex(), 1);
	QCOMPARE(settingsPtr->setCount, 0);

	// The same in a binary archive, read as it is written (a copy through an archive)
	QVERIFY(Read(*selectionPtr, Write(*selectionPtr)));

	// Without ArchiveOptions an older version keeping its options does not read the file
	SelectionPtr plainPtr = CreateSelection(settingsPtr);
	CComponentEnd plainEnd(*plainPtr);
	iser::CCompactXmlMemWriteArchive plainWriteArchive(nullptr, false);
	QVERIFY(plainPtr->Serialize(plainWriteArchive));
	iser::CCompactXmlMemReadArchive plainReadArchive(plainWriteArchive.GetString(), false);
	iprm::COptionsManager otherLegacy;
	otherLegacy.SetSelectionSerialized(true);
	QVERIFY(!otherLegacy.Serialize(plainReadArchive));
}


void CScriptedSettingsTest::testSelection_CopyFromById()
{
	SettingsPtr settingsPtr;
	settingsPtr->InitComponent();
	SelectionPtr selectionPtr = CreateSelection(settingsPtr);
	CComponentEnd selectionEnd(*selectionPtr);

	// The options of the source in another order
	iprm::COptionsManager options;
	options.InsertOption(QStringLiteral("STARTTLS"), "startTls");
	options.InsertOption(QStringLiteral("None"), "none");

	iprm::CSelectionParam source;
	source.SetSelectionConstraints(&options);
	QVERIFY(source.SetSelectedOptionIndex(1));

	QVERIFY(selectionPtr->CopyFrom(source));
	QCOMPARE(settingsPtr->GetFileValue().toString(), QStringLiteral("none"));

	// An option the schema does not have is refused
	iprm::COptionsManager otherOptions;
	otherOptions.InsertOption(QStringLiteral("TLS 1.3"), "tls13");
	iprm::CSelectionParam otherSource;
	otherSource.SetSelectionConstraints(&otherOptions);
	QVERIFY(otherSource.SetSelectedOptionIndex(0));
	imtsettings::CScriptedSelectionParamComp& adapter = *selectionPtr;
	QVERIFY(!adapter.imtsettings::CScriptedSelectionParamComp::CopyFrom(otherSource));
	QCOMPARE(settingsPtr->GetFileValue().toString(), QStringLiteral("none"));

	// The model wrapper (TCopySerializedWrap) copies a refused object by the archive then: the selection read is
	// ignored, nothing is changed
	selectionPtr->CopyFrom(otherSource);
	QCOMPARE(settingsPtr->GetFileValue().toString(), QStringLiteral("none"));
	QCOMPARE(settingsPtr->setCount, 1);

	// Without options of the source by the index
	iprm::CSelectionParam indexSource;
	QVERIFY(indexSource.SetSelectedOptionIndex(2));
	QVERIFY(selectionPtr->CopyFrom(indexSource));
	QCOMPARE(settingsPtr->GetFileValue().toString(), QStringLiteral("startTls"));
}


void CScriptedSettingsTest::testScript_PathsByTheLocations()
{
	QFile scriptFile(QStringLiteral(SETTINGS_MODEL_SCRIPT_PATH));
	QVERIFY2(scriptFile.open(QIODevice::ReadOnly), SETTINGS_MODEL_SCRIPT_PATH);

	const QByteArray schema = R"({"schemaVersion": 1, "file": "Product/Server/Settings.json", "parameters": [
		{"id": "Backup", "type": "group", "parameters": [
			{"id": "Folder", "type": "path", "pathType": "directory", "default": "Product/Backups", "legacyPath": "Backup/Folder"}
		]}
	]})";

	imtsettings::CSettingsScript script;
	QString errorMessage;
	QVERIFY2(script.SetScripts(QString::fromUtf8(scriptFile.readAll()), schema, errorMessage), qPrintable(errorMessage));

	// Native separators, as the hosts can give them
	script.SetLocations(
				QDir::toNativeSeparators(QStringLiteral("C:/Data")),
				QDir::toNativeSeparators(QStringLiteral("C:/Data/Product/Server/Settings.xml")));

	// A relative path of the legacy settings is relative to their folder
	const QByteArray legacy = R"(<?xml version="1.0"?><Acf><Parameters><Parameter Id="Backup"><Parameters>)"
				R"(<Parameter Id="Folder" Path="../Backups/Daily"/></Parameters></Parameter></Parameters></Acf>)";
	QJsonObject values;
	imtsettings::CSettingsScript::ValuesSource source = imtsettings::CSettingsScript::VS_DEFAULTS;
	QStringList warnings;
	QVERIFY2(script.LoadValues(QByteArray(), legacy, values, source, warnings, errorMessage), qPrintable(errorMessage));
	QCOMPARE(source, imtsettings::CSettingsScript::VS_LEGACY);
	QCOMPARE(warnings, QStringList());
	QCOMPARE(values.value("Backup").toObject().value("Folder").toString(), QStringLiteral("Product/Backups/Daily"));

	// An absolute path in the settings location is kept relative to it
	QVERIFY2(script.SetValue(values, "Backup/Folder", QStringLiteral("c:\\data\\Archive"), errorMessage), qPrintable(errorMessage));
	QCOMPARE(values.value("Backup").toObject().value("Folder").toString(), QStringLiteral("Archive"));

	QVERIFY(!script.SetValue(values, "Backup/Folder", QStringLiteral("D:\\Archive"), errorMessage));
	QVERIFY2(errorMessage.contains(QStringLiteral("is out of the settings location")), qPrintable(errorMessage));
	QCOMPARE(values.value("Backup").toObject().value("Folder").toString(), QStringLiteral("Archive"));

	// The GUI gets the absolute path
	QJsonObject representation;
	QVERIFY2(script.GetRepresentation(values, representation, errorMessage), qPrintable(errorMessage));
	const QJsonObject group = QJsonDocument::fromJson(representation.value("parameters").toArray().at(0).toObject().value("data").toString().toUtf8()).object();
	const QJsonObject parameter = group.value("parameters").toArray().at(0).toObject();
	QCOMPARE(parameter.value("typeId").toString(), QStringLiteral("FileNameParam"));
	const QJsonObject data = QJsonDocument::fromJson(parameter.value("data").toString().toUtf8()).object();
	QCOMPARE(data.value("path").toString(), QStringLiteral("C:/Data/Archive"));
	QCOMPARE(data.value("pathType").toInt(), 2);
}


void CScriptedSettingsTest::testFileName_RelativeToTheDataLocation()
{
	PathSettingsPtr settingsPtr;
	settingsPtr->InitComponent();
	FileNamePtr fileNamePtr = CreateFileName(settingsPtr);
	CComponentEnd fileNameEnd(*fileNamePtr);

	QCOMPARE(fileNamePtr->GetPath(), s_location + QStringLiteral("/Backups"));

	settingsPtr->value = QStringLiteral(".");
	QCOMPARE(fileNamePtr->GetPath(), s_location);

	settingsPtr->value = s_otherFolder;
	QCOMPARE(fileNamePtr->GetPath(), s_otherFolder);

	settingsPtr->value = QString();
	QCOMPARE(fileNamePtr->GetPath(), QString());
}


void CScriptedSettingsTest::testFileName_PathTypeOfTheSchema()
{
	PathSettingsPtr settingsPtr;
	settingsPtr->InitComponent();
	FileNamePtr fileNamePtr = CreateFileName(settingsPtr);
	CComponentEnd fileNameEnd(*fileNamePtr);

	QCOMPARE(fileNamePtr->GetPathType(), int(ifile::IFileNameParam::PT_DIRECTORY));

	settingsPtr->pathType = QStringLiteral("file");
	QCOMPARE(fileNamePtr->GetPathType(), int(ifile::IFileNameParam::PT_FILE));
}


void CScriptedSettingsTest::testFileName_SetPath()
{
	PathSettingsPtr settingsPtr;
	settingsPtr->InitComponent();
	FileNamePtr fileNamePtr = CreateFileName(settingsPtr);
	CComponentEnd fileNameEnd(*fileNamePtr);

	// The settings get the path with "/"; the schema keeps it relative if it is in the folder of the settings
	fileNamePtr->SetPath(QDir::toNativeSeparators(s_otherFolder + QStringLiteral("/Daily")));
	QCOMPARE(settingsPtr->setCount, 1);
	QCOMPARE(settingsPtr->value.toString(), s_otherFolder + QStringLiteral("/Daily"));
	QCOMPARE(fileNamePtr->GetPath(), s_otherFolder + QStringLiteral("/Daily"));

	// The same path in another form is not set again
	fileNamePtr->SetPath(s_otherFolder + QStringLiteral("/./Daily/"));
	QCOMPARE(settingsPtr->setCount, 1);

	settingsPtr->value = QStringLiteral("Backups");
	fileNamePtr->SetPath(s_location + QStringLiteral("/Backups"));
	QCOMPARE(settingsPtr->setCount, 1);
}


void CScriptedSettingsTest::testFileName_WithoutSettings()
{
	PathSettingsPtr settingsPtr;
	settingsPtr->isAvailable = false;
	settingsPtr->InitComponent();

	FolderPtr referencePtr;
	referencePtr->InitComponent();
	referencePtr->SetPath(s_location);

	FileNamePtr fileNamePtr = CreateFileName(settingsPtr, &referencePtr);
	CComponentEnd fileNameEnd(*fileNamePtr);

	QCOMPARE(fileNamePtr->GetPath(), s_location + QStringLiteral("/Logs/SecurityAudit.log"));
	QCOMPARE(fileNamePtr->GetPathType(), int(ifile::IFileNameParam::PT_FILE));

	fileNamePtr->SetPath(s_otherFolder);
	QCOMPARE(settingsPtr->setCount, 0);
	QCOMPARE(fileNamePtr->GetPath(), s_location + QStringLiteral("/Logs/SecurityAudit.log"));
}


void CScriptedSettingsTest::testFileName_SerializedAbsolute()
{
	PathSettingsPtr settingsPtr;
	settingsPtr->InitComponent();
	FileNamePtr fileNamePtr = CreateFileName(settingsPtr);
	CComponentEnd fileNameEnd(*fileNamePtr);

	// As ifile::CFileNameParam reads it: the absolute path
	const QByteArray data = Write(*fileNamePtr);
	QVERIFY(!data.isEmpty());

	ifile::CFileNameParam fileNameParam;
	QVERIFY(Read(fileNameParam, data));
	QCOMPARE(fileNameParam.GetPath(), s_location + QStringLiteral("/Backups"));

	// A path read from the ACF serialization is ignored
	ifile::CFileNameParam otherParam;
	otherParam.SetPath(s_otherFolder);
	QVERIFY(Read(*fileNamePtr, Write(otherParam)));
	QCOMPARE(settingsPtr->setCount, 0);
	QCOMPARE(fileNamePtr->GetPath(), s_location + QStringLiteral("/Backups"));
}


void CScriptedSettingsTest::testFileName_CopyFrom()
{
	PathSettingsPtr settingsPtr;
	settingsPtr->InitComponent();
	FileNamePtr fileNamePtr = CreateFileName(settingsPtr);
	CComponentEnd fileNameEnd(*fileNamePtr);

	ifile::CFileNameParam source;
	source.SetPath(s_otherFolder);
	QVERIFY(fileNamePtr->CopyFrom(source));
	QCOMPARE(settingsPtr->value.toString(), s_otherFolder);

	settingsPtr->isRefusing = true;
	source.SetPath(s_otherFolder + QStringLiteral("/Refused"));
	QVERIFY(!fileNamePtr->imtsettings::CScriptedFileNameParamComp::CopyFrom(source));
	QCOMPARE(settingsPtr->value.toString(), s_otherFolder);

	QVERIFY(!fileNamePtr->imtsettings::CScriptedFileNameParamComp::CopyFrom(iprm::CSelectionParam()));
}


void CScriptedSettingsTest::testFileName_ChangeIsNotified()
{
	PathSettingsPtr settingsPtr;
	settingsPtr->InitComponent();
	FileNamePtr fileNamePtr = CreateFileName(settingsPtr);
	CComponentEnd fileNameEnd(*fileNamePtr);

	imod::IModel* modelPtr = dynamic_cast<imod::IModel*>(fileNamePtr.get());
	QVERIFY(modelPtr != nullptr);

	CChangeCounter counter;
	QVERIFY(modelPtr->AttachObserver(&counter));

	QVERIFY(settingsPtr->SetValue(s_folderPath, QJsonValue(QStringLiteral("Other"))));
	QVERIFY(counter.count > 0);
	QCOMPARE(fileNamePtr->GetPath(), s_location + QStringLiteral("/Other"));

	modelPtr->DetachObserver(&counter);
}


void CScriptedSettingsTest::testScript_Schedule()
{
	QFile scriptFile(QStringLiteral(SETTINGS_MODEL_SCRIPT_PATH));
	QVERIFY2(scriptFile.open(QIODevice::ReadOnly), SETTINGS_MODEL_SCRIPT_PATH);

	const QByteArray schema = R"({"schemaVersion": 1, "file": "Product/Server/Settings.json", "parameters": [
		{"id": "Backup", "type": "group", "parameters": [
			{"id": "Schedule", "name": "Scheduler", "type": "schedule", "default": {"startTime": "2020-01-01T04:00", "interval": 86400},
				"legacyPath": "Backup/SchedulerParams"}
		]}
	]})";

	imtsettings::CSettingsScript script;
	QString errorMessage;
	QVERIFY2(script.SetScripts(QString::fromUtf8(scriptFile.readAll()), schema, errorMessage), qPrintable(errorMessage));

	// The schedule of imtapp::CSchedulerParams in the legacy settings
	const QByteArray legacy = R"(<?xml version="1.0"?><Acf><Parameters><Parameter Id="Backup"><Parameters>)"
				R"(<Parameter Id="SchedulerParams" Interval="604800" StartTime="15-03-2021 02:30"/></Parameters></Parameter></Parameters></Acf>)";
	QJsonObject values;
	imtsettings::CSettingsScript::ValuesSource source = imtsettings::CSettingsScript::VS_DEFAULTS;
	QStringList warnings;
	QVERIFY2(script.LoadValues(QByteArray(), legacy, values, source, warnings, errorMessage), qPrintable(errorMessage));
	QCOMPARE(source, imtsettings::CSettingsScript::VS_LEGACY);
	QCOMPARE(warnings, QStringList());
	const QJsonObject expected{{"startTime", "2021-03-15T02:30"}, {"interval", 604800}};
	QCOMPARE(values.value("Backup").toObject().value("Schedule").toObject(), expected);

	// An interval without a start time, a negative interval and a day out of the month are refused
	QVERIFY(!script.SetValue(values, "Backup/Schedule", QJsonObject{{"startTime", ""}, {"interval", 3600}}, errorMessage));
	QVERIFY2(errorMessage.contains(QStringLiteral("needs a start time")), qPrintable(errorMessage));
	QVERIFY(!script.SetValue(values, "Backup/Schedule", QJsonObject{{"startTime", "2021-03-15T02:30"}, {"interval", -1}}, errorMessage));
	QVERIFY(!script.SetValue(values, "Backup/Schedule", QJsonObject{{"startTime", "31-02-2021 02:30"}, {"interval", 0}}, errorMessage));
	QCOMPARE(values.value("Backup").toObject().value("Schedule").toObject(), expected);

	// Off without a start time
	QJsonObject offValues = values;
	QVERIFY2(script.SetValue(offValues, "Backup/Schedule", QJsonObject{{"startTime", ""}, {"interval", 0}}, errorMessage), qPrintable(errorMessage));
	QCOMPARE(offValues.value("Backup").toObject().value("Schedule").toObject().value("interval").toInt(), 0);

	// The GUI gets the start time as the representation controller of the schedule gives it
	QJsonObject representation;
	QVERIFY2(script.GetRepresentation(values, representation, errorMessage), qPrintable(errorMessage));
	const QJsonObject group = QJsonDocument::fromJson(representation.value("parameters").toArray().at(0).toObject().value("data").toString().toUtf8()).object();
	const QJsonObject parameter = group.value("parameters").toArray().at(0).toObject();
	QCOMPARE(parameter.value("typeId").toString(), QStringLiteral("SchedulerParam"));
	const QJsonObject data = QJsonDocument::fromJson(parameter.value("data").toString().toUtf8()).object();
	QCOMPARE(data.value("startTime").toString(), QStringLiteral("15-03-2021 02:30"));
	QCOMPARE(data.value("interval").toInt(), 604800);

	// ... and gives it back so
	QJsonObject changedData = data;
	changedData.insert("startTime", QStringLiteral("01-01-2000 06:00"));
	changedData.insert("interval", 2592000);
	QJsonObject changedParameter = parameter;
	changedParameter.insert("data", QString::fromUtf8(QJsonDocument(changedData).toJson(QJsonDocument::Compact)));
	QJsonObject changedGroup{{"parameters", QJsonArray{changedParameter}}};
	QJsonObject changedRepresentation{{"parameters", QJsonArray{QJsonObject{{"id", "Backup"}, {"data", QString::fromUtf8(QJsonDocument(changedGroup).toJson(QJsonDocument::Compact))}}}}};
	QMap<QByteArray, QByteArray> secrets;
	QVERIFY2(script.ApplyRepresentation(changedRepresentation, values, secrets, errorMessage), qPrintable(errorMessage));
	const QJsonObject changed{{"startTime", "2000-01-01T06:00"}, {"interval", 2592000}};
	QCOMPARE(values.value("Backup").toObject().value("Schedule").toObject(), changed);
}


void CScriptedSettingsTest::testScript_RestartOfTheChanges()
{
	QFile scriptFile(QStringLiteral(SETTINGS_MODEL_SCRIPT_PATH));
	QVERIFY2(scriptFile.open(QIODevice::ReadOnly), SETTINGS_MODEL_SCRIPT_PATH);

	const QByteArray schema = R"({"schemaVersion": 1, "file": "Product/Server/Settings.json", "parameters": [
		{"id": "Server", "type": "group", "parameters": [
			{"id": "Port", "type": "integer", "default": 7788, "min": 1, "max": 65535},
			{"id": "Threads", "type": "integer", "default": 4, "min": 1, "max": 64, "restart": true}
		]}
	]})";

	imtsettings::CSettingsScript script;
	QString errorMessage;
	QVERIFY2(script.SetScripts(QString::fromUtf8(scriptFile.readAll()), schema, errorMessage), qPrintable(errorMessage));

	const auto representation = [](const QString& id, int value){
		const QJsonObject parameter{{"id", id}, {"data", QString::fromUtf8(QJsonDocument(QJsonObject{{"value", value}}).toJson(QJsonDocument::Compact))}};
		const QJsonObject group{{"parameters", QJsonArray{parameter}}};

		return QJsonObject{{"parameters", QJsonArray{QJsonObject{{"id", "Server"}, {"data", QString::fromUtf8(QJsonDocument(group).toJson(QJsonDocument::Compact))}}}}};
	};

	// A parameter the application takes on the fly
	QJsonObject values{{"Server", QJsonObject{{"Port", 7788}, {"Threads", 4}}}};
	QMap<QByteArray, QByteArray> secrets;
	QStringList restartPaths{QStringLiteral("old")};
	bool isRestartKnown = false;
	QVERIFY2(script.ApplyRepresentation(representation("Port", 7790), values, secrets, errorMessage, &restartPaths, &isRestartKnown), qPrintable(errorMessage));
	QVERIFY(isRestartKnown);
	QCOMPARE(restartPaths, QStringList());

	// ... and one it takes at its start
	QVERIFY2(script.ApplyRepresentation(representation("Threads", 8), values, secrets, errorMessage, &restartPaths, &isRestartKnown), qPrintable(errorMessage));
	QCOMPARE(restartPaths, QStringList{QStringLiteral("Server/Threads")});
	QCOMPARE(values.value("Server").toObject().value("Threads").toInt(), 8);

	// The same value again is no change
	QVERIFY2(script.ApplyRepresentation(representation("Threads", 8), values, secrets, errorMessage, &restartPaths, &isRestartKnown), qPrintable(errorMessage));
	QCOMPARE(restartPaths, QStringList());
}


void CScriptedSettingsTest::testScript_FormerDefaultsReplaced()
{
	QFile scriptFile(QStringLiteral(SETTINGS_MODEL_SCRIPT_PATH));
	QVERIFY2(scriptFile.open(QIODevice::ReadOnly), SETTINGS_MODEL_SCRIPT_PATH);

	// The default of the session lifetime changed in this version of the schema from a day to eight hours
	const QByteArray schema = R"({"schemaVersion": 1, "file": "Product/Server/Settings.json", "parameters": [
		{"id": "Sessions", "type": "group", "parameters": [
			{"id": "SessionLifetime", "type": "integer", "default": 28800, "min": 60, "replacesDefaults": [86400]},
			{"id": "AccessTokenLifetime", "type": "integer", "default": 3600, "min": 60}
		]}
	]})";

	imtsettings::CSettingsScript script;
	QString errorMessage;
	QVERIFY2(script.SetScripts(QString::fromUtf8(scriptFile.readAll()), schema, errorMessage), qPrintable(errorMessage));

	const QByteArray formerFile = R"({"formatVersion": 1, "values": {"Sessions": {"SessionLifetime": 86400, "AccessTokenLifetime": 1800}}})";
	QJsonObject values;
	imtsettings::CSettingsScript::ValuesSource source = imtsettings::CSettingsScript::VS_DEFAULTS;
	QStringList warnings;
	QStringList legacyAdded;
	QStringList defaultsReplaced;
	QVERIFY2(script.LoadValues(formerFile, QByteArray(), values, source, warnings, errorMessage, nullptr, &legacyAdded, &defaultsReplaced), qPrintable(errorMessage));
	QCOMPARE(source, imtsettings::CSettingsScript::VS_FILE);
	QCOMPARE(defaultsReplaced, QStringList{QStringLiteral("Sessions/SessionLifetime")});
	QCOMPARE(values.value("Sessions").toObject().value("SessionLifetime").toInt(), 28800);
	QCOMPARE(values.value("Sessions").toObject().value("AccessTokenLifetime").toInt(), 1800);

	// The file written with them: nothing to replace any more
	QByteArray writtenFile;
	QVERIFY2(script.SerializeValues(values, writtenFile, errorMessage), qPrintable(errorMessage));
	QVERIFY2(script.LoadValues(writtenFile, QByteArray(), values, source, warnings, errorMessage, nullptr, &legacyAdded, &defaultsReplaced), qPrintable(errorMessage));
	QVERIFY(defaultsReplaced.isEmpty());
	QCOMPARE(values.value("Sessions").toObject().value("SessionLifetime").toInt(), 28800);

	// A former default that is the current one: the schema is refused
	const QByteArray wrongSchema = R"({"schemaVersion": 1, "parameters": [
		{"id": "SessionLifetime", "type": "integer", "default": 28800, "replacesDefaults": [28800]}
	]})";
	imtsettings::CSettingsScript wrongScript;
	scriptFile.seek(0);
	QVERIFY(!wrongScript.SetScripts(QString::fromUtf8(scriptFile.readAll()), wrongSchema, errorMessage));
	QVERIFY2(errorMessage.contains(QStringLiteral("is its current default")), qPrintable(errorMessage));
}


void CScriptedSettingsTest::testSchedule_ReadAndDefaults()
{
	ScheduleSettingsPtr settingsPtr;
	settingsPtr->InitComponent();
	SchedulePtr schedulePtr = CreateSchedule(settingsPtr);
	CComponentEnd scheduleEnd(*schedulePtr);

	QCOMPARE(schedulePtr->GetStartTime(), StartTime("01-01-2020 04:00"));
	QCOMPARE(schedulePtr->GetInterval(), 86400);

	// Off without a start time
	settingsPtr->value = QJsonObject{{"startTime", ""}, {"interval", 0}};
	QVERIFY(!schedulePtr->GetStartTime().isValid());
	QCOMPARE(schedulePtr->GetInterval(), 0);

	// Without the settings: the defaults
	settingsPtr->isAvailable = false;
	QCOMPARE(schedulePtr->GetStartTime(), StartTime("01-01-2021 03:30"));
	QCOMPARE(schedulePtr->GetInterval(), 604800);

	schedulePtr->SetInterval(86400);
	QCOMPARE(settingsPtr->setCount, 0);
	QCOMPARE(schedulePtr->GetInterval(), 604800);
}


void CScriptedSettingsTest::testSchedule_ChangedTogether()
{
	ScheduleSettingsPtr settingsPtr;
	settingsPtr->InitComponent();
	SchedulePtr schedulePtr = CreateSchedule(settingsPtr);
	CComponentEnd scheduleEnd(*schedulePtr);

	// A change of one keeps the other one
	schedulePtr->SetInterval(604800);
	QCOMPARE(settingsPtr->setCount, 1);
	QCOMPARE(settingsPtr->value.toObject(), (QJsonObject{{"startTime", "2020-01-01T04:00"}, {"interval", 604800}}));

	schedulePtr->SetStartTime(StartTime("01-01-2000 05:15"));
	QCOMPARE(settingsPtr->setCount, 2);
	QCOMPARE(settingsPtr->value.toObject(), (QJsonObject{{"startTime", "2000-01-01T05:15"}, {"interval", 604800}}));

	// The same schedule is not set again; to the minute
	QDateTime sameTime = StartTime("01-01-2000 05:15").addSecs(20);
	schedulePtr->SetStartTime(sameTime);
	schedulePtr->SetInterval(604800);
	QCOMPARE(settingsPtr->setCount, 2);

	// Refused by the schema: nothing is changed
	schedulePtr->SetStartTime(QDateTime());
	QCOMPARE(settingsPtr->setCount, 2);
	QCOMPARE(schedulePtr->GetStartTime(), StartTime("01-01-2000 05:15"));
}


void CScriptedSettingsTest::testSchedule_SerializedAsSchedulerParams()
{
	ScheduleSettingsPtr settingsPtr;
	settingsPtr->InitComponent();
	SchedulePtr schedulePtr = CreateSchedule(settingsPtr);
	CComponentEnd scheduleEnd(*schedulePtr);

	// As imtapp::CSchedulerParams reads it
	const QByteArray data = Write(*schedulePtr);
	QVERIFY(!data.isEmpty());

	imtapp::CSchedulerParams schedulerParams;
	QVERIFY(Read(schedulerParams, data));
	QCOMPARE(schedulerParams.GetStartTime(), StartTime("01-01-2020 04:00"));
	QCOMPARE(schedulerParams.GetInterval(), 86400);

	// A schedule read from the ACF serialization is ignored
	imtapp::CSchedulerParams otherParams;
	otherParams.SetStartTime(StartTime("02-02-2022 22:22"));
	otherParams.SetInterval(60);
	QVERIFY(Read(*schedulePtr, Write(otherParams)));
	QCOMPARE(settingsPtr->setCount, 0);
	QCOMPARE(schedulePtr->GetInterval(), 86400);
}


void CScriptedSettingsTest::testSchedule_CopyFrom()
{
	ScheduleSettingsPtr settingsPtr;
	settingsPtr->InitComponent();
	SchedulePtr schedulePtr = CreateSchedule(settingsPtr);
	CComponentEnd scheduleEnd(*schedulePtr);

	imtapp::CSchedulerParams source;
	source.SetStartTime(StartTime("01-01-2000 06:00"));
	source.SetInterval(2592000);
	QVERIFY(schedulePtr->CopyFrom(source, istd::IChangeable::CM_STRICT));
	QCOMPARE(settingsPtr->value.toObject(), (QJsonObject{{"startTime", "2000-01-01T06:00"}, {"interval", 2592000}}));

	// Refused by the schema
	imtapp::CSchedulerParams refused;
	refused.SetInterval(3600);
	QVERIFY(!schedulePtr->imtsettings::CScriptedSchedulerParamsComp::CopyFrom(refused));
	QCOMPARE(schedulePtr->GetInterval(), 2592000);

	QVERIFY(!schedulePtr->imtsettings::CScriptedSchedulerParamsComp::CopyFrom(iprm::CSelectionParam()));
}


void CScriptedSettingsTest::testSchedule_ChangeIsNotified()
{
	ScheduleSettingsPtr settingsPtr;
	settingsPtr->InitComponent();
	SchedulePtr schedulePtr = CreateSchedule(settingsPtr);
	CComponentEnd scheduleEnd(*schedulePtr);

	imod::IModel* modelPtr = dynamic_cast<imod::IModel*>(schedulePtr.get());
	QVERIFY(modelPtr != nullptr);

	CChangeCounter counter;
	QVERIFY(modelPtr->AttachObserver(&counter));

	QVERIFY(settingsPtr->SetValue(s_schedulePath, QJsonObject{{"startTime", "2020-01-01T04:00"}, {"interval", 0}}));
	QVERIFY(counter.count > 0);
	QCOMPARE(schedulePtr->GetInterval(), 0);

	modelPtr->DetachObserver(&counter);
}


void CScriptedSettingsTest::testSettings_ExternalChangeKeptBySetValue()
{
	CSettingsFixture fixture;
	QCOMPARE(fixture.GetValue("Group/First"), 1);
	QCOMPARE(fixture.GetValue("Group/Second"), 2);
	QVERIFY(QFile::exists(fixture.GetFilePath()));

	imod::IModel* modelPtr = dynamic_cast<imod::IModel*>(fixture.settingsPtr.get());
	QVERIFY(modelPtr != nullptr);
	CChangeCounter counter;
	QVERIFY(modelPtr->AttachObserver(&counter));
	counter.count = 0;

	// The event loop does not run between them: the watcher has not read the file
	QVERIFY(fixture.ChangeFileValue(QStringLiteral("First"), 10));
	QVERIFY(fixture.SetValue("Group/Second", 20));

	QCOMPARE(fixture.GetValue("Group/First"), 10);
	QCOMPARE(fixture.GetValue("Group/Second"), 20);
	QCOMPARE(fixture.GetFileGroup().value("First").toInt(), 10);
	QCOMPARE(fixture.GetFileGroup().value("Second").toInt(), 20);

	// The change of the other program and the own one
	QCOMPARE(counter.count, 2);

	// The value in memory is not the one of the file any more: it is written, not taken for unchanged
	QVERIFY(fixture.ChangeFileValue(QStringLiteral("First"), 30));
	QVERIFY(fixture.SetValue("Group/First", 10));
	QCOMPARE(fixture.GetFileGroup().value("First").toInt(), 10);

	modelPtr->DetachObserver(&counter);
}


void CScriptedSettingsTest::testSettings_UnreadableFileNotWrittenOver()
{
	CSettingsFixture fixture;
	QCOMPARE(fixture.GetValue("Group/First"), 1);
	const QByteArray content = fixture.ReadFile();
	QVERIFY(!content.isEmpty());

	// Being written in place by another program
	const QByteArray incompleteContent = content.left(content.size() / 2);
	QVERIFY(fixture.WriteFile(incompleteContent));

	QString errorMessage;
	QVERIFY(!fixture.SetValue("Group/Second", 20, &errorMessage));
	QVERIFY2(errorMessage.contains(QStringLiteral("could not be read")), qPrintable(errorMessage));
	QCOMPARE(fixture.ReadFile(), incompleteContent);
	QCOMPARE(fixture.GetValue("Group/Second"), 2);

	QVERIFY(fixture.WriteFile(content));
	QVERIFY2(fixture.SetValue("Group/Second", 20, &errorMessage), qPrintable(errorMessage));
	QCOMPARE(fixture.GetFileGroup().value("Second").toInt(), 20);
}


void CScriptedSettingsTest::testSettings_FolderCreatedAtTheStartIsWatched()
{
	CSettingsFixture fixture;
	QCOMPARE(fixture.GetValue("Group/First"), 1);
	QVERIFY(QFile::exists(fixture.GetFilePath()));

	// Changed before the event loop runs, i.e. before the new folder is watched
	QVERIFY(fixture.ChangeFileValue(QStringLiteral("First"), 10));
	QTRY_COMPARE_WITH_TIMEOUT(fixture.GetValue("Group/First"), 10, 10000);

	// Watched from then on
	QTest::qWait(300);
	QVERIFY(fixture.ChangeFileValue(QStringLiteral("First"), 11));
	QTRY_COMPARE_WITH_TIMEOUT(fixture.GetValue("Group/First"), 11, 10000);
}


namespace
{


const QString s_schemaFileName = QStringLiteral("settings/schema.json");


// Settings resources <application>.settingsResources.zip in the folder with the given files
bool WriteArchive(const QDir& folder, const QString& application, const QStringList& fileNames)
{
	QuaZip zip(folder.absoluteFilePath(application + QStringLiteral(".settingsResources.zip")));
	if (!zip.open(QuaZip::mdCreate)){
		return false;
	}

	for (const QString& fileName : fileNames){
		QuaZipFile file(&zip);
		if (!file.open(QIODevice::WriteOnly, QuaZipNewInfo(fileName))){
			return false;
		}

		file.write("{}");
		file.close();
	}

	zip.close();

	return zip.getZipError() == 0;
}


bool WriteBinary(const QDir& folder, const QString& fileName)
{
	QFile file(folder.absoluteFilePath(fileName));

	return file.open(QIODevice::WriteOnly) && file.write("binary") > 0;
}


QStringList ApplicationNames(const QStringList& archives)
{
	QStringList names;
	for (const QString& archive : archives){
		names.append(imtsettings::CSettingsResources::GetArchiveApplicationName(archive));
	}

	return names;
}


} // namespace


void CScriptedSettingsTest::testArchives_OfTheApplicationsInTheFolder()
{
	// A package of one server with the archives of all servers of the build folder: that of the server is taken
	QTemporaryDir folderDir;
	QVERIFY(folderDir.isValid());
	const QDir folder(folderDir.path());
	QVERIFY(WriteArchive(folder, "ServerPg", {s_schemaFileName}));
	QVERIFY(WriteArchive(folder, "ServerSl", {s_schemaFileName}));
	QVERIFY(WriteArchive(folder, "ServerSlTest", {s_schemaFileName}));
	QVERIFY(WriteBinary(folder, "ServerSl.exe"));
	QVERIFY(WriteBinary(folder, "Configurator.exe"));

	QCOMPARE(ApplicationNames(imtsettings::CSettingsResources::FindArchivesInFolder(folder.path(), s_schemaFileName)), QStringList({"ServerSl"}));

	// The build folder: all servers are there, by name; a binary without extension (Linux) counts too
	QVERIFY(WriteBinary(folder, "ServerPg"));
	QCOMPARE(ApplicationNames(imtsettings::CSettingsResources::FindArchivesInFolder(folder.path(), s_schemaFileName)), QStringList({"ServerPg", "ServerSl"}));
}


void CScriptedSettingsTest::testArchives_AllWithoutApplications()
{
	// A package of the configurator alone: no server binary, the archives are taken as before
	QTemporaryDir folderDir;
	QVERIFY(folderDir.isValid());
	const QDir folder(folderDir.path());
	QVERIFY(WriteArchive(folder, "ServerSl", {s_schemaFileName}));
	QVERIFY(WriteArchive(folder, "ServerPg", {s_schemaFileName}));
	QVERIFY(WriteBinary(folder, "Configurator.exe"));

	QCOMPARE(ApplicationNames(imtsettings::CSettingsResources::FindArchivesInFolder(folder.path(), s_schemaFileName)), QStringList({"ServerPg", "ServerSl"}));
	QVERIFY(imtsettings::CSettingsResources::FindArchivesInFolder(folder.path() + "/missing", s_schemaFileName).isEmpty());
}


void CScriptedSettingsTest::testArchives_OnlyWithTheFile()
{
	// An archive without a schema is not one of the settings by schema, even with its binary
	QTemporaryDir folderDir;
	QVERIFY(folderDir.isValid());
	const QDir folder(folderDir.path());
	QVERIFY(WriteArchive(folder, "Agent", {"SettingsConfigurator.qml"}));
	QVERIFY(WriteBinary(folder, "Agent.exe"));
	QVERIFY(WriteArchive(folder, "Server", {"SettingsConfigurator.qml", s_schemaFileName}));

	QCOMPARE(ApplicationNames(imtsettings::CSettingsResources::FindArchivesInFolder(folder.path(), s_schemaFileName)), QStringList({"Server"}));
	QCOMPARE(ApplicationNames(imtsettings::CSettingsResources::FindArchivesInFolder(folder.path(), "SettingsConfigurator.qml")), QStringList({"Agent"}));
}


I_ADD_TEST(CScriptedSettingsTest);


