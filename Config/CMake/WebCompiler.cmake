
function(imtcore_compile_web)

	list(GET webdirs 1 WEB_BUILD_DIR)
	set(QRC_WEB_FILE ${WEB_BUILD_DIR}/Resources/${PROJECT_NAME}Web.qrc)
	set(QRC_CPP_WEB_FILE ${WEB_BUILD_DIR}/Resources/qrc_${PROJECT_NAME}Web.cpp)

	if(NOT PYTHONEXE)
		set(PYTHONEXE "$ENV{PYTHONEXE}")
		
		if(PYTHONEXE STREQUAL "")
			if (WIN32)
				set(PYTHONEXE python.exe)
			else()
				set(PYTHONEXE python3)
			endif()
		endif()
	endif()

	# Python path
	list(APPEND webdirs ${PYTHONEXE})

	add_custom_command(
		OUTPUT
		${CMAKE_CURRENT_BINARY_DIR}/__header.h # fake! ensure we run!
		${QRC_WEB_FILE}
		PRE_BUILD
		COMMAND ${PYTHONEXE} ${IMTCOREDIR}/3rdParty/WebCompiler/webcompiler.py ${webdirs}
		COMMENT
		"WEB COMPILER for ${PROJECT_NAME}"
		)

	add_custom_target(
		CopyBuild${PROJECT_NAME} ALL

		DEPENDS
		${CMAKE_CURRENT_BINARY_DIR}/__header.h
		)

	add_custom_command(
		OUTPUT ${QRC_CPP_WEB_FILE}
		COMMAND
		Qt${QT_VERSION_MAJOR}::rcc
		ARGS
		-name ${PROJECT_NAME}Web ${QRC_WEB_FILE} -o ${QRC_CPP_WEB_FILE}
		DEPENDS
		${QRC_WEB_FILE}
		COMMENT
		"Compile QRC_WEB_FILE"
		)

	add_custom_target(
		WebCompiler${PROJECT_NAME} ALL
		DEPENDS ${QRC_CPP_WEB_FILE}
		)

	set(QRC_QRC_FILES)

	set_property(SOURCE ${QRC_CPP_WEB_FILE} PROPERTY SKIP_AUTOMOC ON)
	target_sources(${PROJECT_NAME} PRIVATE ${QRC_CPP_WEB_FILE})
endfunction(imtcore_compile_web)


function(jqml_compile_web)

	set(QRC_WEB_FILE ${buildwebdir}/Resources/${PROJECT_NAME}JsWeb.qrc)
	set(QRC_CPP_WEB_FILE ${buildwebdir}/Resources/qrc_${PROJECT_NAME}Web.cpp)

	if(NOT PYTHONEXE)
		set(PYTHONEXE "$ENV{PYTHONEXE}")
		
		if(PYTHONEXE STREQUAL "")
			if (WIN32)
				set(PYTHONEXE python.exe)
			else()
				set(PYTHONEXE python3)
			endif()
		endif()
	endif()

	message(VERBOSE "buildwebdir ${buildwebdir}")

	set(NODE_EXE node)

	if(${MSVC})
		set(NODE_EXE ${IMTCOREDIR}/3rdParty/nodejs/node.exe)
	endif()

	# Python path
	list(APPEND webdirs ${buildwebdir})

	#			COMMAND ${CMAKE_COMMAND} -E rm -rf ${buildwebdir}

	add_custom_command(
		OUTPUT
		${buildwebdir}/__header.h # fake! ensure we run!
		${QRC_WEB_FILE}
		PRE_BUILD
		COMMAND ${CMAKE_COMMAND} -E make_directory ${buildwebdir}
		COMMAND ${PYTHONEXE} ${IMTCOREDIR}/Tools/JQML/v1/preparesources.py ${webdirs}
		WORKING_DIRECTORY ${IMTCOREDIR}/Tools/JQML/v1
		COMMAND ${NODE_EXE} ${IMTCOREDIR}/Tools/JQML/v1/Compiler/index.js ${buildwebdir}/src
		COMMENT "WEB COMPILER for ${PROJECT_NAME}"
		)


	add_custom_target(
		CopyBuild${PROJECT_NAME} ALL

		DEPENDS
		${buildwebdir}/__header.h
		)

	add_custom_command(
		OUTPUT ${QRC_CPP_WEB_FILE}
		COMMAND ${CMAKE_COMMAND} -E copy ${buildwebdir}/src/jqml.full.js ${buildwebdir}/Resources/jqml.${resname}.js
		COMMAND
		Qt${QT_VERSION_MAJOR}::rcc
		ARGS
		-name ${PROJECT_NAME}Web ${QRC_WEB_FILE} -o ${QRC_CPP_WEB_FILE}
		DEPENDS
		${QRC_WEB_FILE}
		COMMENT
		"Compile QRC_WEB_FILE"
		)

	add_custom_target(
		WebCompiler${PROJECT_NAME} ALL
		DEPENDS ${QRC_CPP_WEB_FILE}
		)

	set(QRC_QRC_FILES)

	set_property(SOURCE ${QRC_CPP_WEB_FILE} PROPERTY SKIP_AUTOMOC ON)
	target_sources(${PROJECT_NAME} PRIVATE ${QRC_CPP_WEB_FILE})

endfunction(jqml_compile_web)

