# ---------------------------------------------------------------------------
# Generates SettingsConfigurator.qml - the QML access to the settings file of an
# application - from its ACC files. Runs in script mode (cmake -P) at build time,
# see imt_add_settings_resources() in SettingsResources.cmake.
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
#                        105 - user independent application folder,
#         Object       - the persisted parameter set (ComposedParamsSet).
#
#   APPLICATION_ACC / APPLICATION_ELEMENT
#       Element of the application framework: CompanyName, ProductName,
#       ApplicationName (the ApplicationInfo used by the system location).
#
#   APPLICATION_ACC / SETTINGS_INSTANCE_ELEMENT (optional)
#       Instance of the settings composite in the application. If it sets the
#       attribute the DefaultPath or LocationType is exported as, its value is used.
#       An instance inside a composite of the application is given as a path of
#       element ids separated by '/': the first in APPLICATION_ACC, each next one in
#       the composite of the element before it (looked up in PARTITURA_DIRS), e.g.
#       PumaServerBase/PumaSettings. The attribute exported by an instance is set by
#       the instance around it, as in ACF: the outermost value wins.
#
#   SETTINGS_ACC / CONNECTIONS_ELEMENT (optional)
#       Connections of the service (ImtServicePck ConnectionCollection), as the
#       settings plug-in of the service gives them to Agentino: ServiceTypeId,
#       ConnectionServiceTypeIds (the ids of the connections), ConnectionNames,
#       ConnectionDescriptions, ConnectionTypes (0 - input, 1 - output),
#       ServerInterfaces and TracingConfiguration. The references are resolved to
#       the ids of the parameters in the settings file; a reference into a
#       composite of another package is looked up in
#       <PARTITURA_DIRS>/<PackageId>.arp/<ComponentId>.acc.
#
#   APPLICATION_ACC / APPLICATION_ELEMENT: SqlLogFilePath, LogLocationType (optional)
#       SQLite log of the application (ImtCoreVoce ConsoleApplicationSqlLogFramework,
#       ServiceApplicationFramework): path relative to the system location and its
#       type. Agentino reads the log of the service from it. Both must be set on the
#       element; without LogLocationType the log is not given (a warning).
#
#   PARTITURA_DIRS (optional) - directories of the ACC packages, separated by '|'.
#   SERVICE_VERSION (optional) - version of the service.
#   TEMPLATE - SettingsConfigurator.qml.in, OUTPUT - the generated file.
#   DEPFILE (optional) - file to write the ACC files of the composites read from
#       PARTITURA_DIRS to, as dependencies of OUTPUT (DEPFILE of add_custom_command):
#       which ones they are is known only here.
# ---------------------------------------------------------------------------

cmake_minimum_required(VERSION 3.26)

foreach(requiredVar SETTINGS_ACC SETTINGS_ELEMENT APPLICATION_ACC APPLICATION_ELEMENT TEMPLATE OUTPUT)
	if(NOT DEFINED ${requiredVar} OR "${${requiredVar}}" STREQUAL "")
		message(FATAL_ERROR "GenerateSettingsConfiguratorQml: ${requiredVar} is not set")
	endif()
endforeach()

string(REPLACE "|" ";" partituraDirs "${PARTITURA_DIRS}")


function(_acc_decode_value value outVar)
	string(REPLACE "&quot;" "\"" value "${value}")
	string(REPLACE "&apos;" "'" value "${value}")
	string(REPLACE "&lt;" "<" value "${value}")
	string(REPLACE "&gt;" ">" value "${value}")
	string(REPLACE "&amp;" "&" value "${value}")
	set(${outVar} "${value}" PARENT_SCOPE)
endfunction()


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


