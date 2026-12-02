TARGET = imtcrypt

include($(ACFCONFIGDIR)/QMake/StaticConfig.pri)
include($$PWD/../../../Config/QMake/ImtCore.pri)
include($$PWD/../../../Config/QMake/OpenSSL.pri)

# Master key of the secret store: DPAPI on Windows, Keychain on macOS and iOS
win32: LIBS += -lcrypt32 -lncrypt
mac*|ios: LIBS += -framework Security -framework CoreFoundation