function(jqml_compile_web2)

	set(QRC_WEB_FILE ${buildwebdir}/Resources/${PROJECT_NAME}JsWeb.qrc)
	set(QRC_CPP_WEB_FILE ${buildwebdir}/Resources/qrc_${PROJECT_NAME}Web.cpp)

	if(NOT PYTHONEXE)
		set(PYTHONEXE "$ENV{PYTHONEXE}")
		
		if(PYTHONEXE STREQUAL "")
			if (WIN32)
				set(PYTHONEXE python.exe)
			else()
				set(PYTHONEXE python3)
			endif()
		endif()
	endif()

	message(VERBOSE "buildwebdir ${buildwebdir}")

	if(NOT NODE_EXE)
		if(${MSVC})
			set(NODE_EXE ${IMTCOREDIR}/3rdParty/nodejs/node.exe)
		else()
			set(NODE_EXE node)
		endif()
	endif()

	list(LENGTH webdirs DIRS_COUNT)

	set(INDEX 0)
	set(DEPEND_LIST)

	message(VERBOSE "DIRS_COUNT ${DIRS_COUNT}")

	while(INDEX LESS DIRS_COUNT)
		list(GET webdirs ${INDEX} _FOLDER)
		file(GLOB_RECURSE FOUND_FILES "${_FOLDER}/*.qml")
		list(APPEND DEPEND_LIST ${FOUND_FILES})
		math(EXPR INDEX "${INDEX} + 2")
		set(INDEX ${INDEX})
	endwhile()

	message(VERBOSE "QRC_CPP_WEB_FILE ${QRC_CPP_WEB_FILE}")

	#			COMMAND ${CMAKE_COMMAND} -E rm -rf ${buildwebdir}

	add_custom_command(
			OUTPUT
		${buildwebdir}/Resources/jqml.${resname}.js
		POST_BUILD
		COMMAND ${CMAKE_COMMAND} -E make_directory ${buildwebdir}
		COMMAND ${PYTHONEXE} ${IMTCOREDIR}/Tools/JQML/v2/preparesources.py ${webdirs}
		WORKING_DIRECTORY ${IMTCOREDIR}/Tools/JQML/v2
		COMMAND ${NODE_EXE} ${IMTCOREDIR}/Tools/JQML/v2/compiler/compiler.js ${buildwebdir}/src
		COMMAND ${CMAKE_COMMAND} -E copy ${buildwebdir}/src/jqml.full.js ${buildwebdir}/Resources/jqml.${resname}.js
		DEPENDS ${DEPEND_LIST} ${sdldependency}
		COMMENT "WEB COMPILER for ${PROJECT_NAME}"
		VERBATIM
		)

	add_custom_command(
		OUTPUT ${QRC_CPP_WEB_FILE}
		COMMAND
		Qt${QT_VERSION_MAJOR}::rcc
		ARGS
		-name ${PROJECT_NAME}Web ${QRC_WEB_FILE} -o ${QRC_CPP_WEB_FILE}
		DEPENDS
		${buildwebdir}/Resources/jqml.${resname}.js
		COMMENT
		"Compile QRC_WEB_FILE"
		)

	add_custom_target(
			WebCompiler${PROJECT_NAME} ALL
		DEPENDS ${QRC_CPP_WEB_FILE}
		)

	add_dependencies(WebCompiler${PROJECT_NAME} ${PROJECT_NAME})

	set(QRC_QRC_FILES)

	set_property(SOURCE ${QRC_CPP_WEB_FILE} PROPERTY SKIP_AUTOMOC ON)
	target_sources(${PROJECT_NAME} PRIVATE ${QRC_CPP_WEB_FILE})

endfunction(jqml_compile_web2)

# Declared only when not set yet, so a value given before keeps working as it did
if(NOT DEFINED JQML_VERSION)
	set(JQML_VERSION "" CACHE STRING "JQML version served at <ProductName>/Views/html/: v3, v4 or v5; empty takes the product's jqmlversion, then v3")
	set_property(CACHE JQML_VERSION PROPERTY STRINGS "" v3 v4 v5)
endif()
if(NOT DEFINED JQML_WEB_ALL_VERSIONS)
	set(JQML_WEB_ALL_VERSIONS "" CACHE STRING "Also build the other JQML versions, version N at <ProductName>/Views/htmlN/: ON or OFF; empty takes the product's jqmlallversions, then OFF")
	set_property(CACHE JQML_WEB_ALL_VERSIONS PROPERTY STRINGS "" ON OFF)
endif()

# Resolve and validate the selected JQML compiler version:
# JQML_VERSION (CMake), then the JQML_VERSION environment variable, then the product's jqmlversion, then v3.
function(jqml_resolve_version out_version out_compiler)
	if(NOT "${JQML_VERSION}" STREQUAL "")
		set(_jqml_version "${JQML_VERSION}")
	elseif(NOT "$ENV{JQML_VERSION}" STREQUAL "")
		set(_jqml_version "$ENV{JQML_VERSION}")
	elseif(NOT "${jqmlversion}" STREQUAL "")
		set(_jqml_version "${jqmlversion}")
	else()
		set(_jqml_version "v3")
	endif()

	if(NOT "${_jqml_version}" MATCHES "^v[345]$")
		message(FATAL_ERROR "JQML_VERSION must be v3, v4 or v5 (got '${_jqml_version}')")
	endif()

	set(_jqml_compiler "${IMTCOREDIR}/Tools/JQML/${_jqml_version}/compiler/compiler.js")
	if(NOT EXISTS "${_jqml_compiler}")
		message(FATAL_ERROR "JQML compiler for ${_jqml_version} was not found: ${_jqml_compiler}")
	endif()

	set(${out_version} "${_jqml_version}" PARENT_SCOPE)
	set(${out_compiler} "${_jqml_compiler}" PARENT_SCOPE)
endfunction()

# Qml files declared by every qmldir that JQML3 compiles for CONFIG_PATH.
# The list is suitable for add_custom_command DEPENDS. Paths use forward slashes.
function(jqml3_qmldir_qml_files out_var config_path)
	jqml_resolve_version(_jqml_version _jqml_compiler)

	if(NOT NODE_EXE)
		if(${MSVC})
			set(NODE_EXE ${IMTCOREDIR}/3rdParty/nodejs/node.exe)
		else()
			set(NODE_EXE node)
		endif()
	endif()

	set(_jqml_env ${envvar})
	if(DEFINED TARGETNAME)
		list(APPEND _jqml_env "TARGETNAME=${TARGETNAME}")
	endif()

	set(_jqml_entry_arg)
	if(startqml)
		set(_jqml_entry_arg -e "${startqml}")
	endif()

	execute_process(
		COMMAND ${CMAKE_COMMAND} -E env ${_jqml_env}
			"${NODE_EXE}"
			"${_jqml_compiler}"
			--list-qml
			-c "${config_path}"
			${_jqml_entry_arg}
		OUTPUT_VARIABLE _jqml_files
		ERROR_VARIABLE _jqml_error
		RESULT_VARIABLE _jqml_result
		OUTPUT_STRIP_TRAILING_WHITESPACE
	)

	if(NOT _jqml_result EQUAL 0)
		message(STATUS "JQML3 --list-qml failed for ${config_path}, using the qml folder glob: ${_jqml_error}")
		set(${out_var} "" PARENT_SCOPE)
		set(${out_var}_OK FALSE PARENT_SCOPE)
		return()
	endif()

	string(REGEX REPLACE "\r?\n" ";" _jqml_files "${_jqml_files}")
	set(${out_var} "${_jqml_files}" PARENT_SCOPE)
	set(${out_var}_OK TRUE PARENT_SCOPE)