# Package and component of the element ELEMENT_ID.
function(_acc_get_element_type accContent elementId outPackageVar outComponentVar)
	set(packageId "")
	set(componentId "")
	if(accContent MATCHES "<Element Id=\"${elementId}\" PackageId=\"([^\"]*)\" ComponentId=\"([^\"]*)\"")
		set(packageId "${CMAKE_MATCH_1}")
		set(componentId "${CMAKE_MATCH_2}")
	endif()

	set(${outPackageVar} "${packageId}" PARENT_SCOPE)
	set(${outComponentVar} "${componentId}" PARENT_SCOPE)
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
		_acc_decode_value("${CMAKE_MATCH_1}" value)
		set(isSet TRUE)
	endif()

	set(${outValueVar} "${value}" PARENT_SCOPE)
	set(${outValueVar}_IS_SET ${isSet} PARENT_SCOPE)
	set(${outExportIdVar} "${exportId}" PARENT_SCOPE)
endfunction()


# Values of the multiple attribute ATTRIBUTE_ID of an element. Every value is
# prefixed with 'v:', so that an empty value keeps its place in the list.
function(_acc_get_values elementText attributeId outVar)
	set(values "")

	string(FIND "${elementText}" "<AttributeInfo Id=\"${attributeId}\"" attributePos)
	if(NOT attributePos EQUAL -1)
		string(SUBSTRING "${elementText}" ${attributePos} -1 attributeText)
		string(FIND "${attributeText}" "</AttributeInfo>" attributeEnd)
		if(NOT attributeEnd EQUAL -1)
			string(SUBSTRING "${attributeText}" 0 ${attributeEnd} attributeText)
		endif()

		if(attributeText MATCHES "<Data IsEnabled=\"true\"")
			string(REGEX MATCHALL "<Value>[^<]*</Value>" valueTags "${attributeText}")
			foreach(valueTag IN LISTS valueTags)
				string(REGEX REPLACE "^<Value>([^<]*)</Value>$" "\\1" value "${valueTag}")
				_acc_decode_value("${value}" value)
				list(APPEND values "v:${value}")
			endforeach()
		endif()
	endif()

	set(${outVar} "${values}" PARENT_SCOPE)
endfunction()


function(_acc_value_at values index outVar)
	list(GET values ${index} value)
	string(SUBSTRING "${value}" 2 -1 value)
	set(${outVar} "${value}" PARENT_SCOPE)
endfunction()


# Index of the value VALUE in a list of _acc_get_values(), -1 if not found.
function(_acc_find_value values value outVar)
	list(FIND values "v:${value}" index)
	set(${outVar} ${index} PARENT_SCOPE)
endfunction()


# ACC document of the composite component PACKAGE_ID/COMPONENT_ID in PARTITURA_DIRS.
function(_acc_load_component packageId componentId outVar)
	foreach(partituraDir IN LISTS partituraDirs)
		set(accFile "${partituraDir}/${packageId}.arp/${componentId}.acc")
		if(EXISTS "${accFile}")
			file(READ "${accFile}" accContent)
			set_property(GLOBAL APPEND PROPERTY IMT_READ_COMPONENT_FILES "${accFile}")
			set(${outVar} "${accContent}" PARENT_SCOPE)
			return()
		endif()
	endforeach()

	set(${outVar} "" PARENT_SCOPE)
endfunction()


# Composed parameter set of an ACC document that contains the element ELEMENT_ID.
function(_acc_find_params_set accContent elementId outVar)
	string(REGEX MATCHALL "<Element Id=\"[^\"]*\" PackageId=\"BasePck\" ComponentId=\"ComposedParamsSet\"" headers "${accContent}")
	foreach(header IN LISTS headers)
		string(REGEX REPLACE "^<Element Id=\"([^\"]*)\".*$" "\\1" paramsSetId "${header}")
		_acc_get_element("${accContent}" "${paramsSetId}" paramsSetElement)
		_acc_get_values("${paramsSetElement}" "Parameters" parameters)
		_acc_find_value("${parameters}" "${elementId}" index)
		if(NOT index EQUAL -1)
			set(${outVar} "${paramsSetElement}" PARENT_SCOPE)
			return()
		endif()
	endforeach()

	set(${outVar} "" PARENT_SCOPE)
endfunction()


