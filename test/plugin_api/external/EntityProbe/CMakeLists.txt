cmake_minimum_required(VERSION 3.24)
project(EntityProbe LANGUAGES CXX)

# The SDK's public headers use C++17 nested-namespace definitions (and
# the core mirror uses C++20 shapes); MSVC's default is /std:c++14 and
# fails with C2429 unless the consumer project opts in explicitly.
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# The F10 external-plugin proof: builds against the INSTALLED SDK only
# (find_package), no access to the CurseStone source tree.
find_package(CurseStone 1.0 REQUIRED)

add_library(EntityProbe SHARED EntityProbe.cpp)
target_link_libraries(EntityProbe PRIVATE cursestone::sdk)
set_target_properties(EntityProbe PROPERTIES
    PREFIX ""
    CXX_VISIBILITY_PRESET hidden
)
# Stamp the descriptor with the installed SDK's ABI hash (F8 contract).
target_compile_definitions(EntityProbe PRIVATE
    CURSESTONE_ABI_HASH="${CurseStone_ABI_HASH}"
)
