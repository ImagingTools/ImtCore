# Web client build: jq_compile_web compiles the QML of a product with the JQML compiler of Tools/JQML/<version>.

# Declared only when not set yet, so a value given before keeps working as it did
if(NOT DEFINED JQML_VERSION)
	set(JQML_VERSION "" CACHE STRING "JQML version served at <ProductName>/Views/html/: v4 or v5; empty takes the product's jqmlversion, then v4")
	set_property(CACHE JQML_VERSION PROPERTY STRINGS "" v4 v5)
endif()
if(NOT DEFINED JQML_WEB_ALL_VERSIONS)
	set(JQML_WEB_ALL_VERSIONS "" CACHE STRING "Also build the other JQML versions, version N at <ProductName>/Views/htmlN/: ON or OFF; empty takes the product's jqmlallversions, then OFF")
	set_property(CACHE JQML_WEB_ALL_VERSIONS PROPERTY STRINGS "" ON OFF)
endif()

# PYTHONEXE and NODE_EXE: the values of the caller, then the PYTHONEXE environment variable, then the platform defaults.
macro(jqml_find_tools)
	if(NOT PYTHONEXE)
		set(PYTHONEXE "$ENV{PYTHONEXE}")
	endif()
	if(NOT PYTHONEXE)
		if(WIN32)
			set(PYTHONEXE python.exe)
		else()
			set(PYTHONEXE python3)
		endif()
	endif()

	if(NOT NODE_EXE)
		if(MSVC)
			set(NODE_EXE ${IMTCOREDIR}/3rdParty/nodejs/node.exe)
		else()
			set(NODE_EXE node)
		endif()
	endif()
endmacro()

# Resolve and validate the selected JQML compiler version:
# JQML_VERSION (CMake), then the JQML_VERSION environment variable, then the product's jqmlversion, then v4.
function(jqml_resolve_version out_version out_compiler)
	if(NOT "${JQML_VERSION}" STREQUAL "")
		set(_jqml_version "${JQML_VERSION}")
	elseif(NOT "$ENV{JQML_VERSION}" STREQUAL "")
		set(_jqml_version "$ENV{JQML_VERSION}")
	elseif(NOT "${jqmlversion}" STREQUAL "")
		set(_jqml_version "${jqmlversion}")
	else()
		set(_jqml_version "v4")
	endif()

	if(NOT "${_jqml_version}" MATCHES "^v[45]$")
		message(FATAL_ERROR "JQML_VERSION must be v4 or v5 (got '${_jqml_version}')")
	endif()

	set(_jqml_compiler "${IMTCOREDIR}/Tools/JQML/${_jqml_version}/compiler/compiler.js")
	if(NOT EXISTS "${_jqml_compiler}")
		message(FATAL_ERROR "JQML compiler for ${_jqml_version} was not found: ${_jqml_compiler}")
	endif()

	set(${out_version} "${_jqml_version}" PARENT_SCOPE)
	set(${out_compiler} "${_jqml_compiler}" PARENT_SCOPE)
endfunction()

# Qml files declared by every qmldir that JQML compiles for CONFIG_PATH, in OUT_VAR; OUT_VAR_OK is FALSE when the
# compiler could not list them. The list is suitable for add_custom_command DEPENDS. Paths use forward slashes.
function(jqml_qmldir_qml_files out_var config_path)
	jqml_resolve_version(_jqml_version _jqml_compiler)
	jqml_find_tools()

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
		message(STATUS "JQML --list-qml failed for ${config_path}: ${_jqml_error}")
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
# editor plugins, the Playwright client and dist, plus the runtime bundles of dist. CONFIGURE_DEPENDS: a file that is
# added or removed is seen by the next build.
function(jqml_runtime_files out_var version)
	set(_jqml_dir "${IMTCOREDIR}/Tools/JQML/${version}")
	file(GLOB _jqml_children CONFIGURE_DEPENDS LIST_DIRECTORIES true "${_jqml_dir}/*")

	set(_jqml_sources)
	foreach(_jqml_child ${_jqml_children})
		get_filename_component(_jqml_name "${_jqml_child}" NAME)
		if(IS_DIRECTORY "${_jqml_child}" AND NOT _jqml_name MATCHES "^(node_modules|tests?|plugins|playwright|dist)$")
			file(GLOB_RECURSE _jqml_found CONFIGURE_DEPENDS "${_jqml_child}/*.js")
			list(APPEND _jqml_sources ${_jqml_found})
		endif()
	endforeach()

	file(GLOB _jqml_bundles CONFIGURE_DEPENDS "${_jqml_dir}/dist/core.js" "${_jqml_dir}/dist/qmlcompiler.js")
	list(APPEND _jqml_sources ${_jqml_bundles})

	set(${out_var} "${_jqml_sources}" PARENT_SCOPE)
