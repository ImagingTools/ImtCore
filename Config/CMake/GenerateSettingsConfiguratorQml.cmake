# ---------------------------------------------------------------------------
# Generates SettingsConfigurator.qml - the QML access to the settings file of an
# application - from its ACC files. Runs in script mode (cmake -P) at build time,
# see imt_add_settings_configurator_qml() in SettingsConfiguratorQml.cmake.
#
# The location of the settings file is not duplicated anywhere: it is read from
# the ACC files, where the settings persistence of the application is composed:
#
#   SETTINGS_ACC / SETTINGS_ELEMENT
#       Element of the settings persistence (ImtCoreVoce FileAutoPersistence):
#         DefaultPath  - path of the settings file relative to the system location,
#         LocationType - type of the system location (ifile::CSystemLocationComp):
#                        0..19 - QStandardPaths (user dependent),
#                        100..103 - working/executable directory,
#                        104 - user independent company folder,
#                        105 - user independent application folder.
#
#   APPLICATION_ACC / APPLICATION_ELEMENT
#       Element of the application framework: CompanyName, ProductName,
#       ApplicationName (the ApplicationInfo used by the system location).
#
#   APPLICATION_ACC / SETTINGS_INSTANCE_ELEMENT (optional)
#       Instance of the settings composite in the application. If it sets the
#       attribute the DefaultPath or LocationType is exported as, its value is used.
#
#   TEMPLATE - SettingsConfigurator.qml.in, OUTPUT - the generated file.
# ---------------------------------------------------------------------------

cmake_minimum_required(VERSION 3.26)

foreach(requiredVar SETTINGS_ACC SETTINGS_ELEMENT APPLICATION_ACC APPLICATION_ELEMENT TEMPLATE OUTPUT)
	if(NOT DEFINED ${requiredVar} OR "${${requiredVar}}" STREQUAL "")
		message(FATAL_ERROR "GenerateSettingsConfiguratorQml: ${requiredVar} is not set")
	endif()
endforeach()


# Text of the element ELEMENT_ID of an ACC document, up to its first closing tag.
function(_acc_get_element accContent elementId outVar)
	string(FIND "${accContent}" "<Element Id=\"${elementId}\"" elementPos)
	if(elementPos EQUAL -1)
		set(${outVar} "" PARENT_SCOPE)
		return()
	endif()

	string(SUBSTRING "${accContent}" ${elementPos} -1 elementText)
	string(FIND "${elementText}" "</Element>" elementEnd)
	if(NOT elementEnd EQUAL -1)
		string(SUBSTRING "${elementText}" 0 ${elementEnd} elementText)
	endif()

	set(${outVar} "${elementText}" PARENT_SCOPE)
endfunction()


# Value and export id of the attribute ATTRIBUTE_ID of an element.
# The value is set only if the attribute is enabled (set in this ACC file).
function(_acc_get_attribute elementText attributeId outValueVar outExportIdVar)
	set(value "")
	set(isSet FALSE)
	set(exportId "")

	set(ws "[ \t\r\n]*")
	if(elementText MATCHES "<AttributeInfo Id=\"${attributeId}\"[^>]*ExportId=\"([^\"]*)\"")
		set(exportId "${CMAKE_MATCH_1}")
	endif()

	if(elementText MATCHES "<AttributeInfo Id=\"${attributeId}\"[^>]*>${ws}<Data IsEnabled=\"true\" Value=\"([^\"]*)\"")
		set(value "${CMAKE_MATCH_1}")
		set(isSet TRUE)

		string(REPLACE "&quot;" "\"" value "${value}")
		string(REPLACE "&apos;" "'" value "${value}")
		string(REPLACE "&lt;" "<" value "${value}")
		string(REPLACE "&gt;" ">" value "${value}")
		string(REPLACE "&amp;" "&" value "${value}")
	endif()

	set(${outValueVar} "${value}" PARENT_SCOPE)
	set(${outValueVar}_IS_SET ${isSet} PARENT_SCOPE)
	set(${outExportIdVar} "${exportId}" PARENT_SCOPE)
endfunction()


# Escapes a value for a double-quoted QML/JavaScript string literal.
function(_qml_string_literal value outVar)
	string(REPLACE "\\" "\\\\" value "${value}")
	string(REPLACE "\"" "\\\"" value "${value}")
	set(${outVar} "${value}" PARENT_SCOPE)
endfunction()


file(READ "${SETTINGS_ACC}" settingsAcc)
file(READ "${APPLICATION_ACC}" applicationAcc)

