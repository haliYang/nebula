set(NEBULA_THEME_PACK_SOURCE "${CMAKE_CURRENT_SOURCE_DIR}/ember-noir")
set(NEBULA_THEME_PACK_BUILD "${CMAKE_BINARY_DIR}/plugins/themes/ember-noir")
set(NEBULA_CORE_THEME_PACK_SOURCE
    "${CMAKE_CURRENT_SOURCE_DIR}/nebula-core-pack")
set(NEBULA_CORE_THEME_PACK_BUILD
    "${CMAKE_BINARY_DIR}/plugins/themes/nebula-core-pack")
set(NEBULA_VSCODE_THEME_PACK_SOURCE
    "${CMAKE_CURRENT_SOURCE_DIR}/vscode-pack")
set(NEBULA_VSCODE_THEME_PACK_BUILD
    "${CMAKE_BINARY_DIR}/plugins/themes/vscode-pack")
set(NEBULA_VISUAL_STUDIO_THEME_PACK_SOURCE
    "${CMAKE_CURRENT_SOURCE_DIR}/visual-studio-pack")
set(NEBULA_VISUAL_STUDIO_THEME_PACK_BUILD
    "${CMAKE_BINARY_DIR}/plugins/themes/visual-studio-pack")

# Theme packs are data-only plugins. Copy them into the development tree so
# the same directory discovery code used by installed packages can be tested.
file(COPY "${NEBULA_THEME_PACK_SOURCE}/" DESTINATION "${NEBULA_THEME_PACK_BUILD}")
file(COPY "${NEBULA_CORE_THEME_PACK_SOURCE}/"
    DESTINATION "${NEBULA_CORE_THEME_PACK_BUILD}")
file(COPY "${NEBULA_VSCODE_THEME_PACK_SOURCE}/"
    DESTINATION "${NEBULA_VSCODE_THEME_PACK_BUILD}")
file(COPY "${NEBULA_VISUAL_STUDIO_THEME_PACK_SOURCE}/"
    DESTINATION "${NEBULA_VISUAL_STUDIO_THEME_PACK_BUILD}")

install(DIRECTORY ember-noir nebula-core-pack vscode-pack visual-studio-pack
    DESTINATION plugins/themes
    COMPONENT NebulaPlugins
)
