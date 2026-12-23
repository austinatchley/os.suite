# The header-only engine as a target, for other plugins in this repository.
add_library(os_limiter INTERFACE)
target_include_directories(os_limiter SYSTEM INTERFACE ${CMAKE_CURRENT_LIST_DIR}/include ${CMAKE_CURRENT_LIST_DIR}/third_party)
