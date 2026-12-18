// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QByteArray>
#include <QtCore/QEventLoop>
#include <QtQml/QQmlIncubator>
#include <QtQuick/QQuickWindow>

// ImtCore includes
#include <imtbase/ICommandLineHandler.h>
#include <imtqml/CQuickApplicationCompBase.h>
#include <imtqml/IQuickObject.h>


namespace imtqml
{


class CQuickApplicationComp:
			public QObject,
			public CQuickApplicationCompBase
{
	Q_OBJECT
public:
	typedef imtqml::CQuickApplicationCompBase BaseClass;

	I_BEGIN_COMPONENT(CQuickApplicationComp);
		I_REGISTER_INTERFACE(ibase::IApplication);
		I_ASSIGN(m_mainQuickCompPtr, "MainQuickWindow", "QuickWindow object shown as main window", false, "MainGui");
		I_ASSIGN(m_windowWidthAttrPtr, "WindowWidth", "Window width", false, 800);
		I_ASSIGN(m_windowHeightAttrPtr, "WindowHeight", "Window height", false, 600);
		I_ASSIGN(m_minimumWindowWidthAttrPtr, "MinimumWindowWidth", "Minimum window width", false, 800);
		I_ASSIGN(m_minimumWindowHeightAttrPtr, "MinimumWindowHeight", "Minimum window height", false, 600);
		I_ASSIGN(m_visibilityAttrPtr, "Visibility", "The screen-occupation state of the window:\n0 - Hidden;\n1 - AutomaticVisibility;\n2 - Windowed;\n3 - Minimized;\n4 - Maximized;\n5 - FullScreen", false, 1);
		I_ASSIGN(m_splashCompPtr, "SplashScreen", "Splash QML object (root must be an Item) shown in a fixed-size window while the main UI is loading. If not set, no splash is shown", false, "SplashScreen");
		I_ASSIGN(m_minSplashTimeAttrPtr, "MinSplashTime", "Minimum time in milliseconds the splash is shown before the main window appears", false, 3000);
		I_ASSIGN_MULTI_0(m_commandLineHandlersCompPtr, "CommandLineHandlers", "Handlers of the command line, asked before the GUI is created: a handled command line is executed instead of the GUI, then the application exits", false);
	I_END_COMPONENT;

	CQuickApplicationComp();

	// reimplemented (ibase::IGuiApplication)
	virtual const imtqml::IQuickObject* GetApplicationItem() const;

	// reimplemented (ibase::IApplication)
	virtual bool InitializeApplication(int argc, char** argv) override;
	virtual int Execute(int argc, char** argv) override;
	virtual QString GetHelpText() const override;

protected:
	/**
		Helper used to wait for the asynchronous creation of the main QML window.
		The incubator quits the given event loop as soon as the object is ready or the creation has failed.
		The created window is hidden, so that it is not shown before it is fully configured.
	**/
	class CLoopIncubator: public QQmlIncubator
	{
	public:
		explicit CLoopIncubator(QEventLoop& loop)
			:QQmlIncubator(QQmlIncubator::Asynchronous),
			m_loop(loop)
		{
		}

	protected:
		// reimplemented (QQmlIncubator)
		virtual void statusChanged(Status status) override
		{
			if (status == Ready || status == Error){
				QQuickWindow* windowPtr = qobject_cast<QQuickWindow*>(object());
				if (windowPtr != nullptr){
					windowPtr->setVisible(false);
				}

				m_loop.quit();
			}
		}

	private:
		QEventLoop& m_loop;
	};

	static const QByteArray s_settingsGroup;

	// reimplemented (icomp::CComponentBase)
	virtual void OnComponentDestroyed() override;

private Q_SLOTS:
	void OnQuit();
	void OnEventLoopStarted();

protected:
	I_REF(imtqml::IQuickObject, m_mainQuickCompPtr);
	I_ATTR(int, m_windowWidthAttrPtr);
	I_ATTR(int, m_windowHeightAttrPtr);
	I_ATTR(int, m_minimumWindowWidthAttrPtr);
	I_ATTR(int, m_minimumWindowHeightAttrPtr);
	I_ATTR(int, m_visibilityAttrPtr);
	I_REF(imtqml::IQuickObject, m_splashCompPtr);
	I_ATTR(int, m_minSplashTimeAttrPtr);
	I_MULTIREF(imtbase::ICommandLineHandler, m_commandLineHandlersCompPtr);
};


} // namespace imtqml