endfunction()

# The JavaScript sources of the JQML version VERSION (its runtime and its compiler): a web client is compiled again when
# one of them changes, not only when a qml file does. The folders of the version except node_modules, the tests, the
# editor extension and dist; CONFIGURE_DEPENDS: a file that is added or removed is seen by the next build.
function(jqml_runtime_files out_var version)
	set(_jqml_dir "${IMTCOREDIR}/Tools/JQML/${version}")
	set(_jqml_sources)
	file(GLOB _jqml_children CONFIGURE_DEPENDS LIST_DIRECTORIES true "${_jqml_dir}/*")

	foreach(_jqml_child ${_jqml_children})
		get_filename_component(_jqml_name "${_jqml_child}" NAME)
		if(NOT IS_DIRECTORY "${_jqml_child}" OR _jqml_name MATCHES "^(node_modules|tests?|vscode-extension|dist)$")
			continue()
		endif()
		file(GLOB_RECURSE _jqml_found CONFIGURE_DEPENDS "${_jqml_child}/*.js")
		list(APPEND _jqml_sources ${_jqml_found})
	# Track consumed runtime bundles without including unrelated dist artifacts.

	file(GLOB _jqml_bundles CONFIGURE_DEPENDS

		"${_jqml_dir}/dist/main.js"

		"${_jqml_dir}/dist/core.js"

		"${_jqml_dir}/dist/qmlcompiler.js")

	list(APPEND _jqml_sources ${_jqml_bundles})

	endforeach()
	set(${out_var} "${_jqml_sources}" PARENT_SCOPE)
endfunction()

