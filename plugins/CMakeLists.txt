add_subdirectory(provider_openai_compatible)
add_subdirectory(markdown_md4c)
add_subdirectory(markdown_webengine)
option(
    NEBULA_BUILD_WEBENGINE_SUITE_PLUGIN
    "Build the optional WebEngine preview, Live Editor and export plugin"
    ON)
if(NEBULA_BUILD_WEBENGINE_SUITE_PLUGIN)
    add_subdirectory(webengine_suite)
endif()
option(
    NEBULA_BUILD_RELATIONSHIP_GRAPH_WEB_PLUGIN
    "Build optional Canvas and neural relationship graph views"
    ON)
if(NEBULA_BUILD_RELATIONSHIP_GRAPH_WEB_PLUGIN)
    add_subdirectory(relationship_graph_web)
endif()
add_subdirectory(themes)
add_subdirectory(tools)