# Settings persistence
_acc_get_element("${settingsAcc}" "${SETTINGS_ELEMENT}" settingsElement)
if(settingsElement STREQUAL "")
	message(FATAL_ERROR "GenerateSettingsConfiguratorQml: element '${SETTINGS_ELEMENT}' not found in ${SETTINGS_ACC}")
endif()

_acc_get_attribute("${settingsElement}" "DefaultPath" settingsPath settingsPathExportId)
_acc_get_attribute("${settingsElement}" "LocationType" locationType locationTypeExportId)

# Values the application sets on its instance of the settings composite
if(DEFINED SETTINGS_INSTANCE_ELEMENT AND NOT SETTINGS_INSTANCE_ELEMENT STREQUAL "")
	_acc_get_element("${applicationAcc}" "${SETTINGS_INSTANCE_ELEMENT}" instanceElement)

	if(NOT instanceElement STREQUAL "")
		if(NOT settingsPathExportId STREQUAL "")
			_acc_get_attribute("${instanceElement}" "${settingsPathExportId}" instancePath unused)
			if(instancePath_IS_SET)
				set(settingsPath "${instancePath}")
				set(settingsPath_IS_SET TRUE)
			endif()
		endif()

		if(NOT locationTypeExportId STREQUAL "")
			_acc_get_attribute("${instanceElement}" "${locationTypeExportId}" instanceLocationType unused)
			if(instanceLocationType_IS_SET)
				set(locationType "${instanceLocationType}")
				set(locationType_IS_SET TRUE)
			endif()
		endif()
	endif()
endif()

if(NOT settingsPath_IS_SET OR settingsPath STREQUAL "")
	message(FATAL_ERROR "GenerateSettingsConfiguratorQml: DefaultPath of '${SETTINGS_ELEMENT}' is not set in ${SETTINGS_ACC}")
endif()

if(NOT locationType_IS_SET OR NOT locationType MATCHES "^[0-9]+$")
	message(FATAL_ERROR "GenerateSettingsConfiguratorQml: LocationType of '${SETTINGS_ELEMENT}' is not set in ${SETTINGS_ACC}")
endif()

# Application info
_acc_get_element("${applicationAcc}" "${APPLICATION_ELEMENT}" applicationElement)
if(applicationElement STREQUAL "")
	message(FATAL_ERROR "GenerateSettingsConfiguratorQml: element '${APPLICATION_ELEMENT}' not found in ${APPLICATION_ACC}")
endif()

_acc_get_attribute("${applicationElement}" "CompanyName" companyName unused)
_acc_get_attribute("${applicationElement}" "ProductName" productName unused)
_acc_get_attribute("${applicationElement}" "ApplicationName" applicationName unused)

if(locationType EQUAL 104 OR locationType EQUAL 105)
	if(companyName STREQUAL "")
		message(FATAL_ERROR "GenerateSettingsConfiguratorQml: LocationType ${locationType} needs CompanyName of '${APPLICATION_ELEMENT}' in ${APPLICATION_ACC}")
	endif()
endif()

# Template values
_qml_string_literal("${settingsPath}" CONFIGURATOR_SETTINGS_RELATIVE_PATH)
_qml_string_literal("${companyName}" CONFIGURATOR_COMPANY_NAME)
_qml_string_literal("${productName}" CONFIGURATOR_PRODUCT_NAME)
_qml_string_literal("${applicationName}" CONFIGURATOR_APPLICATION_NAME)
set(CONFIGURATOR_LOCATION_TYPE "${locationType}")

get_filename_component(CONFIGURATOR_SETTINGS_ACC_NAME "${SETTINGS_ACC}" NAME)
get_filename_component(CONFIGURATOR_APPLICATION_ACC_NAME "${APPLICATION_ACC}" NAME)
set(CONFIGURATOR_SETTINGS_ELEMENT "${SETTINGS_ELEMENT}")
set(CONFIGURATOR_APPLICATION_ELEMENT "${APPLICATION_ELEMENT}")

configure_file("${TEMPLATE}" "${OUTPUT}" @ONLY NEWLINE_STYLE UNIX)

# configure_file() keeps the time stamp of an unchanged output: mark it as up to date for the build
file(TOUCH_NOCREATE "${OUTPUT}")

message(STATUS "Generated ${OUTPUT}: LocationType=${locationType}, path=\"${settingsPath}\", company=\"${companyName}\"")
