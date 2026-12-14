cmake_minimum_required(VERSION 3.16)
include($ENV{IDF_PATH}/tools/cmake/project.cmake)

set(PROJECT_VER "2.2.0")
idf_build_set_property(MINIMAL_BUILD ON)
project(FoloToy-AI-Passport)