# Resolves the reference REFERENCE (element ids separated by '/', relative to the
# document of the settings) to the ids of the parameters in the settings file.
# Also gives the element of the first reference part in the settings document and
# the element of the last part (in the document of its composite) for the defaults.
function(_resolve_settings_reference reference outPathVar outFirstElementVar outLastElementVar)
	string(REPLACE "/" ";" parts "${reference}")

	set(accContent "${settingsAcc}")
	set(paramsSetElement "${rootParamsSetElement}")
	list(GET parts 0 elementId)

	# A reference to an element of a parameter set of the settings document, which is
	# not the root set: the path from the root set is put before it
	set(containedId "${elementId}")
	foreach(depth RANGE 16)
		_acc_get_values("${rootParamsSetElement}" "Parameters" rootParameters)
		_acc_find_value("${rootParameters}" "${containedId}" index)
		if(NOT index EQUAL -1)
			break()
		endif()

		set(containerId "")
		string(REGEX MATCHALL "<Element Id=\"[^\"]*\" PackageId=\"BasePck\" ComponentId=\"ComposedParamsSet\"" headers "${accContent}")
		foreach(header IN LISTS headers)
			string(REGEX REPLACE "^<Element Id=\"([^\"]*)\".*$" "\\1" paramsSetId "${header}")
			_acc_get_element("${accContent}" "${paramsSetId}" containerElement)
			_acc_get_values("${containerElement}" "Parameters" containerParameters)
			_acc_find_value("${containerParameters}" "${containedId}" containedIndex)
			if(NOT containedIndex EQUAL -1)
				set(containerId "${paramsSetId}")
				break()
			endif()
		endforeach()

		if(containerId STREQUAL "")
			break()
		endif()

		list(INSERT parts 0 "${containerId}")
		set(containedId "${containerId}")
	endforeach()

	list(LENGTH parts partCount)
	list(GET parts 0 elementId)
	set(xmlPath "")
	set(firstElement "")
	set(lastElement "")

	math(EXPR lastIndex "${partCount} - 1")
	foreach(partIndex RANGE ${lastIndex})
		_acc_get_values("${paramsSetElement}" "Parameters" parameters)
		_acc_get_values("${paramsSetElement}" "ParametersId" parameterIds)
		_acc_find_value("${parameters}" "${elementId}" index)
		if(index EQUAL -1)
			message(FATAL_ERROR "GenerateSettingsConfiguratorQml: '${elementId}' of the reference '${reference}' is not a parameter of the persisted settings")
		endif()

		_acc_value_at("${parameterIds}" ${index} parameterId)
		list(APPEND xmlPath "${parameterId}")

		_acc_get_element("${accContent}" "${elementId}" element)
		if(partIndex EQUAL 0)
			set(firstElement "${element}")
		endif()
		set(lastElement "${element}")

		if(partIndex EQUAL lastIndex)
			break()
		endif()

		math(EXPR nextIndex "${partIndex} + 1")
		list(GET parts ${nextIndex} nextPart)

		_acc_get_element_type("${accContent}" "${elementId}" packageId componentId)
		if(componentId STREQUAL "ComposedParamsSet")
			set(paramsSetElement "${element}")
			set(elementId "${nextPart}")
		else()
			_acc_load_component("${packageId}" "${componentId}" componentAcc)
			if(componentAcc STREQUAL "")
				message(FATAL_ERROR "GenerateSettingsConfiguratorQml: composite ${packageId}/${componentId} of the reference '${reference}' is not found in '${PARTITURA_DIRS}'")
			endif()

			# The next part is a component exported by the composite
			set(elementId "${nextPart}")
			if(componentAcc MATCHES "<Component ExportedId=\"${nextPart}\" ComponentId=\"([^\"]*)\"")
				set(elementId "${CMAKE_MATCH_1}")
			endif()

			set(accContent "${componentAcc}")
			_acc_find_params_set("${accContent}" "${elementId}" paramsSetElement)
			if(paramsSetElement STREQUAL "")
				message(FATAL_ERROR "GenerateSettingsConfiguratorQml: no parameter set of ${packageId}/${componentId} contains '${elementId}' of the reference '${reference}'")
			endif()
		endif()
	endforeach()

	set(${outPathVar} "${xmlPath}" PARENT_SCOPE)
	set(${outFirstElementVar} "${firstElement}" PARENT_SCOPE)
	set(${outLastElementVar} "${lastElement}" PARENT_SCOPE)
