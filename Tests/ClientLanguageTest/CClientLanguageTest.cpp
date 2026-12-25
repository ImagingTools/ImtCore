// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "CClientLanguageTest.h"


// STL includes
#include <memory>

// Qt includes
#include <QtQml/QQmlComponent>
#include <QtQml/QQmlEngine>
#include <QtQuick/QQuickItem>
#include <QtTest/QtTest>

// ACF includes
#include <icomp/TSimComponentWrap.h>
#include <iprm/CEnableableParamComp.h>
#include <iqt/CTranslationManagerComp.h>
#include <itest/CStandardTestExecutor.h>

// ImtCore includes
#include <imthttp/Test/TSimModelComponentPtr.h>
#include <imtqml/CClientUserContextComp.h>
#include <imtqml/IQuickObject.h>


/**
	Gives the item of the test as the main QML item of the client.
*/
class CSimQuickObjectComp:
			public icomp::CComponentBase,
			virtual public imtqml::IQuickObject
{
public:
	typedef icomp::CComponentBase BaseClass;

	I_BEGIN_COMPONENT(CSimQuickObjectComp);
		I_REGISTER_INTERFACE(imtqml::IQuickObject);
	I_END_COMPONENT;

	// reimplemented (imtqml::IQuickObject)
	virtual bool IsItemCreated() const override
	{
		return itemPtr != nullptr;
	}

	virtual bool CreateQuickItem(QQuickItem* /*parentPtr*/) override
	{
		return false;
	}

	virtual bool DestroyQuickItem() override
	{
		return false;
	}

	virtual QQuickItem* GetQuickItem() const override
	{
		return itemPtr;
	}

	virtual void OnTryClose(bool* /*ignoredPtr*/) override
	{
	}

	QQuickItem* itemPtr = nullptr;
};


// private slots

void CClientLanguageTest::testTextsFollowTheChosenLanguage()
{
	QQmlEngine engine;
	QQmlComponent component(&engine);
	component.setData(QByteArrayLiteral(R"(
		import QtQuick 2.12

		Item {
			property string text: qsTranslate("AuthorizationPage", "Password")
		}
	)"), QUrl());
	const std::unique_ptr<QObject> objectPtr(component.create());
	QQuickItem* itemPtr = qobject_cast<QQuickItem*>(objectPtr.get());
	QVERIFY2(itemPtr != nullptr, qPrintable(component.errorString()));

	icomp::TSimSharedComponentPtr<iqt::CTranslationManagerComp> translationManagerPtr;
	translationManagerPtr->SetBoolAttr("IgnoreLocale", false);
	translationManagerPtr->SetBoolAttr("InstallTranslator", true);
	translationManagerPtr->SetStringAttr("TranslationFilePath", QStringLiteral(IMTCORE_TRANSLATIONS_DIR));
	translationManagerPtr->SetIdAttr("TranslationFilePrefix", "ImtCore");
	translationManagerPtr->InsertMultiAttr("LanguageIds", QByteArrayLiteral("en_US"));
	translationManagerPtr->InsertMultiAttr("LanguageIds", QByteArrayLiteral("ru_RU"));
	translationManagerPtr->InitComponent();

	icomp::TSimSharedComponentPtr<CSimQuickObjectComp> quickObjectPtr;
	quickObjectPtr->itemPtr = itemPtr;
	quickObjectPtr->InitComponent();

	TSimModelComponentPtr<iprm::CEnableableParamComp> quickObjectCreatedPtr;
	quickObjectCreatedPtr->SetBoolAttr("DefaultEnabled", true);
	quickObjectCreatedPtr->InitComponent();

	icomp::TSimSharedComponentPtr<imtqml::CClientUserContextComp> clientContextPtr;
	clientContextPtr->SetRef("TranslationManager", translationManagerPtr);
	clientContextPtr->SetRef("QuickObject", quickObjectPtr);
	clientContextPtr->SetRef("QuickObjectCreated", quickObjectCreatedPtr);
	clientContextPtr->InitComponent();

	QCOMPARE(itemPtr->property("text").toString(), QStringLiteral("Password"));

	clientContextPtr->SetLanguage(QStringLiteral("ru_RU"));
	QTRY_COMPARE(itemPtr->property("text").toString(), QStringLiteral("Пароль"));

	clientContextPtr->SetLanguage(QStringLiteral("en_US"));
	QTRY_COMPARE(itemPtr->property("text").toString(), QStringLiteral("Password"));
}


I_ADD_TEST(CClientLanguageTest);

