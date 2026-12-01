TARGET = SecretStoreTool

include($$PWD/../../../Config/QMake/ToolApplicationConfig.pri)
include($(ACFCONFIGDIR)/QMake/QtBaseConfig.pri)
include($$PWD/../../../Config/QMake/ImtCore.pri)
include($$PWD/../../../Config/QMake/OpenSSL.pri)

LIBS += -L../../../Lib/$$COMPILER_DIR
LIBS += -limtcrypt

QT += core

CONFIG += console

# Set OS-specific build options:
win32-msvc*{
	QMAKE_CXXFLAGS += /wd4264

	# copying all Qt DLLs to destination directory
	QMAKE_POST_LINK = $$(QTDIR)\bin\windeployqt $$DESTDIR\SecretStoreTool.exe --verbose 2
}

# Master key of the secret store
win32: LIBS += -lcrypt32
mac*: LIBS += -framework Security -framework CoreFoundation

# Set configuration of custom builds:
# ARX Compiler:
ARXC_CONFIG = $$PWD/../../../Config/ImtCore.awc
ARXC_FILES += $$PWD/../SecretStoreTool.acc
ARXC_OUTDIR = $$OUT_PWD/$$AUXINCLUDEPATH/GeneratedFiles/$$TARGET

include($(ACFDIR)/Config/QMake/AcfQt.pri)
include($(ACFDIR)/Config/QMake/AcfStd.pri)
include($(ACFDIR)/Config/QMake/CustomBuild.pri)
