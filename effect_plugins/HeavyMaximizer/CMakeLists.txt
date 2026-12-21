juce_add_binary_data(HeavyArt NAMESPACE HeavyArt HEADER_NAME HeavyArt.h SOURCES Assets/Mist.png)

juce_add_plugin(HeavyMaximizer
    VERSION 0.1.1
    COMPANY_NAME "Melancholy Dolphin"
    BUNDLE_ID com.melancholydolphin.heavymaximizer
    PLUGIN_MANUFACTURER_CODE Mdph
    PLUGIN_CODE HvMx
    PRODUCT_NAME "Heavy Maximizer"
    FORMATS VST3 Standalone
    VST3_CATEGORIES Fx Dynamics Mastering
    COPY_PLUGIN_AFTER_BUILD FALSE)

target_sources(HeavyMaximizer PRIVATE Source/Engine.cpp Source/Processor.cpp Source/Panel.cpp Source/Learn.cpp)
target_include_directories(HeavyMaximizer PRIVATE Source)
target_compile_features(HeavyMaximizer PRIVATE cxx_std_20)
target_compile_definitions(HeavyMaximizer PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
target_link_libraries(HeavyMaximizer PRIVATE HeavyArt juce::juce_audio_utils PUBLIC juce::juce_recommended_config_flags)

add_executable(HeavyChecks EXCLUDE_FROM_ALL Tests/Checks.cpp)
target_compile_features(HeavyChecks PRIVATE cxx_std_20)
target_include_directories(HeavyChecks PRIVATE $<TARGET_PROPERTY:HeavyMaximizer,INCLUDE_DIRECTORIES>)
target_compile_definitions(HeavyChecks PRIVATE $<TARGET_PROPERTY:HeavyMaximizer,COMPILE_DEFINITIONS>)
target_link_libraries(HeavyChecks PRIVATE HeavyMaximizer)
juce_add_console_app(HeavyHost VERSION 0.1.0 PRODUCT_NAME "HeavyHost")
set_target_properties(HeavyHost PROPERTIES EXCLUDE_FROM_ALL TRUE)
target_sources(HeavyHost PRIVATE Tests/Host.cpp)
target_compile_features(HeavyHost PRIVATE cxx_std_20)
target_compile_definitions(HeavyHost PRIVATE JUCE_PLUGINHOST_VST3=1 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
target_link_libraries(HeavyHost PRIVATE juce::juce_audio_processors juce::juce_recommended_config_flags)
if(MSVC)
    target_compile_options(HeavyHost PRIVATE /MP5 /utf-8)
    target_compile_options(HeavyMaximizer PRIVATE /MP5 /utf-8)
    target_compile_options(HeavyChecks PRIVATE /utf-8)
endif()