endfunction()


# Value of the attribute ATTRIBUTE_ID set on the first or else on the last element of a reference.
function(_acc_get_default firstElement lastElement attributeId defaultValue outVar)
	_acc_get_attribute("${firstElement}" "${attributeId}" value unused)
	if(NOT value_IS_SET)
		_acc_get_attribute("${lastElement}" "${attributeId}" value unused)
	endif()

	if(NOT value_IS_SET)
		set(value "${defaultValue}")
	endif()

	set(${outVar} "${value}" PARENT_SCOPE)
endfunction()


# Escapes a value for a double-quoted QML/JavaScript string literal.
function(_qml_string_literal value outVar)
	string(REPLACE "\\" "\\\\" value "${value}")
	string(REPLACE "\"" "\\\"" value "${value}")
	string(REPLACE "\n" "\\n" value "${value}")
	string(REPLACE "\r" "\\r" value "${value}")
	set(${outVar} "${value}" PARENT_SCOPE)
endfunction()


# JavaScript array literal of strings.
function(_qml_string_array values outVar)
	set(items "")
	foreach(value IN LISTS values)
		_qml_string_literal("${value}" value)
		list(APPEND items "\"${value}\"")
	endforeach()

	list(JOIN items ", " items)
	set(${outVar} "[${items}]" PARENT_SCOPE)
endfunction()


function(_qml_integer value defaultValue outVar)
	if(NOT value MATCHES "^-?[0-9]+$")
		set(value "${defaultValue}")
	endif()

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
_acc_get_attribute("${settingsElement}" "Object" rootParamsSetId unused)

# Values the application sets on its instance of the settings composite
if(DEFINED SETTINGS_INSTANCE_ELEMENT AND NOT SETTINGS_INSTANCE_ELEMENT STREQUAL "")
	string(REPLACE "/" ";" instanceIds "${SETTINGS_INSTANCE_ELEMENT}")

	# The elements of the path, from the outermost one (an element text may contain ';': one variable each)
	set(instanceAcc "${applicationAcc}")
	set(instanceAccName "${APPLICATION_ACC}")
	set(instanceCount 0)
	foreach(instanceId IN LISTS instanceIds)
		if(instanceCount GREATER 0)
			_acc_get_element_type("${instanceAcc}" "${previousInstanceId}" packageId componentId)
			_acc_load_component("${packageId}" "${componentId}" instanceAcc)
			if(instanceAcc STREQUAL "")
				message(FATAL_ERROR "GenerateSettingsConfiguratorQml: composite ${packageId}/${componentId} of '${previousInstanceId}' in SETTINGS_INSTANCE_ELEMENT '${SETTINGS_INSTANCE_ELEMENT}' is not found in '${PARTITURA_DIRS}'")
			endif()
			set(instanceAccName "${packageId}/${componentId}")
		endif()

		_acc_get_element("${instanceAcc}" "${instanceId}" instanceElement_${instanceCount})
		if(instanceElement_${instanceCount} STREQUAL "")
			message(FATAL_ERROR "GenerateSettingsConfiguratorQml: element '${instanceId}' of SETTINGS_INSTANCE_ELEMENT '${SETTINGS_INSTANCE_ELEMENT}' not found in ${instanceAccName}")
		endif()

		set(previousInstanceId "${instanceId}")
		math(EXPR instanceCount "${instanceCount} + 1")
	endforeach()

	# From the innermost instance outwards: each sets the attribute the instance in it exports
	set(pathExportId "${settingsPathExportId}")
	set(locationExportId "${locationTypeExportId}")
	math(EXPR lastInstanceIndex "${instanceCount} - 1")
	foreach(instanceIndex RANGE ${lastInstanceIndex} 0 -1)
		if(NOT pathExportId STREQUAL "")
			_acc_get_attribute("${instanceElement_${instanceIndex}}" "${pathExportId}" instancePath pathExportId)
			if(instancePath_IS_SET)
				set(settingsPath "${instancePath}")
				set(settingsPath_IS_SET TRUE)
			endif()
		endif()

		if(NOT locationExportId STREQUAL "")
			_acc_get_attribute("${instanceElement_${instanceIndex}}" "${locationExportId}" instanceLocationType locationExportId)
			if(instanceLocationType_IS_SET)
				set(locationType "${instanceLocationType}")
				set(locationType_IS_SET TRUE)
			endif()
		endif()
	endforeach()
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