function(jq_compile_web)
	set(QRC_WEB_FILE ${buildwebdir}/Resources/qmlJsWeb.qrc)
	set(QRC_CPP_WEB_FILE ${buildwebdir}/Resources/qrc_${resname}Web.cpp)

	jqml_resolve_version(JQML_VERSION JQML_COMPILER)
	message(STATUS "JQML ${JQML_VERSION} for ${PROJECT_NAME}")

	# JQML_WEB_ALL_VERSIONS (CMake), then the environment variable, then the product's jqmlallversions
	if(NOT "${JQML_WEB_ALL_VERSIONS}" STREQUAL "")
		set(_jqml_all "${JQML_WEB_ALL_VERSIONS}")
	elseif(NOT "$ENV{JQML_WEB_ALL_VERSIONS}" STREQUAL "")
		set(_jqml_all "$ENV{JQML_WEB_ALL_VERSIONS}")
	else()
		set(_jqml_all "${jqmlallversions}")
	endif()
	message(STATUS "JQML all versions for ${PROJECT_NAME}: ${_jqml_all}")

	if(NOT PYTHONEXE)
		set(PYTHONEXE "$ENV{PYTHONEXE}")

		if(PYTHONEXE STREQUAL "")
			if (WIN32)
				set(PYTHONEXE python.exe)
			else()
				set(PYTHONEXE python3)
			endif()
		endif()
	endif()

	message(VERBOSE "buildwebdir ${buildwebdir}")

	if(NOT NODE_EXE)
		if(${MSVC})
			set(NODE_EXE ${IMTCOREDIR}/3rdParty/nodejs/node.exe)
		else()
			set(NODE_EXE node)
		endif()
	endif()

	message("NODE_EXE_JQ ${NODE_EXE}")

	# v5 only, so v3 and v4 builds configure as before: a missing submodule, an LFS pointer instead of node.exe,
	# no node on the PATH or a node older than 12 fail here, not in the build
	if(JQML_VERSION STREQUAL "v5" OR _jqml_all)
		execute_process(COMMAND "${NODE_EXE}" --version OUTPUT_VARIABLE _jqml_node_version RESULT_VARIABLE _jqml_node_result
			OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
		if(NOT _jqml_node_result EQUAL 0 OR NOT _jqml_node_version MATCHES "^v([0-9]+)")
			message(FATAL_ERROR "Node.js does not run: '${NODE_EXE}'. On Windows run 'git submodule update --init 3rdParty/nodejs' "
				"and 'git lfs pull' in ImtCore; elsewhere install Node.js or set NODE_EXE.")
		endif()
		if(CMAKE_MATCH_1 LESS 12)
			message(FATAL_ERROR "JQML v5 needs Node.js 12 or newer, '${NODE_EXE}' is ${_jqml_node_version}")
		endif()
	endif()

	list(LENGTH webdirs DIRS_COUNT)

	set(INDEX 0)
	set(DEPEND_LIST)
	set(TRANSLATION_SRC_DIRS)
	set(_jqml_list_ok FALSE)

	if(inputjs)
		jqml3_qmldir_qml_files(DEPEND_LIST "${inputjs}")
		set(_jqml_list_ok "${DEPEND_LIST_OK}")
		if(NOT _jqml_list_ok)
			# the qml files are not dependencies then: a change of one of them does not compile the client again
			message(WARNING "JQML: the qml files of ${inputjs} are not known (see the message above), a changed qml file does not rebuild the web client of ${PROJECT_NAME}")
		endif()
		if(startqml)
			list(APPEND DEPEND_LIST "${startqml}")
		endif()
		list(APPEND DEPEND_LIST "${inputjs}")
	endif()

	jqml_runtime_files(_jqml_runtime ${JQML_VERSION})

	message(VERBOSE "DIRS_COUNT ${DIRS_COUNT}")

	# Folder walk is only the fallback. When qmldir files are the dependencies,
	# translation dirs are not collected from folders whose qml is not in that list.
	
	while(INDEX LESS DIRS_COUNT)
		list(GET webdirs ${INDEX} _FOLDER)

		# QML sources are compiled directly from ${_FOLDER}; a folder is a translation source if it
		# contains .ts files, regardless of what it (or its destination) is named
		file(GLOB FOUND_TS_FILES "${_FOLDER}/*.ts")
		if(FOUND_TS_FILES)
			list(APPEND TRANSLATION_SRC_DIRS ${_FOLDER})
		endif()

		math(EXPR INDEX "${INDEX} + 2")
		set(INDEX ${INDEX})
	endwhile()
	

	# Page title for v5 (v3 and v4 keep the name): the product's apptitle, else the product folder of dataroot ("/ProLife/Views/")
	set(_jqml_title "${apptitle}")
	if("${_jqml_title}" STREQUAL "" AND "${dataroot}" MATCHES "^/?([^/]+)")
		set(_jqml_title "${CMAKE_MATCH_1}")
	endif()
	set(_jqml_title_args)
	if(NOT "${_jqml_title}" STREQUAL "" AND JQML_VERSION STREQUAL "v5")
		set(_jqml_title_args -t "${_jqml_title}")
	endif()

	message(VERBOSE "QRC_CPP_WEB_FILE ${QRC_CPP_WEB_FILE}")
	list(APPEND webdirs_n ${IMTCOREDIR}/Tools/JQML/${JQML_VERSION}/dist)
	list(APPEND webdirs_n ${buildwebdir}/Resources)

	set(TRANSLATIONS_QRC_FILE ${buildwebdir}/Resources/qmlTranslationsWeb.qrc)

	message("PREPARE RESOURCES ${PYTHONEXE} ${IMTCOREDIR}/Tools/JQML/${JQML_VERSION}/preparesources.py ${webdirs_n}")

	# HTML build
	add_custom_command(
		OUTPUT
		${buildwebdir}/Resources/index.html
		${TRANSLATIONS_QRC_FILE}
		POST_BUILD
		COMMAND ${CMAKE_COMMAND} -E make_directory ${buildwebdir}
		COMMAND ${PYTHONEXE} ${IMTCOREDIR}/Tools/JQML/${JQML_VERSION}/preparesources.py ${webdirs_n}
		COMMAND ${PYTHONEXE} ${IMTCOREDIR}/Tools/JQML/${JQML_VERSION}/generate_translations_qrc.py ${TRANSLATIONS_QRC_FILE} ${TRANSLATION_SRC_DIRS}
		WORKING_DIRECTORY ${IMTCOREDIR}/Tools/JQML/${JQML_VERSION}
		COMMAND ${CMAKE_COMMAND} -E env ${envvar}
		TARGETNAME=${TARGETNAME}
		${NODE_EXE}
		${JQML_COMPILER}
		-n index
		${_jqml_title_args}
		-i ${appicon}
		-o ${buildwebdir}/Resources/
		-m html
		DEPENDS ${DEPEND_LIST} ${_jqml_runtime} ${sdldependency}
		COMMENT "Create html for ${PROJECT_NAME}"
		VERBATIM
	)

	# v5: the compiled QML of a Release build is minified; JQML_MINIFY ON / OFF decides for any build
	set(_jqml_minify_args)
	if(JQML_VERSION STREQUAL "v5")
		if(DEFINED JQML_MINIFY)
			if(JQML_MINIFY)
				set(_jqml_minify_args --minify)
			endif()
		elseif(CMAKE_BUILD_TYPE STREQUAL "Release")
			set(_jqml_minify_args --minify)
		endif()
	endif()

	# JS build
	add_custom_command(
		OUTPUT
		${buildwebdir}/Resources/index.js
		POST_BUILD
		WORKING_DIRECTORY ${IMTCOREDIR}/Tools/JQML/${JQML_VERSION}
		COMMAND ${CMAKE_COMMAND} -E env ${envvar}
		TARGETNAME=${TARGETNAME}
		${NODE_EXE}
		${JQML_COMPILER}
		-c ${inputjs}
		-n index
		-o ${buildwebdir}/Resources/
		-r ${dataroot}
		-e ${startqml}
		-m js
		${_jqml_minify_args}
		DEPENDS ${DEPEND_LIST} ${_jqml_runtime} ${sdldependency}
		COMMENT "WEB COMPILER for ${PROJECT_NAME}"
		VERBATIM
	)

	# JQML_WEB_ALL_VERSIONS: the other versions too, version N at <ProductName>/Views/htmlN/index.html
	set(_jqml_extra_outputs)
	set(_jqml_extra_qrc_files)
	if(_jqml_all)
		foreach(_jqml_extra v3 v4 v5)
			if(_jqml_extra STREQUAL JQML_VERSION)
				continue()
			endif()

			string(SUBSTRING ${_jqml_extra} 1 1 _jqml_number)
			set(_jqml_extra_dir ${IMTCOREDIR}/Tools/JQML/${_jqml_extra})
			set(_jqml_extra_out ${buildwebdir}/Resources/${_jqml_extra})
			set(_jqml_extra_qrc ${_jqml_extra_out}/qmlJsWeb${_jqml_number}.qrc)
			jqml_runtime_files(_jqml_extra_runtime ${_jqml_extra})
			set(_jqml_extra_title_args)
			if(NOT "${_jqml_title}" STREQUAL "" AND _jqml_extra STREQUAL "v5")
				set(_jqml_extra_title_args -t "${_jqml_title}")
			endif()

			# the version's own file list under its own prefix
			file(READ ${_jqml_extra_dir}/dist/qmlJsWeb.qrc _jqml_qrc)
			string(REPLACE "prefix=\"/html\"" "prefix=\"/html${_jqml_number}\"" _jqml_qrc "${_jqml_qrc}")
			file(CONFIGURE OUTPUT ${_jqml_extra_qrc} CONTENT "${_jqml_qrc}" @ONLY)

			add_custom_command(
				OUTPUT
				${_jqml_extra_out}/index.html
				COMMAND ${CMAKE_COMMAND} -E make_directory ${_jqml_extra_out}
				COMMAND ${PYTHONEXE} ${_jqml_extra_dir}/preparesources.py ${_jqml_extra_dir}/dist ${_jqml_extra_out}
				COMMAND ${CMAKE_COMMAND} -E env ${envvar}
				TARGETNAME=${TARGETNAME}
				${NODE_EXE}
				${_jqml_extra_dir}/compiler/compiler.js
				-n index
				${_jqml_extra_title_args}
				-i ${appicon}
				-o ${_jqml_extra_out}/
				-m html
				WORKING_DIRECTORY ${_jqml_extra_dir}
				DEPENDS ${DEPEND_LIST} ${_jqml_extra_runtime} ${sdldependency}
				COMMENT "Create html ${_jqml_extra} for ${PROJECT_NAME}"
				VERBATIM
			)

			add_custom_command(
				OUTPUT
				${_jqml_extra_out}/index.js
				WORKING_DIRECTORY ${_jqml_extra_dir}
				COMMAND ${CMAKE_COMMAND} -E env ${envvar}
				TARGETNAME=${TARGETNAME}
				${NODE_EXE}
				${_jqml_extra_dir}/compiler/compiler.js
				-c ${inputjs}
				-n index
				-o ${_jqml_extra_out}/
				-r ${dataroot}
				-e ${startqml}
				-m js
				DEPENDS ${DEPEND_LIST} ${_jqml_extra_runtime} ${sdldependency} ${_jqml_extra_out}/index.html
				COMMENT "WEB COMPILER ${_jqml_extra} for ${PROJECT_NAME}"
				VERBATIM
			)

			list(APPEND _jqml_extra_outputs ${_jqml_extra_out}/index.html ${_jqml_extra_out}/index.js)
			list(APPEND _jqml_extra_qrc_files ${_jqml_extra_qrc})
		endforeach()
	endif()

	add_custom_command(
		OUTPUT ${QRC_CPP_WEB_FILE}
		COMMAND
		Qt${QT_VERSION_MAJOR}::rcc
		ARGS
		-name ${resname}Web
		${QRC_WEB_FILE}
		${TRANSLATIONS_QRC_FILE}
		${_jqml_extra_qrc_files}
		-o ${QRC_CPP_WEB_FILE}
		DEPENDS
		${buildwebdir}/Resources/index.js
		${buildwebdir}/Resources/index.html
		${TRANSLATIONS_QRC_FILE}
		${_jqml_extra_outputs}
		COMMENT
		"Compile QRC_WEB_FILE"
	)

	add_custom_target(
		WebCompiler${resname} ALL
		DEPENDS ${QRC_CPP_WEB_FILE}
	)

add_dependencies(WebCompiler${resname} ${PROJECT_NAME})

	set(QRC_QRC_FILES)

	set_property(SOURCE ${QRC_CPP_WEB_FILE} PROPERTY SKIP_AUTOMOC ON)
	target_sources(${PROJECT_NAME} PRIVATE ${QRC_CPP_WEB_FILE})

endfunction(jq_compile_web)

macro(getImtBaseQmlWebDirs webdirs buildwebdir useImtControlsStyle)
	if (NOT DEFINED useImtControlsStyle)
		set(useImtControlsStyle TRUE)
	endif()

	list(APPEND ${webdirs} ${IMTCOREDIR}/Tools/JQML/v3/dist)
	list(APPEND ${webdirs} ${buildwebdir}/Resources)

	list(APPEND ${webdirs} ${IMTCOREDIR}/Include/imtstylecontrolsqml/Qml/Fonts)
	list(APPEND ${webdirs} ${buildwebdir}/Resources)

	if (useImtControlsStyle)
		list(APPEND ${webdirs} ${IMTCOREDIR}/Include/imtstylecontrolsqml/Qml/Acf)
		list(APPEND ${webdirs} ${buildwebdir}/src/Acf)
	endif()

	list(APPEND ${webdirs} ${IMTCOREDIR}/Qml/web)
	list(APPEND ${webdirs} ${buildwebdir}/Resources)

	list(APPEND ${webdirs} ${IMTCOREDIR}/Qml/imtgui)
	list(APPEND ${webdirs} ${buildwebdir}/src/imtgui)

	list(APPEND ${webdirs} ${IMTCOREDIR}/Qml/imtguigql)
	list(APPEND ${webdirs} ${buildwebdir}/src/imtguigql)

	list(APPEND ${webdirs} ${IMTCOREDIR}/Qml/imtcolgui)
	list(APPEND ${webdirs} ${buildwebdir}/src/imtcolgui)

	list(APPEND ${webdirs} ${IMTCOREDIR}/Qml/imtdocgui)
	list(APPEND ${webdirs} ${buildwebdir}/src/imtdocgui)

	list(APPEND ${webdirs} ${IMTCOREDIR}/Qml/imtcontrols)
	list(APPEND ${webdirs} ${buildwebdir}/src/imtcontrols)

	list(APPEND ${webdirs} ${IMTCOREDIR}/Impl/ImtCoreLoc/Translations)
	list(APPEND ${webdirs} ${buildwebdir}/Resources/Translations)

	list(APPEND ${webdirs} ${IMTCOREDIR_BUILD}/AuxInclude/${TARGETNAME}/GeneratedFiles/imtbasesdl/SDL/1.0/QML/imtbaseComplexCollectionFilterSdl)
	list(APPEND ${webdirs} ${buildwebdir}/src/imtbaseComplexCollectionFilterSdl)
	
	list(APPEND ${webdirs} ${IMTCOREDIR_BUILD}/AuxInclude/${TARGETNAME}/GeneratedFiles/imtbasesdl/SDL/1.0/QML/imtbaseDocumentCollectionFilterSdl)
	list(APPEND ${webdirs} ${buildwebdir}/src/imtbaseDocumentCollectionFilterSdl)

	list(APPEND ${webdirs} ${IMTCOREDIR_BUILD}/AuxInclude/${TARGETNAME}/GeneratedFiles/imtbasesdl/SDL/1.0/QML/imtbaseImtBaseTypesSdl)
	list(APPEND ${webdirs} ${buildwebdir}/src/imtbaseImtBaseTypesSdl)

	list(APPEND ${webdirs} ${IMTCOREDIR_BUILD}/AuxInclude/${TARGETNAME}/GeneratedFiles/imtbasesdl/SDL/1.0/QML/imtbaseImtCollectionSdl)
	list(APPEND ${webdirs} ${buildwebdir}/src/imtbaseImtCollectionSdl)

	list(APPEND ${webdirs} ${IMTCOREDIR_BUILD}/AuxInclude/${TARGETNAME}/GeneratedFiles/imtbasesdl/SDL/1.0/QML/imtbaseDocumentSharesSdl)
	list(APPEND ${webdirs} ${buildwebdir}/src/imtbaseDocumentSharesSdl)

	list(APPEND ${webdirs} ${IMTCOREDIR_BUILD}/AuxInclude/${TARGETNAME}/GeneratedFiles/imtbasesdl/SDL/1.0/QML/imtbaseDocumentRevisionSdl)
	list(APPEND ${webdirs} ${buildwebdir}/src/imtbaseDocumentRevisionSdl)

	list(APPEND ${webdirs} ${IMTCOREDIR_BUILD}/AuxInclude/${TARGETNAME}/GeneratedFiles/imtappsdl/SDL/1.0/QML/imtappApplicationSdl)
	list(APPEND ${webdirs} ${buildwebdir}/src/imtappApplicationSdl)
	
	list(APPEND ${webdirs} ${IMTCOREDIR_BUILD}/AuxInclude/${TARGETNAME}/GeneratedFiles/imtbasesdl/SDL/1.0/QML/imtbaseSearchSdl)
	list(APPEND ${webdirs} ${buildwebdir}/src/imtbaseSearchSdl)
	
	list(APPEND ${webdirs} ${IMTCOREDIR_BUILD}/AuxInclude/${TARGETNAME}/GeneratedFiles/imtbasesdl/SDL/1.0/QML/imtbaseCommandsSdl)
	list(APPEND ${webdirs} ${buildwebdir}/src/imtbaseCommandsSdl)
	
	list(APPEND ${webdirs} ${IMTCOREDIR_BUILD}/AuxInclude/${TARGETNAME}/GeneratedFiles/imtbasesdl/SDL/1.0/QML/imtbaseSettingsSdl)
	list(APPEND ${webdirs} ${buildwebdir}/src/imtbaseSettingsSdl)

	list(APPEND ${webdirs} ${IMTCOREDIR_BUILD}/AuxInclude/${TARGETNAME}/GeneratedFiles/imtbasesdl/SDL/1.0/QML/imtbaseServerSettingsSdl)
	list(APPEND ${webdirs} ${buildwebdir}/src/imtbaseServerSettingsSdl)

	list(APPEND ${webdirs} ${IMTCOREDIR_BUILD}/AuxInclude/${TARGETNAME}/GeneratedFiles/imtbasesdl/SDL/1.0/QML/imtbaseCollectionDocumentServiceSdl)
	list(APPEND ${webdirs} ${buildwebdir}/src/imtbaseCollectionDocumentServiceSdl)

	list(APPEND ${webdirs} ${IMTCOREDIR_BUILD}/AuxInclude/${TARGETNAME}/GeneratedFiles/imtbasesdl/SDL/1.0/QML/imtbaseCollectionImportSdl)
	list(APPEND ${webdirs} ${buildwebdir}/src/imtbaseCollectionImportSdl)

	list(APPEND ${webdirs} ${IMTCOREDIR_BUILD}/AuxInclude/${TARGETNAME}/GeneratedFiles/imtbasesdl/SDL/1.0/QML/imtbaseUndoManagerSdl)
	list(APPEND ${webdirs} ${buildwebdir}/src/imtbaseUndoManagerSdl)
	
	list(APPEND ${webdirs} ${IMTCOREDIR_BUILD}/AuxInclude/${TARGETNAME}/GeneratedFiles/imtbasesdl/SDL/1.0/QML/imtbaseDocumentIdFilterSdl)
	list(APPEND ${webdirs} ${buildwebdir}/src/imtbaseDocumentIdFilterSdl)

	list(APPEND ${webdirs} ${IMTCOREDIR_BUILD}/AuxInclude/${TARGETNAME}/GeneratedFiles/imtbasesdl/SDL/1.0/QML/imtbaseMimeTypeSdl)
	list(APPEND ${webdirs} ${buildwebdir}/src/imtbaseMimeTypeSdl)

	list(APPEND ${webdirs} ${IMTCOREDIR_BUILD}/AuxInclude/${TARGETNAME}/GeneratedFiles/imtbasesdl/SDL/1.0/QML/imtbaseFilterableSelectSdl)
	list(APPEND ${webdirs} ${buildwebdir}/src/imtbaseFilterableSelectSdl)

	list(APPEND ${webdirs} ${IMTCOREDIR_BUILD}/AuxInclude/${TARGETNAME}/GeneratedFiles/imtbasesdl/SDL/1.0/QML/imtbaseFileSystemSdl)
	list(APPEND ${webdirs} ${buildwebdir}/src/imtbaseFileSystemSdl)

	list(APPEND ${webdirs} ${IMTCOREDIR_BUILD}/AuxInclude/${TARGETNAME}/GeneratedFiles/imtbasesdl/SDL/1.0/QML/imtbaseProgressManagerSdl)
	list(APPEND ${webdirs} ${buildwebdir}/src/imtbaseProgressManagerSdl)

	list(APPEND ${webdirs} ${IMTCOREDIR_BUILD}/AuxInclude/${TARGETNAME}/GeneratedFiles/imt2dsdl/SDL/1.0/QML/imt2dGeometrySdl)
	list(APPEND ${webdirs} ${buildwebdir}/src/imt2dGeometrySdl)

	list(APPEND ${webdirs} ${IMTCOREDIR_BUILD}/AuxInclude/${TARGETNAME}/GeneratedFiles/imt2dsdl/SDL/1.0/QML/imt2dPaintSystemSdl)
	list(APPEND ${webdirs} ${buildwebdir}/src/imt2dPaintSystemSdl)

	list(APPEND ${webdirs} ${IMTCOREDIR_BUILD}/AuxInclude/${TARGETNAME}/GeneratedFiles/imtcolorsdl/SDL/1.0/QML/imtcolorRgbColorHexSdl)
	list(APPEND ${webdirs} ${buildwebdir}/src/imtcolorRgbColorHexSdl)

	list(APPEND ${webdirs} ${IMTCOREDIR_BUILD}/AuxInclude/${TARGETNAME}/GeneratedFiles/imtcolorsdl/SDL/1.0/QML/imtcolorLabSdl)
	list(APPEND ${webdirs} ${buildwebdir}/src/imtcolorLabSdl)
endmacro(getImtBaseQmlWebDirs)

macro(getImtLicQmlWebDirs webdirs buildwebdir)
	list(APPEND ${webdirs} ${IMTCOREDIR}/Qml/imtlicgui)
	list(APPEND ${webdirs} ${buildwebdir}/src/imtlicgui)

	list(APPEND ${webdirs} ${IMTCOREDIR_BUILD}/AuxInclude/${TARGETNAME}/GeneratedFiles/imtlicsdl/SDL/1.0/QML/imtlicFeaturesSdl)
	list(APPEND ${webdirs} ${buildwebdir}/src/imtlicFeaturesSdl)

	list(APPEND ${webdirs} ${IMTCOREDIR_BUILD}/AuxInclude/${TARGETNAME}/GeneratedFiles/imtlicsdl/SDL/1.0/QML/imtlicProductsSdl)
	list(APPEND ${webdirs} ${buildwebdir}/src/imtlicProductsSdl)

	list(APPEND ${webdirs} ${IMTCOREDIR_BUILD}/AuxInclude/${TARGETNAME}/GeneratedFiles/imtlicsdl/SDL/1.0/QML/imtlicProductCollectionDocumentServiceSdl)
	list(APPEND ${webdirs} ${buildwebdir}/src/imtlicProductCollectionDocumentServiceSdl)

	list(APPEND ${webdirs} ${IMTCOREDIR_BUILD}/AuxInclude/${TARGETNAME}/GeneratedFiles/imtlicsdl/SDL/1.0/QML/imtlicLicensesSdl)
	list(APPEND ${webdirs} ${buildwebdir}/src/imtlicLicensesSdl)
endmacro(getImtLicQmlWebDirs)

macro(getImtAuthQmlWebDirs webdirs buildwebdir)
	list(APPEND ${webdirs} ${IMTCOREDIR}/Qml/imtauthgui)
	list(APPEND ${webdirs} ${buildwebdir}/src/imtauthgui)

	list(APPEND ${webdirs} ${IMTCOREDIR_BUILD}/AuxInclude/${TARGETNAME}/GeneratedFiles/imtauthsdl/SDL/1.0/QML/imtauthAssignmentsSdl)
	list(APPEND ${webdirs} ${buildwebdir}/src/imtauthAssignmentsSdl)

	list(APPEND ${webdirs} ${IMTCOREDIR_BUILD}/AuxInclude/${TARGETNAME}/GeneratedFiles/imtauthsdl/SDL/1.0/QML/imtauthGroupsSdl)
	list(APPEND ${webdirs} ${buildwebdir}/src/imtauthGroupsSdl)


	list(APPEND ${webdirs} ${IMTCOREDIR_BUILD}/AuxInclude/${TARGETNAME}/GeneratedFiles/imtauthsdl/SDL/1.0/QML/imtauthRolesSdl)
	list(APPEND ${webdirs} ${buildwebdir}/src/imtauthRolesSdl)

	list(APPEND ${webdirs} ${IMTCOREDIR_BUILD}/AuxInclude/${TARGETNAME}/GeneratedFiles/imtauthsdl/SDL/1.0/QML/imtauthUsersSdl)
	list(APPEND ${webdirs} ${buildwebdir}/src/imtauthUsersSdl)

	list(APPEND ${webdirs} ${IMTCOREDIR_BUILD}/AuxInclude/${TARGETNAME}/GeneratedFiles/imtauthsdl/SDL/1.0/QML/imtauthAuthorizationSdl)
	list(APPEND ${webdirs} ${buildwebdir}/src/imtauthAuthorizationSdl)

	list(APPEND ${webdirs} ${IMTCOREDIR_BUILD}/AuxInclude/${TARGETNAME}/GeneratedFiles/imtauthsdl/SDL/1.0/QML/imtauthProfileSdl)
	list(APPEND ${webdirs} ${buildwebdir}/src/imtauthProfileSdl)

	list(APPEND ${webdirs} ${IMTCOREDIR_BUILD}/AuxInclude/${TARGETNAME}/GeneratedFiles/imtauthsdl/SDL/1.0/QML/imtauthSessionsSdl)
	list(APPEND ${webdirs} ${buildwebdir}/src/imtauthSessionsSdl)

	list(APPEND ${webdirs} ${IMTCOREDIR_BUILD}/AuxInclude/${TARGETNAME}/GeneratedFiles/imtauthsdl/SDL/1.0/QML/imtauthPersonalAccessTokensSdl)
	list(APPEND ${webdirs} ${buildwebdir}/src/imtauthPersonalAccessTokensSdl)

	list(APPEND ${webdirs} ${IMTCOREDIR_BUILD}/AuxInclude/${TARGETNAME}/GeneratedFiles/imtauthsdl/SDL/1.0/QML/imtauthServerTokensSdl)
	list(APPEND ${webdirs} ${buildwebdir}/src/imtauthServerTokensSdl)

	list(APPEND ${webdirs} ${IMTCOREDIR_BUILD}/AuxInclude/${TARGETNAME}/GeneratedFiles/imtauthsdl/SDL/1.0/QML/imtauthConnectedProductsSdl)
	list(APPEND ${webdirs} ${buildwebdir}/src/imtauthConnectedProductsSdl)

	list(APPEND ${webdirs} ${IMTCOREDIR_BUILD}/AuxInclude/${TARGETNAME}/GeneratedFiles/imtauthsdl/SDL/1.0/QML/imtauthConnectedProductCollectionDocumentServiceSdl)
	list(APPEND ${webdirs} ${buildwebdir}/src/imtauthConnectedProductCollectionDocumentServiceSdl)

	list(APPEND ${webdirs} ${IMTCOREDIR_BUILD}/AuxInclude/${TARGETNAME}/GeneratedFiles/imtauthsdl/SDL/1.0/QML/imtauthProductPermissionCatalogSdl)
	list(APPEND ${webdirs} ${buildwebdir}/src/imtauthProductPermissionCatalogSdl)

	list(APPEND ${webdirs} ${IMTCOREDIR_BUILD}/AuxInclude/${TARGETNAME}/GeneratedFiles/imtauthsdl/SDL/1.0/QML/imtauthPermissionsSdl)
	list(APPEND ${webdirs} ${buildwebdir}/src/imtauthPermissionsSdl)

	list(APPEND ${webdirs} ${IMTCOREDIR_BUILD}/AuxInclude/${TARGETNAME}/GeneratedFiles/imtauthsdl/SDL/1.0/QML/imtauthTenantsSdl)
	list(APPEND ${webdirs} ${buildwebdir}/src/imtauthTenantsSdl)

	list(APPEND ${webdirs} ${IMTCOREDIR_BUILD}/AuxInclude/${TARGETNAME}/GeneratedFiles/imtauthsdl/SDL/1.0/QML/imtauthTenantCollectionDocumentServiceSdl)
	list(APPEND ${webdirs} ${buildwebdir}/src/imtauthTenantCollectionDocumentServiceSdl)

	list(APPEND ${webdirs} ${IMTCOREDIR_BUILD}/AuxInclude/${TARGETNAME}/GeneratedFiles/imtauthsdl/SDL/1.0/QML/imtauthRoleCollectionDocumentServiceSdl)
	list(APPEND ${webdirs} ${buildwebdir}/src/imtauthRoleCollectionDocumentServiceSdl)

	list(APPEND ${webdirs} ${IMTCOREDIR_BUILD}/AuxInclude/${TARGETNAME}/GeneratedFiles/imtauthsdl/SDL/1.0/QML/imtauthGroupCollectionDocumentServiceSdl)
	list(APPEND ${webdirs} ${buildwebdir}/src/imtauthGroupCollectionDocumentServiceSdl)

	list(APPEND ${webdirs} ${IMTCOREDIR_BUILD}/AuxInclude/${TARGETNAME}/GeneratedFiles/imtauthsdl/SDL/1.0/QML/imtauthUserCollectionDocumentServiceSdl)
	list(APPEND ${webdirs} ${buildwebdir}/src/imtauthUserCollectionDocumentServiceSdl)

	list(APPEND ${webdirs} ${IMTCOREDIR_BUILD}/AuxInclude/${TARGETNAME}/GeneratedFiles/imtauthsdl/SDL/1.0/QML/imtauthTenantMembershipsSdl)
	list(APPEND ${webdirs} ${buildwebdir}/src/imtauthTenantMembershipsSdl)

	list(APPEND ${webdirs} ${IMTCOREDIR_BUILD}/AuxInclude/${TARGETNAME}/GeneratedFiles/imtauthsdl/SDL/1.0/QML/imtauthContractsSdl)
	list(APPEND ${webdirs} ${buildwebdir}/src/imtauthContractsSdl)

	list(APPEND ${webdirs} ${IMTCOREDIR_BUILD}/AuxInclude/${TARGETNAME}/GeneratedFiles/imtauthsdl/SDL/1.0/QML/imtauthContractCatalogsSdl)
	list(APPEND ${webdirs} ${buildwebdir}/src/imtauthContractCatalogsSdl)

	list(APPEND ${webdirs} ${IMTCOREDIR_BUILD}/AuxInclude/${TARGETNAME}/GeneratedFiles/imtauthsdl/SDL/1.0/QML/imtauthTenantDirectorySdl)
	list(APPEND ${webdirs} ${buildwebdir}/src/imtauthTenantDirectorySdl)
	
endmacro(getImtAuthQmlWebDirs)

macro(getImtGeoQmlWebDirs webdirs buildwebdir)
	list(APPEND ${webdirs} ${IMTCOREDIR}/Qml/imtgeogui)
	list(APPEND ${webdirs} ${buildwebdir}/src/imtgeogui)
endmacro(getImtGeoQmlWebDirs)

macro(getImtDeskQmlWebDirs webdirs buildwebdir)
	list(APPEND ${webdirs} ${IMTCOREDIR}/Qml/imtdeskgui)
	list(APPEND ${webdirs} ${buildwebdir}/src/imtdeskgui)

	list(APPEND ${webdirs} ${IMTCOREDIR_BUILD}/AuxInclude/${TARGETNAME}/GeneratedFiles/imtdesksdl/SDL/1.0/QML/imtdeskImtDeskSdl)
	list(APPEND ${webdirs} ${buildwebdir}/src/imtdeskImtDeskSdl)

	list(APPEND ${webdirs} ${IMTCOREDIR_BUILD}/AuxInclude/${TARGETNAME}/GeneratedFiles/imtdesksdl/SDL/1.0/QML/imtdeskTicketCollectionDocumentServiceSdl)
	list(APPEND ${webdirs} ${buildwebdir}/src/imtdeskTicketCollectionDocumentServiceSdl)
endmacro(getImtDeskQmlWebDirs)

macro(getImtTagQmlWebDirs webdirs buildwebdir)
	list(APPEND ${webdirs} ${IMTCOREDIR}/Qml/imttaggui)
	list(APPEND ${webdirs} ${buildwebdir}/src/imttaggui)

	list(APPEND ${webdirs} ${IMTCOREDIR_BUILD}/AuxInclude/${TARGETNAME}/GeneratedFiles/imttagsdl/SDL/1.0/QML/imttagTagsSdl)
	list(APPEND ${webdirs} ${buildwebdir}/src/imttagTagsSdl)
endmacro(getImtTagQmlWebDirs)

macro(getImtNotifyQmlWebDirs webdirs buildwebdir)
	list(APPEND ${webdirs} ${IMTCOREDIR}/Qml/imtnotifygui)
	list(APPEND ${webdirs} ${buildwebdir}/src/imtnotifygui)

	list(APPEND ${webdirs} ${IMTCOREDIR_BUILD}/AuxInclude/${TARGETNAME}/GeneratedFiles/imtnotifysdl/SDL/1.0/QML/imtnotifyNotificationsSdl)
	list(APPEND ${webdirs} ${buildwebdir}/src/imtnotifyNotificationsSdl)
endmacro(getImtNotifyQmlWebDirs)

macro(getImtChatQmlWebDirs webdirs buildwebdir)
	list(APPEND ${webdirs} ${IMTCOREDIR}/Qml/imtchatgui)
	list(APPEND ${webdirs} ${buildwebdir}/src/imtchatgui)

	list(APPEND ${webdirs} ${IMTCOREDIR_BUILD}/AuxInclude/${TARGETNAME}/GeneratedFiles/imtchatsdl/SDL/1.0/QML/imtchatImtChatSdl)
	list(APPEND ${webdirs} ${buildwebdir}/src/imtchatImtChatSdl)

	list(APPEND ${webdirs} ${IMTCOREDIR_BUILD}/AuxInclude/${TARGETNAME}/GeneratedFiles/imtchatsdl/SDL/1.0/QML/imtchatConversationCollectionDocumentServiceSdl)
	list(APPEND ${webdirs} ${buildwebdir}/src/imtchatConversationCollectionDocumentServiceSdl)
endmacro(getImtChatQmlWebDirs)

macro(getImtCoreQmlWebDirs webdirs buildwebdir)
	set(useImtControlsStyle TRUE)
	if(${ARGC} GREATER 2)
		set(useImtControlsStyle ${ARGV2})
	endif()

	getImtBaseQmlWebDirs(${webdirs} ${buildwebdir} ${useImtControlsStyle})
	getImtLicQmlWebDirs(${webdirs} ${buildwebdir})
	getImtAuthQmlWebDirs(${webdirs} ${buildwebdir})
	getImtGeoQmlWebDirs(${webdirs} ${buildwebdir})
	getImtDeskQmlWebDirs(${webdirs} ${buildwebdir})
	getImtTagQmlWebDirs(${webdirs} ${buildwebdir})
	getImtNotifyQmlWebDirs(${webdirs} ${buildwebdir})
	getImtChatQmlWebDirs(${webdirs} ${buildwebdir})
endmacro(getImtCoreQmlWebDirs)
