project(prolifeqml LANGUAGES CXX)

include(${IMTCOREDIR}/Config/CMake/WebCompiler.cmake)
include(${ACFDIR}/Config/CMake/StaticConfig.cmake)

if(NOT DEFINED PYTHONEXE)
	set(PYTHONEXE "$ENV{PYTHONEXE}")
endif()

set(buildwebdir ${BUILDDIR}/ProLife/AuxInclude/Web)

if(DEFINED WEB_COMPILE AND WEB_COMPILE)
	add_compile_definitions(WEB_COMPILE)
	# jq_compile_web derives the Qt resource name from resname, and Q_INIT_RESOURCE
	# in the applications expects ${PROJECT_NAME}Web.
	set(resname "${PROJECT_NAME}")
	set(inputjs "${PROLIFEDIR}/Qml/Include/prolifeqml/prolife.json")
	set(appicon "../Icons/ProLifeIcon.svg")
	set(dataroot "/ProLife/Views/")
	set(startqml "${PROLIFEDIR}/Qml/Include/prolifeqml/ProLifeWeb.qml")
	set(jqmltranslationdirs "${PROLIFEDIR}/Impl/ProLifeLoc/Translations")
	# overridden by JQML_VERSION and JQML_WEB_ALL_VERSIONS
	set(jqmlversion "v5")
	set(jqmlallversions ON)

	jq_compile_web()
endif()