# SQLite log of the application
_acc_get_attribute("${applicationElement}" "SqlLogFilePath" serviceLogPath unused)
_acc_get_attribute("${applicationElement}" "LogLocationType" serviceLogLocationType unused)
if(NOT serviceLogPath_IS_SET OR serviceLogPath STREQUAL "")
	set(serviceLogPath "")
	set(serviceLogLocationType -1)
elseif(NOT serviceLogLocationType_IS_SET OR NOT serviceLogLocationType MATCHES "^[0-9]+$")
	message(WARNING "GenerateSettingsConfiguratorQml: SqlLogFilePath of '${APPLICATION_ELEMENT}' in ${APPLICATION_ACC} is set without LogLocationType: the log is not given to Agentino")
	set(serviceLogPath "")
	set(serviceLogLocationType -1)
elseif((serviceLogLocationType EQUAL 104 OR serviceLogLocationType EQUAL 105) AND companyName STREQUAL "")
	message(FATAL_ERROR "GenerateSettingsConfiguratorQml: LogLocationType ${serviceLogLocationType} needs CompanyName of '${APPLICATION_ELEMENT}' in ${APPLICATION_ACC}")
endif()

# Connections of the service
set(serviceTypeId "")
set(connectionItems "")
set(tracingLevelPath "")
set(defaultTracingLevel -1)

