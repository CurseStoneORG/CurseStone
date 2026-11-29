cmake_minimum_required(VERSION 3.24)
project(EntityProbe LANGUAGES CXX)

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
