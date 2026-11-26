cmake_minimum_required(VERSION 3.20)
project(dkr_host_tools LANGUAGES CXX)

# RT64 embeds compiled shaders with its file_to_c tool at build time. The tool
# is host-native, so a cross-compiled product cannot build or run the Switch
# copy. The Switch configure invokes this project with the default host
# generator and passes the resulting executable as DKR_HOST_FILE_TO_C.
if(NOT DKR_FILE_TO_C_SOURCE)
    message(FATAL_ERROR "DKR_FILE_TO_C_SOURCE must point at RT64's file_to_c.cpp")
endif()

add_executable(file_to_c "${DKR_FILE_TO_C_SOURCE}")
set_target_properties(file_to_c PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    CXX_EXTENSIONS OFF)