if(DEFINED CONNECTIONS_ELEMENT AND NOT CONNECTIONS_ELEMENT STREQUAL "")
	_acc_get_element("${settingsAcc}" "${CONNECTIONS_ELEMENT}" connectionsElement)
	if(connectionsElement STREQUAL "")
		message(FATAL_ERROR "GenerateSettingsConfiguratorQml: element '${CONNECTIONS_ELEMENT}' not found in ${SETTINGS_ACC}")
	endif()

	if(rootParamsSetId STREQUAL "")
		message(FATAL_ERROR "GenerateSettingsConfiguratorQml: Object of '${SETTINGS_ELEMENT}' (the persisted parameter set) is not set in ${SETTINGS_ACC}")
	endif()

	_acc_get_element("${settingsAcc}" "${rootParamsSetId}" rootParamsSetElement)
	if(rootParamsSetElement STREQUAL "")
		message(FATAL_ERROR "GenerateSettingsConfiguratorQml: the persisted parameter set '${rootParamsSetId}' is not found in ${SETTINGS_ACC}")
	endif()

	_acc_get_attribute("${connectionsElement}" "ServiceTypeId" serviceTypeId unused)

	_acc_get_values("${connectionsElement}" "ConnectionServiceTypeIds" connectionIds)
	_acc_get_values("${connectionsElement}" "ConnectionNames" connectionNames)
	_acc_get_values("${connectionsElement}" "ConnectionDescriptions" connectionDescriptions)
	_acc_get_values("${connectionsElement}" "ConnectionTypes" connectionTypes)
	_acc_get_values("${connectionsElement}" "ServerInterfaces" serverInterfaces)

	list(LENGTH connectionIds connectionCount)
	foreach(listName connectionNames connectionDescriptions connectionTypes serverInterfaces)
		list(LENGTH ${listName} count)
		if(NOT count EQUAL connectionCount)
			message(FATAL_ERROR "GenerateSettingsConfiguratorQml: ${CONNECTIONS_ELEMENT} has ${connectionCount} ConnectionServiceTypeIds but ${count} values of ${listName}")
		endif()
	endforeach()

	if(connectionCount GREATER 0)
		math(EXPR lastConnectionIndex "${connectionCount} - 1")
		foreach(connectionIndex RANGE ${lastConnectionIndex})
			_acc_value_at("${connectionIds}" ${connectionIndex} connectionId)
			_acc_value_at("${connectionNames}" ${connectionIndex} connectionName)
			_acc_value_at("${connectionDescriptions}" ${connectionIndex} connectionDescription)
			_acc_value_at("${connectionTypes}" ${connectionIndex} connectionType)
			_acc_value_at("${serverInterfaces}" ${connectionIndex} serverInterface)

			_resolve_settings_reference("${serverInterface}" xmlPath firstElement lastElement)
			_acc_get_default("${firstElement}" "${lastElement}" "DefaultHost" "localhost" defaultHost)
			_acc_get_default("${firstElement}" "${lastElement}" "DefaultHttpPort" "0" defaultHttpPort)
			_acc_get_default("${firstElement}" "${lastElement}" "DefaultWebSocketPort" "0" defaultWebSocketPort)

			# SSL of the connection: the reference ExternalEnableSSL of the server connection
			# (imtcom::CServerConnectionInterfaceParamComp), relative to the settings document
			set(securePath "")
			set(defaultSecure "false")
			_acc_get_attribute("${firstElement}" "ExternalEnableSSL" sslReference unused)
			if(sslReference_IS_SET AND NOT sslReference STREQUAL "")
				_resolve_settings_reference("${sslReference}" securePath sslFirstElement sslLastElement)

				# Default of the enableable parameter, maybe set through its export in the settings document
				_acc_get_attribute("${sslLastElement}" "DefaultEnabled" sslDefault sslDefaultExportId)
				if(NOT sslDefaultExportId STREQUAL "" AND NOT sslFirstElement STREQUAL sslLastElement)
					_acc_get_attribute("${sslFirstElement}" "${sslDefaultExportId}" sslExportedDefault unused)
					if(sslExportedDefault_IS_SET)
						set(sslDefault "${sslExportedDefault}")
						set(sslDefault_IS_SET TRUE)
					endif()
				endif()
				if(sslDefault_IS_SET AND sslDefault STREQUAL "true")
					set(defaultSecure "true")
				endif()
			endif()

			_qml_string_literal("${connectionId}" connectionId)
			_qml_string_literal("${connectionName}" connectionName)
			_qml_string_literal("${connectionDescription}" connectionDescription)
			_qml_string_literal("${defaultHost}" defaultHost)
			_qml_integer("${connectionType}" 0 connectionType)
			_qml_integer("${defaultHttpPort}" 0 defaultHttpPort)
			_qml_integer("${defaultWebSocketPort}" 0 defaultWebSocketPort)
			_qml_string_array("${xmlPath}" xmlPath)
			_qml_string_array("${securePath}" securePath)

			string(CONCAT connectionItem
				"\t\t{\n"
				"\t\t\t\"id\": \"${connectionId}\",\n"
				"\t\t\t\"name\": \"${connectionName}\",\n"
				"\t\t\t\"description\": \"${connectionDescription}\",\n"
				"\t\t\t\"serviceTypeId\": \"${connectionId}\",\n"
				"\t\t\t\"connectionType\": ${connectionType},\n"
				"\t\t\t\"path\": ${xmlPath},\n"
				"\t\t\t\"defaultHost\": \"${defaultHost}\",\n"
				"\t\t\t\"defaultHttpPort\": ${defaultHttpPort},\n"
				"\t\t\t\"defaultWebSocketPort\": ${defaultWebSocketPort},\n"
				"\t\t\t\"securePath\": ${securePath},\n"
				"\t\t\t\"defaultSecure\": ${defaultSecure}\n"
				"\t\t}")
			list(APPEND connectionItems "${connectionItem}")
		endforeach()
	endif()

	_acc_get_attribute("${connectionsElement}" "TracingConfiguration" tracingConfiguration unused)
	if(tracingConfiguration_IS_SET AND NOT tracingConfiguration STREQUAL "")
		_resolve_settings_reference("${tracingConfiguration}" tracingLevelPath firstElement lastElement)
		_acc_get_default("${firstElement}" "${lastElement}" "DefaulTracingtLevel" "" defaultTracingLevel)
		if(defaultTracingLevel STREQUAL "")
			# imtsettings::CScriptedTracingConfigurationComp
			_acc_get_default("${firstElement}" "${lastElement}" "DefaultTracingLevel" "-1" defaultTracingLevel)
		endif()
		_qml_integer("${defaultTracingLevel}" -1 defaultTracingLevel)
	endif()
