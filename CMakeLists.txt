cmake_minimum_required(VERSION 3.20)
project(AutoOper LANGUAGES CXX)

add_subdirectory(third_party/imgui)
add_executable(AutoOper WIN32 src/main.cpp)
target_compile_features(AutoOper PRIVATE cxx_std_23)
target_link_libraries(AutoOper PRIVATE imgui)

if(MINGW)
    target_link_options(AutoOper PRIVATE -static)
elseif(MSVC)
    target_compile_options(AutoOper PRIVATE /utf-8)
endif()