endfunction()

# Compiles the web client of a product into the Qt resource ${resname}Web, served at ${dataroot}.
# Reads the variables of the caller: buildwebdir, resname, inputjs, startqml, dataroot, appicon, apptitle, envvar, sdldependency,
# TARGETNAME, the product defaults jqmlversion and jqmlallversions, and jqmltranslationdirs, the folders of the
# product's own .ts files. The QML comes from the config inputjs (its dirs and includes), not from CMake.
function(jq_compile_web)
	jqml_resolve_version(_jqml_version _jqml_compiler)
	message(STATUS "JQML ${_jqml_version} for ${PROJECT_NAME}")

	# JQML_WEB_ALL_VERSIONS (CMake), then the environment variable, then the product's jqmlallversions
	if(NOT "${JQML_WEB_ALL_VERSIONS}" STREQUAL "")
		set(_jqml_all "${JQML_WEB_ALL_VERSIONS}")
	elseif(NOT "$ENV{JQML_WEB_ALL_VERSIONS}" STREQUAL "")
		set(_jqml_all "$ENV{JQML_WEB_ALL_VERSIONS}")
	else()
		set(_jqml_all "${jqmlallversions}")
	endif()
	message(STATUS "JQML all versions for ${PROJECT_NAME}: ${_jqml_all}")

	jqml_find_tools()

	# v5 only, so v4 builds configure as before: a missing submodule, an LFS pointer instead of node.exe,
	# no node on the PATH or a node older than 12 fail here, not in the build
	if(_jqml_version STREQUAL "v5" OR _jqml_all)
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

	# The qml files of the qmldir modules, the start file and the config are the dependencies of the client
	set(_jqml_qml_depends)
	if(inputjs)
		jqml_qmldir_qml_files(_jqml_qml_files "${inputjs}")
		if(NOT _jqml_qml_files_OK)
			message(WARNING "JQML: the qml files of ${inputjs} are not known (see the message above), a changed qml file does not rebuild the web client of ${PROJECT_NAME}")
		endif()
		list(APPEND _jqml_qml_depends ${_jqml_qml_files} ${startqml} ${inputjs})

		# The .js files next to them: a qml file imports them by a relative path (import "X.js" as Y), but --list-qml
		# lists only qml files, so a changed .js did not compile the client again. CONFIGURE_DEPENDS: a new one is seen too.
		set(_jqml_qml_dirs)
		foreach(_jqml_qml_file ${_jqml_qml_files} ${startqml})
			get_filename_component(_jqml_qml_dir "${_jqml_qml_file}" DIRECTORY)
			get_filename_component(_jqml_qml_dir "${_jqml_qml_dir}" ABSOLUTE)
			list(APPEND _jqml_qml_dirs "${_jqml_qml_dir}")
		endforeach()
		list(REMOVE_DUPLICATES _jqml_qml_dirs)
		foreach(_jqml_qml_dir ${_jqml_qml_dirs})
			file(GLOB _jqml_js_files CONFIGURE_DEPENDS "${_jqml_qml_dir}/*.js")
			list(APPEND _jqml_qml_depends ${_jqml_js_files})
		endforeach()
	endif()

	# The .ts files served at Translations/, where the v5 runtime loads them from (v4 embeds the translation_dir
	# of the config instead): the ones of ImtCore and the product's own
	set(_jqml_translation_dirs ${IMTCOREDIR}/Impl/ImtCoreLoc/Translations ${jqmltranslationdirs})

	set(_jqml_dir ${IMTCOREDIR}/Tools/JQML/${_jqml_version})
	set(_jqml_resources ${buildwebdir}/Resources)
	set(_jqml_qrc ${_jqml_resources}/qmlJsWeb.qrc)
	set(_jqml_translations_qrc ${_jqml_resources}/qmlTranslationsWeb.qrc)
	set(_jqml_qrc_cpp ${_jqml_resources}/qrc_${resname}Web.cpp)
	jqml_runtime_files(_jqml_runtime ${_jqml_version})

	# Page title for v5: the product's apptitle, else the product folder of dataroot ("/ProLife/Views/")
	set(_jqml_title "${apptitle}")
	if("${_jqml_title}" STREQUAL "" AND "${dataroot}" MATCHES "^/?([^/]+)")
		set(_jqml_title "${CMAKE_MATCH_1}")
	endif()
	set(_jqml_title_args)
	if(NOT "${_jqml_title}" STREQUAL "" AND _jqml_version STREQUAL "v5")
		set(_jqml_title_args -t "${_jqml_title}")
	endif()

	# HTML page, runtime files and translations
	add_custom_command(
		OUTPUT
			${_jqml_resources}/index.html
			${_jqml_translations_qrc}
		COMMAND ${CMAKE_COMMAND} -E make_directory ${buildwebdir}
		COMMAND ${PYTHONEXE} ${_jqml_dir}/preparesources.py ${_jqml_dir}/dist ${_jqml_resources}
		COMMAND ${PYTHONEXE} ${_jqml_dir}/generate_translations_qrc.py ${_jqml_translations_qrc} ${_jqml_translation_dirs}
		COMMAND ${CMAKE_COMMAND} -E env ${envvar} TARGETNAME=${TARGETNAME}
			${NODE_EXE} ${_jqml_compiler}
			-n index
			${_jqml_title_args}
			-i ${appicon}
			-o ${_jqml_resources}/
			-m html
		WORKING_DIRECTORY ${_jqml_dir}
		DEPENDS ${_jqml_qml_depends} ${_jqml_runtime} ${sdldependency}
		COMMENT "Create html for ${PROJECT_NAME}"
		VERBATIM
	)

	# v5: the compiled QML of a Release build is minified; JQML_MINIFY ON / OFF decides for any build
	set(_jqml_minify_args)
	if(_jqml_version STREQUAL "v5")
		if(DEFINED JQML_MINIFY)
			if(JQML_MINIFY)
				set(_jqml_minify_args --minify)
			endif()
		elseif(CMAKE_BUILD_TYPE STREQUAL "Release")
			set(_jqml_minify_args --minify)
		endif()
	endif()

	# Compiled QML
	add_custom_command(
		OUTPUT ${_jqml_resources}/index.js
		COMMAND ${CMAKE_COMMAND} -E env ${envvar} TARGETNAME=${TARGETNAME}
			${NODE_EXE} ${_jqml_compiler}
			-c ${inputjs}
			-n index
			-o ${_jqml_resources}/
			-r ${dataroot}
			-e ${startqml}
			-m js
			${_jqml_minify_args}
		WORKING_DIRECTORY ${_jqml_dir}
		DEPENDS ${_jqml_qml_depends} ${_jqml_runtime} ${sdldependency}
		COMMENT "WEB COMPILER for ${PROJECT_NAME}"
		VERBATIM
	)

	# JQML_WEB_ALL_VERSIONS: the other version too, version N at <ProductName>/Views/htmlN/index.html
	set(_jqml_extra_outputs)
	set(_jqml_extra_qrc_files)
	if(_jqml_all)
		foreach(_jqml_extra v4 v5)
			if(_jqml_extra STREQUAL _jqml_version)
				continue()
			endif()

			string(SUBSTRING ${_jqml_extra} 1 1 _jqml_number)
			set(_jqml_extra_dir ${IMTCOREDIR}/Tools/JQML/${_jqml_extra})
			set(_jqml_extra_out ${_jqml_resources}/${_jqml_extra})
			set(_jqml_extra_qrc ${_jqml_extra_out}/qmlJsWeb${_jqml_number}.qrc)
			jqml_runtime_files(_jqml_extra_runtime ${_jqml_extra})
			set(_jqml_extra_title_args)
			if(NOT "${_jqml_title}" STREQUAL "" AND _jqml_extra STREQUAL "v5")
				set(_jqml_extra_title_args -t "${_jqml_title}")
			endif()

			# the version's own file list under its own prefix
			file(READ ${_jqml_extra_dir}/dist/qmlJsWeb.qrc _jqml_extra_qrc_content)
			string(REPLACE "prefix=\"/html\"" "prefix=\"/html${_jqml_number}\"" _jqml_extra_qrc_content "${_jqml_extra_qrc_content}")
			file(CONFIGURE OUTPUT ${_jqml_extra_qrc} CONTENT "${_jqml_extra_qrc_content}" @ONLY)

			add_custom_command(
				OUTPUT ${_jqml_extra_out}/index.html
				COMMAND ${CMAKE_COMMAND} -E make_directory ${_jqml_extra_out}
				COMMAND ${PYTHONEXE} ${_jqml_extra_dir}/preparesources.py ${_jqml_extra_dir}/dist ${_jqml_extra_out}
				COMMAND ${CMAKE_COMMAND} -E env ${envvar} TARGETNAME=${TARGETNAME}
					${NODE_EXE} ${_jqml_extra_dir}/compiler/compiler.js
					-n index
					${_jqml_extra_title_args}
					-i ${appicon}
					-o ${_jqml_extra_out}/
					-m html
				WORKING_DIRECTORY ${_jqml_extra_dir}
				DEPENDS ${_jqml_qml_depends} ${_jqml_extra_runtime} ${sdldependency}
				COMMENT "Create html ${_jqml_extra} for ${PROJECT_NAME}"
				VERBATIM
			)

			add_custom_command(
				OUTPUT ${_jqml_extra_out}/index.js
				COMMAND ${CMAKE_COMMAND} -E env ${envvar} TARGETNAME=${TARGETNAME}
					${NODE_EXE} ${_jqml_extra_dir}/compiler/compiler.js
					-c ${inputjs}
					-n index
					-o ${_jqml_extra_out}/
					-r ${dataroot}
					-e ${startqml}
					-m js
				WORKING_DIRECTORY ${_jqml_extra_dir}
				DEPENDS ${_jqml_qml_depends} ${_jqml_extra_runtime} ${sdldependency} ${_jqml_extra_out}/index.html
				COMMENT "WEB COMPILER ${_jqml_extra} for ${PROJECT_NAME}"
				VERBATIM
			)

			list(APPEND _jqml_extra_outputs ${_jqml_extra_out}/index.html ${_jqml_extra_out}/index.js)
			list(APPEND _jqml_extra_qrc_files ${_jqml_extra_qrc})
		endforeach()
	endif()

	add_custom_command(
		OUTPUT ${_jqml_qrc_cpp}
		COMMAND Qt${QT_VERSION_MAJOR}::rcc
			-name ${resname}Web
			${_jqml_qrc}
			${_jqml_translations_qrc}
			${_jqml_extra_qrc_files}
			-o ${_jqml_qrc_cpp}
		DEPENDS
			${_jqml_resources}/index.js
			${_jqml_resources}/index.html
			${_jqml_translations_qrc}
			${_jqml_extra_outputs}
		COMMENT "Compile the web resources of ${PROJECT_NAME}"
	)

	add_custom_target(WebCompiler${resname} ALL DEPENDS ${_jqml_qrc_cpp})
	add_dependencies(WebCompiler${resname} ${PROJECT_NAME})

	set_property(SOURCE ${_jqml_qrc_cpp} PROPERTY SKIP_AUTOMOC ON)
	target_sources(${PROJECT_NAME} PRIVATE ${_jqml_qrc_cpp})
endfunction(jq_compile_web)
