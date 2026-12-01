TARGET = imtdbtest

include($(ACFCONFIGDIR)/QMake/ApplicationConfig.pri)
include($$PWD/../../../../Config/QMake/ImtCore.pri)

LIBS += -L../../../../Lib/$$COMPILER_DIR
LIBS += -limttagdb -limttag -limtdb -limtauth -limtcol -limtbase -lifile -litest

QT += core sql testlib widgets

CONFIG += console

ARXC_CONFIG = $$PWD/../../../../Config/ImtCore.awc
ARXC_FILES += $$PWD/../Partitura/DatabaseEnginesTest.acc
ARXC_OUTDIR = $$OUT_PWD/$$AUXINCLUDEPATH/GeneratedFiles/imtdbTest

include($(ACFDIR)/Config/QMake/AcfQt.pri)
include($(ACFDIR)/Config/QMake/AcfStd.pri)
include($(ACFDIR)/Config/QMake/CustomBuild.pri)
