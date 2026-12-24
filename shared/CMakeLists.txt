# What all os plugins share on the panel: add_subdirectory() this after JUCE, then link os_shared_ui.
juce_add_binary_data(OslFonts SOURCES  # SIL OFL, licences next to them
  fonts/Inter-Regular.ttf fonts/Inter-SemiBold.ttf fonts/JetBrainsMono-Regular.ttf fonts/JetBrainsMono-Bold.ttf)
# Knobs, keys and surfaces, rendered by art/
file(GLOB PANEL_ART CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/panel/*.png ${CMAKE_CURRENT_SOURCE_DIR}/panel/*.jpg)
juce_add_binary_data(PanelArt HEADER_NAME PanelArt.h NAMESPACE PanelArt SOURCES ${PANEL_ART})
set_target_properties(OslFonts PanelArt PROPERTIES POSITION_INDEPENDENT_CODE ON)

add_library(os_shared_ui INTERFACE)
target_include_directories(os_shared_ui INTERFACE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(os_shared_ui INTERFACE OslFonts PanelArt)

# macOS: signs a plugin's finished bundles, and fails the build if one isn't valid. JUCE and the linker sign before the
# last files (such as moduleinfo.json) are in place, which breaks the signature. Call it right after juce_add_plugin.
function(os_sign_bundles plugin)
  if(NOT APPLE)
    return()
  endif()
  foreach(format VST3 AU Standalone)
    add_custom_command(TARGET ${plugin}_${format} POST_BUILD
      COMMAND codesign --force --sign - "$<TARGET_BUNDLE_DIR:${plugin}_${format}>"
      COMMAND codesign --verify --deep --strict "$<TARGET_BUNDLE_DIR:${plugin}_${format}>"
      VERBATIM)
  endforeach()
endfunction()
