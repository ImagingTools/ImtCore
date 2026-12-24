project(imtsettings LANGUAGES CXX)


include(${ACFDIR}/Config/CMake/StaticConfig.cmake)
include(${IMTCOREDIR}/Config/CMake/ImtCore.cmake)
# Settings resources (<binary>.settingsResources.zip) are read with QuaZip
include(${IMTCOREDIR}/Config/CMake/Quazip.cmake)
