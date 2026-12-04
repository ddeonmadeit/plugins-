dd_add_plugin(Sunday
    PRODUCT_NAME "Sunday"
    PLUGIN_CODE  Sndy
    KIND         SYNTH
    VERSION      1.0.0
    PRESETS_DIR  Presets
    SOURCES
        Source/PluginProcessor.cpp
        Source/PluginEditor.cpp
        Source/Params.cpp
        Source/Choir.cpp
        Source/Library.cpp
        Source/Lyrics.cpp
        Source/Views.cpp)