endif()

# Template values
_qml_string_literal("${settingsPath}" CONFIGURATOR_SETTINGS_RELATIVE_PATH)
_qml_string_literal("${companyName}" CONFIGURATOR_COMPANY_NAME)
_qml_string_literal("${productName}" CONFIGURATOR_PRODUCT_NAME)
_qml_string_literal("${applicationName}" CONFIGURATOR_APPLICATION_NAME)
_qml_string_literal("${serviceTypeId}" CONFIGURATOR_SERVICE_TYPE_ID)
_qml_string_literal("${SERVICE_VERSION}" CONFIGURATOR_SERVICE_VERSION)
set(CONFIGURATOR_LOCATION_TYPE "${locationType}")
set(CONFIGURATOR_DEFAULT_TRACING_LEVEL "${defaultTracingLevel}")
_qml_string_literal("${serviceLogPath}" CONFIGURATOR_SERVICE_LOG_RELATIVE_PATH)
set(CONFIGURATOR_SERVICE_LOG_LOCATION_TYPE "${serviceLogLocationType}")
_qml_string_array("${tracingLevelPath}" CONFIGURATOR_TRACING_LEVEL_PATH)

list(LENGTH connectionItems generatedConnectionCount)
if(generatedConnectionCount EQUAL 0)
	set(CONFIGURATOR_CONNECTIONS "[]")
else()
	list(JOIN connectionItems ",\n" connectionItems)
	set(CONFIGURATOR_CONNECTIONS "[\n${connectionItems}\n\t]")
endif()

# Qt.labs.platform only for the user dependent locations (QStandardPaths)
if(locationType LESS 100 OR (serviceLogLocationType GREATER_EQUAL 0 AND serviceLogLocationType LESS 100))
	set(CONFIGURATOR_PLATFORM_IMPORT "import Qt.labs.platform 1.1")
else()
	set(CONFIGURATOR_PLATFORM_IMPORT "")
endif()

get_filename_component(CONFIGURATOR_SETTINGS_ACC_NAME "${SETTINGS_ACC}" NAME)
get_filename_component(CONFIGURATOR_APPLICATION_ACC_NAME "${APPLICATION_ACC}" NAME)
set(CONFIGURATOR_SETTINGS_ELEMENT "${SETTINGS_ELEMENT}")
set(CONFIGURATOR_APPLICATION_ELEMENT "${APPLICATION_ELEMENT}")

configure_file("${TEMPLATE}" "${OUTPUT}" @ONLY NEWLINE_STYLE UNIX)

# configure_file() keeps the time stamp of an unchanged output: mark it as up to date for the build
file(TOUCH_NOCREATE "${OUTPUT}")

if(DEFINED DEPFILE AND NOT DEPFILE STREQUAL "")
	get_property(componentFiles GLOBAL PROPERTY IMT_READ_COMPONENT_FILES)
	list(REMOVE_DUPLICATES componentFiles)

	set(depFileContent "")
	foreach(depFilePath "${OUTPUT}:" ${componentFiles})
		# The escapes of a Makefile
		string(REPLACE "$" "$$" depFilePath "${depFilePath}")
		string(REPLACE "#" "\\#" depFilePath "${depFilePath}")
		string(REPLACE " " "\\ " depFilePath "${depFilePath}")
		if(NOT depFileContent STREQUAL "")
			string(APPEND depFileContent " \\\n  ")
		endif()
		string(APPEND depFileContent "${depFilePath}")
	endforeach()

	file(WRITE "${DEPFILE}" "${depFileContent}\n")
endif()

message(STATUS "Generated ${OUTPUT}: LocationType=${locationType}, path=\"${settingsPath}\", company=\"${companyName}\", connections=${generatedConnectionCount}, log=\"${serviceLogPath}\" (LocationType ${serviceLogLocationType})")
