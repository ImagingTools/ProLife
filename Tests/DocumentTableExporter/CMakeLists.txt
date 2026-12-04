# Unit test of the table export (prolifedata::CDocumentTableExporter).
# It needs Qt only, not ACF or ImtCore:
#   cmake -S Tests/DocumentTableExporter -B build-export-test && cmake --build build-export-test && ctest --test-dir build-export-test
cmake_minimum_required(VERSION 3.16)

project(DocumentTableExporterTest LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

find_package(QT NAMES Qt6 Qt5 REQUIRED COMPONENTS Core Test)
find_package(Qt${QT_VERSION_MAJOR} REQUIRED COMPONENTS Core Test)

add_executable(DocumentTableExporterTest
	CDocumentTableExporterTest.cpp
	TestData.h
	${CMAKE_CURRENT_LIST_DIR}/../../Include/prolifedata/CDocumentTableExporter.cpp
)

target_include_directories(DocumentTableExporterTest PRIVATE ${CMAKE_CURRENT_LIST_DIR}/../../Include)
target_link_libraries(DocumentTableExporterTest PRIVATE Qt${QT_VERSION_MAJOR}::Core Qt${QT_VERSION_MAJOR}::Test)

enable_testing()
add_test(NAME DocumentTableExporterTest COMMAND DocumentTableExporterTest)
