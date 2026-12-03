cmake_minimum_required(VERSION 3.22)

# 强制全局所有子目录（JUCE, JIVE 等）默认采用 CMP0141 NEW (Embedded /Z7 调试符号)
set(CMAKE_POLICY_DEFAULT_CMP0141 NEW)
if (POLICY CMP0141)
    cmake_policy(SET CMP0141 NEW)
endif()
set(CMAKE_MSVC_DEBUG_INFORMATION_FORMAT "$<$<CONFIG:Debug,RelWithDebInfo>:Embedded>" CACHE STRING "" FORCE)

# 定义项目名称与版本
project(devpiano VERSION 1.6.0)
if (MSVC)
    # 将默认 /Zi 替换为 /Z7 (Embedded 调试符号，支持 sccache 分布式缓存与并发无锁编译)
    string(REPLACE "/Zi" "/Z7" CMAKE_C_FLAGS_DEBUG "${CMAKE_C_FLAGS_DEBUG}")
    string(REPLACE "/Zi" "/Z7" CMAKE_CXX_FLAGS_DEBUG "${CMAKE_CXX_FLAGS_DEBUG}")
    string(REPLACE "/Zi" "/Z7" CMAKE_C_FLAGS_RELWITHDEBINFO "${CMAKE_C_FLAGS_RELWITHDEBINFO}")
    string(REPLACE "/Zi" "/Z7" CMAKE_CXX_FLAGS_RELWITHDEBINFO "${CMAKE_CXX_FLAGS_RELWITHDEBINFO}")

    # 启用 /FS (Force Synchronous PDB Writes) 彻底杜绝 C1041 锁冲突
    add_compile_options($<$<COMPILE_LANGUAGE:C,CXX>:/FS>)

    # 链接器性能优化：
    # 1. 禁用 /INCREMENTAL（避免生成增量链接垫片与 ILINK 锁开销）
    # 2. Release LTCG 启用 8 线程并发代码生成 (/CGTHREADS:8)
    add_link_options("/INCREMENTAL:NO" "$<$<CONFIG:Release,RelWithDebInfo>:/CGTHREADS:8>")
endif()
# ========================================================
# 高速链接器检测与启用 (mold / lld 极大缩短链接时间)
# ========================================================
if (NOT MSVC AND CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
    find_program(MOLD_LINKER_EXE mold)
    find_program(LLD_LINKER_EXE NAMES ld.lld lld)
    if (MOLD_LINKER_EXE)
        add_link_options("-fuse-ld=mold")
        message(STATUS "High-speed linker: mold enabled (${MOLD_LINKER_EXE})")
    elseif (LLD_LINKER_EXE)
        add_link_options("-fuse-ld=lld")
        message(STATUS "High-speed linker: lld enabled (${LLD_LINKER_EXE})")
    endif()
endif()

# ========================================================
# 编译耗时性能跟踪与火焰图剖析 (-ftime-trace)
# ========================================================
option(ENABLE_TIME_TRACE "Enable Clang -ftime-trace profiling" OFF)
if (ENABLE_TIME_TRACE)
    if (CMAKE_CXX_COMPILER_ID MATCHES "Clang")
        add_compile_options(-ftime-trace)
        message(STATUS "Build Profiling: Clang -ftime-trace enabled")
    else()
        message(WARNING "ENABLE_TIME_TRACE is only supported for Clang compilers")
    endif()
endif()


# ========================================================
# 1. 引入 JUCE 框架
# ========================================================
# 告诉 CMake 将 JUCE 目录作为子项目添加进构建树
add_subdirectory(submodules/JUCE)

# 清理 juce_recommended_config_flags 中可能残留的 /Zi 接口选项，确保 100% 使用 /Z7
if (MSVC AND TARGET juce_recommended_config_flags)
    get_target_property(_juce_opts juce_recommended_config_flags INTERFACE_COMPILE_OPTIONS)
    if (_juce_opts)
        string(REPLACE "/Zi" "/Z7" _juce_opts_patched "${_juce_opts}")
        set_target_properties(juce_recommended_config_flags PROPERTIES
            INTERFACE_COMPILE_OPTIONS "${_juce_opts_patched}"
        )
    endif()
endif()



# ========================================================
# 2. 创建 GUI 应用程序
# ========================================================
juce_add_gui_app(devpiano
    COMPANY_NAME "0xnayuta/devpiano"      # 请替换为你的组织名
    BUNDLE_IDENTIFIER com.yourcompany.devpiano
    PRODUCT_NAME "DevPiano"
    ICON_BIG "assets/branding/app-icon/icon-256.png"
    ICON_SMALL "assets/branding/app-icon/icon-32.png"
)

# ========================================================
# 3. 设置 C++ 标准与编译选项
# ========================================================
target_compile_features(devpiano PRIVATE cxx_std_20)
set_target_properties(devpiano PROPERTIES
    CXX_STANDARD 20
    CXX_STANDARD_REQUIRED ON
    CXX_EXTENSIONS OFF
)

if (MSVC)
    set_target_properties(devpiano PROPERTIES
        MSVC_DEBUG_INFORMATION_FORMAT "$<$<CONFIG:Debug,RelWithDebInfo>:Embedded>"
    )
endif()

if (CMAKE_CXX_COMPILER_ID MATCHES "Clang")
    include(CheckCXXCompilerFlag)
    check_cxx_compiler_flag("-Wunnecessary-virtual-specifier" COMPILER_SUPPORTS_W_UNNECESSARY_VIRTUAL_SPECIFIER)

    target_compile_options(devpiano PRIVATE
        -Wall
        -Wextra
        # ADR-011 决策 2：PCH 与编译缓存（ccache/sccache）协同——Clang PCH
        # 默认内嵌创建时间戳，ccache 缓存重放的 PCH 文件时间戳与原始不同，
        # 会触发 "file modified since precompiled header was built" 使缓存
        # 失效。-fno-pch-timestamp 关闭时间戳校验（内容哈希仍生效），是
        # ccache 官方手册对 Clang PCH 场景的推荐配置（cc1 选项须经 -Xclang）。
        -Xclang
        -fno-pch-timestamp
    )
    if (COMPILER_SUPPORTS_W_UNNECESSARY_VIRTUAL_SPECIFIER)
        # Clang 21+ 的 -Wextra 会对 final 类内 virtual 析构函数报警（-Wunnecessary-virtual-specifier）。
        # JUCE 9 的 VST3 COM 接口实现类（如 AttributeList, Message 等）带有 virtual 析构函数且标记为 final，
        # 属于 JUCE 框架内部无害代码（禁止修改 submodules/JUCE），在此予以精确抑制以保证构建日志干净。
        # 限定于 CXX 语言单元，避免 C 语言源码（及 C 语言 PCH 桩）产生未知告警。
        target_compile_options(devpiano PRIVATE
            $<$<COMPILE_LANGUAGE:CXX>:-Wno-unnecessary-virtual-specifier>
        )
    endif()
endif()

if (MSVC)
    target_compile_options(devpiano PRIVATE
        /utf-8
        /permissive-
        /Zc:__cplusplus
        /W4
        # JUCE 模块 .c 文件使 target 含 C 语言，CMake 为 C 生成 PCH 桩；
        # pch.h 为 STL-only（ADR-011），C 模式下为空翻译单元触发 C4206，无害；
        # JUCE 第三方 C 模块（如 SheenBidi SBBase.c）在 Release 优化下未引用内部静态函数触发 C4505，无害
        $<$<COMPILE_LANGUAGE:C>:/wd4206 /wd4505>
    )
endif()

# ========================================================
# 3.1 JIVE 核心最小依赖闭包（内化自 JIVE，依据 ADR-014）
# ========================================================
set(DEVPIANO_JIVE_CORE_SOURCES
    source/UI/jive/core/values/jive_AttributedStringVariantConverters.cpp
    source/UI/jive/core/style/jive_BackgroundCanvas.cpp
    source/UI/jive/core/layout/jive_BlockContainer.cpp
    source/UI/jive/core/layout/jive_BlockItem.cpp
    source/UI/jive/core/geometry/jive_BoxModel.cpp
    source/UI/jive/core/layout/jive_Button.cpp
    source/UI/jive/core/style/jive_Canvas.cpp
    source/UI/jive/core/style/jive_Colours.cpp
    source/UI/jive/core/layout/jive_ComboBox.cpp
    source/UI/jive/core/layout/jive_CommonGuiItem.cpp
    source/UI/jive/core/layout/jive_ComponentFactory.cpp
    source/UI/jive/core/style/jive_ComponentInteractionState.cpp
    source/UI/jive/core/layout/jive_ContainerItem.cpp
    source/UI/jive/core/layout/jive_ContainerItemChild.cpp
    source/UI/jive/core/layout/jive_Display.cpp
    source/UI/jive/core/values/jive_Easing.cpp
    source/UI/jive/core/style/jive_Fill.cpp
    source/UI/jive/core/layout/jive_FlexContainer.cpp
    source/UI/jive/core/layout/jive_FlexItem.cpp
    source/UI/jive/core/values/jive_FlexVariantConverters.cpp
    source/UI/jive/core/style/jive_FontUtilities.cpp
    source/UI/jive/core/layout/jive_GridContainer.cpp
    source/UI/jive/core/layout/jive_GridItem.cpp
    source/UI/jive/core/values/jive_GridVariantConverters.cpp
    source/UI/jive/core/style/jive_Gradient.cpp
    source/UI/jive/core/layout/jive_GuiItem.cpp
    source/UI/jive/core/layout/jive_GuiItemDecorator.cpp
    source/UI/jive/core/layout/jive_IgnoredComponent.cpp
    source/UI/jive/core/layout/jive_Interpreter.cpp
    source/UI/jive/core/geometry/jive_Length.cpp
    source/UI/jive/core/layout/jive_NormalisedProgressBar.cpp
    source/UI/jive/core/values/jive_Object.cpp
    source/UI/jive/core/geometry/jive_Orientation.cpp
    source/UI/jive/core/layout/jive_Overflow.cpp
    source/UI/jive/core/layout/jive_ProgressBar.cpp
    source/UI/jive/core/layout/jive_Slider.cpp
    source/UI/jive/core/style/jive_StyleSheet.cpp
    source/UI/jive/core/layout/jive_Text.cpp
    source/UI/jive/core/layout/jive_TextComponent.cpp
    source/UI/jive/core/values/jive_Timer.cpp
    source/UI/jive/core/values/jive_Transition.cpp
    source/UI/jive/core/values/jive_Transitions.cpp
)

# ========================================================
# 3.2 严格告警只作用于本项目源码（source/）
# ========================================================
# 本项目持有的源码必须零警告；JUCE 子模块内置的第三方 C 实现（libFLAC、
# plutovg、SheenBidi 等）不满足 /w44242、-Wconversion 一类转换告警，且子模块
# 禁止修改，因此不能用 target_compile_options 施加到整个 target。这里按源文件
# 粒度收敛：只有 source/ 下的编译单元获得 -Werror 与 MSVC 的额外告警号。
option(DEVPIANO_STRICT_WARNINGS "Treat project-source warnings as errors" ON)

function(devpiano_apply_strict_warnings target)
    get_target_property(_dsw_sources ${target} SOURCES)
    if(NOT _dsw_sources)
        return()
    endif()
    set(_dsw_project_sources "")
    foreach(_dsw_src IN LISTS _dsw_sources)
        get_filename_component(_dsw_abs "${_dsw_src}" ABSOLUTE)
        if(_dsw_abs MATCHES "^${CMAKE_CURRENT_SOURCE_DIR}/source/")
            list(APPEND _dsw_project_sources "${_dsw_src}")
        endif()
    endforeach()
    if(NOT _dsw_project_sources)
        return()
    endif()
    if(CMAKE_CXX_COMPILER_ID MATCHES "Clang")
        # 警告即错误（对应 MSVC 的 /WX）。编译命令本身携带该标志，ccache
        # 命中重放同样受约束，CI 的 0 warning 目标由编译器强制保证。
        if(DEVPIANO_STRICT_WARNINGS)
            set_source_files_properties(${_dsw_project_sources} PROPERTIES
                COMPILE_OPTIONS "-Werror")
        endif()
    elseif(MSVC)
        # C4365 signed/unsigned mismatch 与 C4388 比较、C4242/C4245 可能丢数据
        # 的转换在 /W4 下默认关闭，必须显式提升到 4 级才能与 Clang 侧的
        # -Wsign-conversion / -Wsign-compare / -Wconversion 对齐。
        #
        # /external:anglebrackets /external:W0 把 <...> 形式引入的第三方头
        # （JuceHeader.h、juce_* 模块头、标准库）整体视为外部头并关闭其告警：
        # 本项目禁止修改 submodules/JUCE，而这些头在 C4365 级别下并不干净。
        # 项目自有头一律以 "..." 形式引入，因此仍然接受完整严格检查。
        # 额外告警号始终开启（它们只增加可见性）；/WX 由开关控制，
        # 便于一次性收集全部告警而不是逐个编译失败。
        set(_dsw_msvc_flags "/external:anglebrackets;/external:W0;/w44365;/w44242;/w44245;/w44388")
        if(DEVPIANO_STRICT_WARNINGS)
            string(APPEND _dsw_msvc_flags ";/WX")
        endif()
        set_source_files_properties(${_dsw_project_sources} PROPERTIES
            COMPILE_OPTIONS "${_dsw_msvc_flags}")
    endif()
endfunction()

# ========================================================
# 4. 添加源代码
# ========================================================
target_sources(devpiano PRIVATE
    source/Main.cpp
    source/MainComponent.cpp
    source/MainComponent.h
    source/MainComponentJiveAccessors.cpp
    source/Audio/AudioEngine.cpp
    source/Audio/BuiltinSynthesiser.cpp
    source/Audio/BuiltinSynthesiser.h
    source/Audio/AudioEngine.h
    source/Audio/AcousticSnapshot.h
    source/Audio/RealtimeExchange.h
    source/Audio/PlaybackIdentityTracker.h
    source/Audio/OrderedMidi.h
    source/Audio/PedalMerge.h
    source/Audio/SineSynthVoice.h
    source/Audio/PianoDspMath.h
    source/Audio/PianoLidAcoustics.h
    source/Audio/PianoMainString.h
    source/Audio/PianoMechanicalTransients.h
    source/Audio/PianoNoteSetup.h
    source/Audio/PianoPedalAcoustics.h
    source/Audio/PianoSineLookupTable.h
    source/Audio/PianoSourceLevels.h
    source/Audio/PianoSynthVoice.h
    source/Audio/PianoRegisterVoicing.h
    source/Audio/PianoTuning.h
    source/Audio/PianoVoiceResonance.h
    source/Audio/PianoWholeBodyBus.h
    source/Audio/PianoSpatialDiffusion.h
    source/Audio/PianoStyle.h
    source/Audio/PianoAcousticParameterDescriptors.h
    source/Audio/InstrumentLayers.h
    source/Audio/BoundedDelayLine.h
    source/Audio/InstrumentNoteState.h
    source/Audio/TemperamentEngine.h
    source/Audio/PerspectiveProcessor.h
    source/Audio/RoomReverbEngine.h
    source/Audio/AudioDeviceDiagnostics.h
    source/Audio/AudioDeviceDiagnostics.cpp
    source/Audio/SyncPedalProcessor.h
    source/Audio/InstrumentEndpoint.h
    source/Audio/MetronomeProcessor.h
    source/Input/KeyboardMidiMapper.cpp
    source/Input/KeyboardMidiMapper.h
    source/Input/Win32NativeInputBridge.h
    source/Input/TypingCadenceEstimator.h
    source/Core/KeyMapTypes.h
    source/Core/MidiTypes.h
    source/Core/AppState.h
    source/Core/MusicTheory.h
    source/Core/QwertyModel.h
    source/Core/MetronomeModel.h
    source/Midi/MidiChannelMapper.cpp
    source/Midi/MidiChannelMapper.h
    source/Midi/ChannelMatrix.h
    source/Plugin/PluginHost.cpp
    source/Plugin/PluginHost.h
    source/Plugin/PluginFlowSupport.cpp
    source/Plugin/PluginFlowSupport.h
    source/Plugin/PluginOperationController.cpp
    source/Plugin/PluginOperationController.h
    source/Export/ExportFlowSupport.cpp
    source/Export/ExportFlowSupport.h
    source/Export/WavExportTask.cpp
    source/Export/WavExportTask.h
    source/Export/WavExportOptions.h
    source/Recording/RecordingEngine.cpp
    source/Recording/RecordingEngine.h
    source/Recording/RecordedPreset.h
    source/Recording/AbLoopEngine.h
    source/Recording/RecordingFlowSupport.cpp
    source/Recording/RecordingFlowSupport.h
    source/Recording/RecordingSessionController.cpp
    source/Recording/RecordingSessionController.h
    source/Recording/MidiFileExporter.cpp
    source/Recording/MidiFileExporter.h
    source/Recording/MidiFileImporter.cpp
    source/Recording/MidiFileImporter.h
    source/Recording/MidiTrackMergeEngine.cpp
    source/Recording/MidiTrackMergeEngine.h
    source/Recording/MidiTextDecoder.cpp
    source/Recording/MidiTextDecoder.h
    source/Recording/PerformanceFile.cpp
    source/Recording/PerformanceFile.h
    source/Recording/RenderPipeline.cpp
    source/Recording/RenderPipeline.h
    source/Recording/WavFileExporter.cpp
    source/Recording/WavFileExporter.h
    source/Recording/PluginOfflineRenderer.cpp
    source/Recording/PluginOfflineRenderer.h
    source/UI/PluginEditorWindow.cpp
    source/UI/PluginEditorWindow.h
    source/UI/PluginPanelStateBuilder.cpp
    source/UI/PluginPanelStateBuilder.h
    source/UI/PluginPanelLayout.h
    source/UI/DevPianoLookAndFeel.cpp
    source/UI/DevPianoLookAndFeel.h
    source/Settings/SettingsModel.h
    source/Settings/PianoAcousticParameterMapping.h
    source/Settings/AppStateBuilder.cpp
    source/Settings/AppStateBuilder.h
    source/UI/CustomKeyboard.cpp
    source/UI/CustomKeyboard.h
    source/UI/QwertyComponent.cpp
    source/UI/QwertyComponent.h
    source/UI/ComboSelection.h
    source/UI/native/AdsrCurveComponent.cpp
    source/UI/native/AdsrCurveComponent.h
    source/UI/native/TimelineBar.cpp
    source/UI/native/TimelineBar.h
    source/UI/native/StatusBarMidiDot.h
    source/UI/native/KeyboardViewport.h
    source/UI/KeyboardTypes.h
    source/UI/PluginTypes.h
    source/UI/RecordingTypes.h
    source/Settings/SettingsStore.cpp
    source/UI/KeyBindingEditDialog.cpp
    source/UI/KeyBindingEditDialog.h
    source/UI/ColourSwatchButton.cpp
    source/UI/ColourSwatchButton.h
    source/UI/ViewHost.cpp
    source/UI/ViewHost.h
    source/UI/WindowIconUtils.h
    source/UI/jive/JiveBuilderHelpers.h
    source/UI/jive/JiveModalDialog.cpp
    source/UI/jive/JiveModalDialog.h
    source/Settings/SettingsStore.h
    source/Settings/SettingsSerialization.cpp
    source/Settings/SettingsSerialization.h
    source/Settings/SettingsComponent.cpp
    source/Settings/SettingsComponent.h
    source/Settings/jive/SettingsLayoutModel.cpp
    source/Settings/jive/SettingsLayoutModel.h
    source/Settings/SettingsWindowManager.cpp
    source/Settings/SettingsWindowManager.h
    source/Layout/PerformancePreset.cpp
    source/Layout/PerformancePreset.h
    source/Layout/PresetFlowSupport.cpp
    source/Layout/PresetFlowSupport.h
    source/Diagnostics/Log.h
    source/Diagnostics/DevPianoLogger.h
    source/Diagnostics/DevPianoLogger.cpp
    source/Diagnostics/MidiTrace.h
    source/Diagnostics/MidiTrace.cpp
    source/Locale/LocaleManager.h
    source/UI/jive/DesignTokens.cpp
    source/UI/jive/DesignTokens.h
    source/UI/jive/StyleCatalog.cpp
    source/UI/jive/StyleCatalog.h
    source/UI/jive/LayoutModel.cpp
    source/UI/jive/LayoutModel.h
    source/UI/jive/JiveModalDialog.cpp
    source/UI/jive/JiveModalDialog.h
    source/UI/jive/JiveUtils.h
    source/UI/jive/StyleBootstrap.h
    source/UI/jive/JiveComponentRegistry.h
    ${DEVPIANO_JIVE_CORE_SOURCES}
)
devpiano_apply_strict_warnings(devpiano)

# ========================================================
# 4.1 静态资产二进制打包（JIVE 样式表、设计 Token 与语言包）
# ========================================================
juce_add_binary_data(devpiano_binary_data
    SOURCES
        source/UI/jive/design_tokens.json
        source/UI/jive/style_sheets.json
        source/Locale/zh_CN.loc
        assets/branding/app-icon/icon-256.png
)

# 包含 source 目录作为头文件查找路径，这样代码里可以通过 #include "xxx.h" 直接引用
target_include_directories(devpiano PRIVATE source source/UI/jive/core)

juce_generate_juce_header(devpiano)

# ========================================================
# 5. 链接 JUCE 模块
# ========================================================
target_link_libraries(devpiano PRIVATE
    devpiano_binary_data
    juce::juce_audio_devices      # 处理 ASIO/WASAPI 音频设备
    juce::juce_audio_formats      # 处理音频文件
    juce::juce_audio_processors   # 核心：处理 VST/VST3 插件和 MIDI 缓冲
    juce::juce_audio_utils        # 提供 AudioDeviceManager 等实用工具
    juce::juce_core               # 核心类型、线程、文件操作
    juce::juce_data_structures    # ValueTree（用于按键映射的配置存储）
    juce::juce_events             # 事件循环与消息队列
    juce::juce_graphics           # 2D 绘图
    juce::juce_gui_basics         # 基础组件、窗口
    juce::juce_gui_extra          # 额外 UI 组件
    juce::juce_recommended_config_flags
    juce::juce_recommended_lto_flags
    juce::juce_recommended_warning_flags
)
if(WIN32)
    target_link_libraries(devpiano PRIVATE comctl32)
endif()


# ========================================================
# 6. 配置预编译宏（开启插件宿主支持）
# ========================================================
target_compile_definitions(devpiano PRIVATE

    # 禁用一些不需要的沉重组件以加快编译
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    # JUCE 9.0.2/9.0.3 默认启用 MP3/Opus/WebP；本项目仅导出 WAV，
    # 无音频文件导入与 WebP 资源，关闭以控制编译时间与二进制体积
    JUCE_USE_MP3AUDIOFORMAT=0
    JUCE_USE_OPUS=0
    JUCE_USE_WEBP=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    NOMINMAX=1
    WIN32_LEAN_AND_MEAN=1

    # Devpiano 声明式 UI 宏（兼顾 JIVE 宏双向兼容）
    DEVPIANO_UI_WITH_STYLES=1
    DEVPIANO_UI_ENABLE_GRID=1
    JIVE_GUI_ITEMS_HAVE_STYLE_SHEETS=1
    JIVE_ENABLE_GRID=1
    JUCE_PLUGINHOST_VST3=1
    # 如果你也想加载古老的 VST2 插件，可以解开下方的注释
    # 但前提是你必须持有 Steinberg 的旧版 VST2 SDK 并在 CMake 中配置路径
    # JUCE_PLUGINHOST_VST=1
)

# 预编译头 (PCH) 优化：大幅减少重复解析大型标准库高频头文件的 CPU 开销
target_precompile_headers(devpiano PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/source/pch.h")

if (MSVC)
    set_property(DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR} PROPERTY VS_STARTUP_PROJECT devpiano)
endif()

# ========================================================
# 7. 单元测试
# ========================================================
option(BUILD_TESTS "Build unit tests" OFF)

if (BUILD_TESTS)
    juce_add_console_app(devpiano_tests
        PRODUCT_NAME "DevPiano Tests"
    )

    target_compile_features(devpiano_tests PRIVATE cxx_std_20)
    set_target_properties(devpiano_tests PROPERTIES
        CXX_STANDARD 20
        CXX_STANDARD_REQUIRED ON
        CXX_EXTENSIONS OFF
    )
    if (CMAKE_CXX_COMPILER_ID MATCHES "Clang")
        target_compile_options(devpiano_tests PRIVATE
            -Wall
            -Wextra
            # ADR-011 决策 2：与 devpiano 相同的 PCH/ccache 时间戳协同
            -Xclang
            -fno-pch-timestamp
        )
        if (COMPILER_SUPPORTS_W_UNNECESSARY_VIRTUAL_SPECIFIER)
            target_compile_options(devpiano_tests PRIVATE
                $<$<COMPILE_LANGUAGE:CXX>:-Wno-unnecessary-virtual-specifier>
            )
        endif()
    endif()
    if (MSVC)
        target_compile_options(devpiano_tests PRIVATE
            /utf-8
            /permissive-
            /Zc:__cplusplus
            /W4
            # JUCE 模块 .c 文件使 target 含 C 语言，CMake 为 C 生成 PCH 桩；
            # pch.h 为 STL-only（ADR-011），C 模式下为空翻译单元触发 C4206，无害；
            # JUCE 第三方 C 模块（如 SheenBidi SBBase.c）在 Release 优化下未引用内部静态函数触发 C4505，无害
            $<$<COMPILE_LANGUAGE:C>:/wd4206 /wd4505>
        )
    endif()
    # 生产代码（被测模块）：只包含无 GUI/设备依赖的纯逻辑层
    target_sources(devpiano_tests PRIVATE
        source/Core/KeyMapTypes.h
        source/Core/MidiTypes.h
        source/Core/AppState.h
        source/Core/MusicTheory.h
        source/Core/QwertyModel.h
        source/Core/MetronomeModel.h
        source/Input/KeyboardMidiMapper.cpp
        source/Input/KeyboardMidiMapper.h
        source/Input/Win32NativeInputBridge.h
        source/Input/TypingCadenceEstimator.h
        source/Diagnostics/Log.h
        source/Diagnostics/DevPianoLogger.h
        source/Diagnostics/DevPianoLogger.cpp
        source/Diagnostics/MidiTrace.cpp
        source/Diagnostics/MidiTrace.h
        source/Recording/MidiFileImporter.cpp
        source/Recording/MidiFileImporter.h
        source/Recording/MidiFileExporter.cpp
        source/Recording/MidiFileExporter.h
        source/Recording/MidiTrackMergeEngine.cpp
        source/Recording/MidiTrackMergeEngine.h
        source/Recording/MidiTextDecoder.cpp
        source/Recording/MidiTextDecoder.h
        source/Recording/WavFileExporter.cpp
        source/Recording/WavFileExporter.h
        source/Recording/PluginOfflineRenderer.cpp
        source/Recording/PluginOfflineRenderer.h
        source/Recording/PerformanceFile.cpp
        source/Recording/PerformanceFile.h
        source/Recording/RenderPipeline.cpp
        source/Recording/RenderPipeline.h
        source/Recording/RecordingEngine.cpp
        source/Recording/RecordingEngine.h
        source/Recording/RecordedPreset.h
        source/Recording/AbLoopEngine.h
        source/Recording/RecordingFlowSupport.cpp
        source/Recording/RecordingFlowSupport.h
        source/Recording/RecordingSessionController.cpp
        source/Recording/RecordingSessionController.h

        source/Export/ExportFlowSupport.cpp
        source/Export/ExportFlowSupport.h
        source/Export/WavExportOptions.h
        source/Export/WavExportTask.cpp
        source/Export/WavExportTask.h

        source/Midi/MidiChannelMapper.cpp
        source/Midi/MidiChannelMapper.h
        source/Audio/AudioEngine.cpp
        source/Audio/BuiltinSynthesiser.cpp
        source/Audio/BuiltinSynthesiser.h
        source/Audio/AudioEngine.h
        source/Audio/AcousticSnapshot.h
        source/Audio/RealtimeExchange.h
        source/Audio/PlaybackIdentityTracker.h
        source/Audio/OrderedMidi.h
        source/Audio/PedalMerge.h
        source/Audio/SineSynthVoice.h
        source/Audio/PianoDspMath.h
        source/Audio/PianoLidAcoustics.h
        source/Audio/PianoMainString.h
        source/Audio/PianoMechanicalTransients.h
        source/Audio/PianoNoteSetup.h
        source/Audio/PianoPedalAcoustics.h
        source/Audio/PianoSineLookupTable.h
        source/Audio/PianoSourceLevels.h
        source/Audio/PianoSynthVoice.h
        source/Audio/PianoRegisterVoicing.h
        source/Audio/PianoTuning.h
        source/Audio/PianoVoiceResonance.h
        source/Audio/PianoWholeBodyBus.h
        source/Audio/PianoSpatialDiffusion.h
        source/Audio/PianoStyle.h
        source/Audio/PianoAcousticParameterDescriptors.h
        source/Audio/InstrumentLayers.h
        source/Audio/BoundedDelayLine.h
        source/Audio/InstrumentNoteState.h
        source/Audio/AudioDeviceDiagnostics.cpp
        source/Audio/AudioDeviceDiagnostics.h
        source/Plugin/PluginHost.cpp
        source/Audio/SyncPedalProcessor.h
        source/Audio/InstrumentEndpoint.h
        source/Audio/MetronomeProcessor.h
        source/Plugin/PluginHost.h
        source/Plugin/PluginFlowSupport.cpp
        source/Plugin/PluginFlowSupport.h
        source/Layout/PerformancePreset.cpp
        source/Layout/PerformancePreset.h
        source/Settings/SettingsStore.cpp
        source/Settings/SettingsStore.h
        source/Settings/SettingsSerialization.cpp
        source/Settings/SettingsSerialization.h
        source/Settings/SettingsModel.h
        source/Settings/PianoAcousticParameterMapping.h
        source/UI/KeyboardTypes.h
        source/UI/RecordingTypes.h
        source/UI/PluginPanelStateBuilder.cpp
        source/UI/PluginPanelStateBuilder.h
        source/UI/PluginPanelLayout.h
        source/UI/PluginTypes.h
        source/UI/CustomKeyboard.cpp
        source/UI/CustomKeyboard.h
        source/UI/QwertyComponent.cpp
        source/UI/QwertyComponent.h
        source/UI/native/AdsrCurveComponent.cpp
        source/UI/native/AdsrCurveComponent.h
        source/UI/native/TimelineBar.cpp
        source/UI/native/TimelineBar.h
        source/UI/jive/StyleCatalog.cpp
        source/UI/jive/StyleCatalog.h
        source/UI/jive/LayoutModel.cpp
        source/UI/jive/LayoutModel.h
        source/UI/jive/JiveBuilderHelpers.h
        source/UI/jive/JiveModalDialog.cpp
        source/UI/jive/JiveModalDialog.h
        source/UI/ViewHost.cpp
        source/UI/ViewHost.h
        source/UI/jive/JiveUtils.h
        source/UI/jive/DesignTokens.cpp
        source/UI/jive/DesignTokens.h
        source/UI/DevPianoLookAndFeel.cpp
        source/UI/DevPianoLookAndFeel.h
        source/UI/KeyBindingEditDialog.cpp
        source/UI/KeyBindingEditDialog.h
        source/UI/ColourSwatchButton.cpp
        source/UI/ColourSwatchButton.h
        source/Settings/SettingsComponent.cpp
        source/Settings/SettingsComponent.h
        source/Settings/jive/SettingsLayoutModel.cpp
        source/Settings/jive/SettingsLayoutModel.h


        # 测试代码
        source/tests/TestRunner.cpp
        source/tests/TestRunnerOptions.h
        source/tests/TestRunnerOptionsTest.cpp
        source/tests/AcousticProbe.cpp
        source/tests/AcousticProbe.h
        source/tests/TestHelpers.h
        source/tests/KeyMapTypesTest.cpp
        source/tests/MidiFileImporterTest.cpp
        source/tests/MidiTextDecoderTest.cpp
        source/tests/RecordingEngineTest.cpp
        source/tests/KeyboardMidiMapperTest.cpp
        source/tests/AudioEngineTest.cpp
        source/tests/AudioEngineTestSupport.h
        source/tests/AudioEngineFinalIdentityTest.cpp
        source/tests/AudioEngineDiagnosticsAndPolyphonyTest.cpp
        source/tests/PerformanceFileTest.cpp
        source/tests/RenderPipelineTest.cpp
        source/tests/ExportTailEndTest.cpp
        source/tests/ExportTailDurationTest.cpp
        source/tests/StyleCatalogTest.cpp
        source/tests/StyleTestSupport.h
        source/tests/JiveBehaviorTest.cpp
        source/tests/PathEditorReproTest.cpp
        source/tests/RecordingSessionControllerTest.cpp
        source/tests/MidiChannelMapperTest.cpp
        source/tests/PerformancePresetTest.cpp
        source/tests/SettingsStoreTest.cpp
        source/tests/PianoAcousticParameterDescriptorTest.cpp
        source/tests/ExportFlowTest.cpp
        source/tests/PluginHostXmlTest.cpp
        source/tests/KeyboardHitMappingTest.cpp
        source/tests/PianoSynthVoiceTest.cpp
        source/tests/PianoSynthVoiceTestSupport.h
        source/tests/PianoSynthVoiceAcousticsTest.cpp
        source/tests/PianoTuningAndDuplexTest.cpp
        source/tests/SineSynthVoiceTest.cpp
        source/tests/AppStateAndSerializationTest.cpp
        source/tests/PluginOfflineRendererTest.cpp
        source/tests/PluginOperationControllerTest.cpp
        source/tests/JiveModalDialogTest.cpp
        source/tests/SettingsLayoutModelTest.cpp
        source/tests/ViewHostTest.cpp
        source/tests/LayoutGoldenTest.cpp
        source/tests/JiveCoreValuesTest.cpp
        source/tests/LidAcousticsInteractionTest.cpp
        source/tests/PianoWholeBodyBusTest.cpp
        source/tests/PianoSpatialDiffusionTest.cpp
        source/tests/UnaCordaAcousticsTest.cpp
        source/tests/TouchVelocityCurveTest.cpp
        source/tests/AcousticSettingsPersistenceTest.cpp
        source/tests/TemperamentEngineTest.cpp
        source/tests/PianoSynthVoiceTemperamentTest.cpp
        source/tests/TemperamentSettingsPersistenceTest.cpp
        source/tests/PerspectiveProcessorTest.cpp
        source/tests/RoomReverbEngineTest.cpp
        source/tests/SpatialAcousticsTest.cpp
        source/tests/PedalAcousticsTest.cpp
        source/tests/DamperReleaseTest.cpp
        source/tests/FeltAgeingTest.cpp
        source/tests/MechanicalAcousticsTest.cpp
        source/tests/DiagnosticsTest.cpp
        source/tests/QwertyViewModelTest.cpp
        source/tests/SyncPedalTest.cpp
        source/tests/PerformanceModifierTest.cpp
        source/tests/PluginScanPersistenceTest.cpp
        source/tests/InstrumentEndpointTest.cpp
        source/tests/MetronomeTest.cpp
        source/tests/CadenceVelocityTest.cpp
        source/tests/ChordRecognitionTest.cpp
        ${DEVPIANO_JIVE_CORE_SOURCES}
    )
    devpiano_apply_strict_warnings(devpiano_tests)

    target_link_libraries(devpiano_tests PRIVATE
        devpiano_binary_data
        juce::juce_core
        juce::juce_events
        juce::juce_gui_basics
        juce::juce_gui_extra
        juce::juce_audio_basics
        juce::juce_audio_formats
        juce::juce_audio_devices
        juce::juce_audio_processors
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags
    )
    if(WIN32)
        target_link_libraries(devpiano_tests PRIVATE comctl32)
    endif()

    target_include_directories(devpiano_tests PRIVATE source source/UI/jive/core)
    juce_generate_juce_header(devpiano_tests)
    target_compile_definitions(devpiano_tests PRIVATE
        JUCE_MODAL_LOOPS_PERMITTED=1
        JUCE_PLUGINHOST_VST3=1
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_USE_MP3AUDIOFORMAT=0
        JUCE_USE_OPUS=0
        JUCE_USE_WEBP=0
        NOMINMAX=1
        WIN32_LEAN_AND_MEAN=1
        JUCE_UNIT_TESTS=1
        DEVPIANO_UI_WITH_STYLES=1
        DEVPIANO_UI_ENABLE_GRID=1
        JIVE_GUI_ITEMS_HAVE_STYLE_SHEETS=1
        JIVE_ENABLE_GRID=1
    )
    if (MSVC)
        set_target_properties(devpiano_tests PROPERTIES
            MSVC_DEBUG_INFORMATION_FORMAT "$<$<CONFIG:Debug,RelWithDebInfo>:Embedded>"
        )
    endif()
    target_precompile_headers(devpiano_tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/source/pch.h")

    enable_testing()

    add_test(NAME devpiano_tests
             COMMAND devpiano_tests
             WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
endif()

# clang-tidy target (requires compile_commands.json)
find_program(CLANG_TIDY_EXE NAMES clang-tidy clang-tidy-21 clang-tidy-20 clang-tidy-19)
if(CLANG_TIDY_EXE)
    # GLOB 仅作 configure 变更触发源（CONFIGURE_DEPENDS：新增源文件自动重新 configure）
    file(GLOB_RECURSE ALL_SOURCE_FILES CONFIGURE_DEPENDS
        "${CMAKE_SOURCE_DIR}/source/*.cpp"
        "${CMAKE_SOURCE_DIR}/source/*.h"
    )
    # 去重：只分析 compile_commands.json 中实际编译的 source/ 源文件。
    # 同一文件因 devpiano/devpiano_tests 双目标产生多条记录时只保留一次；
    # 被 #include 的孤儿 .cpp（无独立编译记录）不重复分析。
    set(TIDY_FILES)
    if(EXISTS "${CMAKE_BINARY_DIR}/compile_commands.json")
        file(STRINGS "${CMAKE_BINARY_DIR}/compile_commands.json" _CC_LINES REGEX "\"file\"[ \t]*:")
        foreach(_CC_LINE IN LISTS _CC_LINES)
            if(_CC_LINE MATCHES "\"file\"[ \t]*:[ \t]*\"([^\"]+)\"")
                set(_CC_FILE "${CMAKE_MATCH_1}")
                if(_CC_FILE MATCHES "${CMAKE_SOURCE_DIR}/source/")
                    list(APPEND TIDY_FILES "${_CC_FILE}")
                endif()
            endif()
        endforeach()
        list(REMOVE_DUPLICATES TIDY_FILES)
    endif()
    if(NOT TIDY_FILES)
        # compile_commands 缺失时降级为 GLOB 全量
        set(TIDY_FILES ${ALL_SOURCE_FILES})
    endif()
    add_custom_target(clang-tidy
        COMMAND ${CLANG_TIDY_EXE}
            -p "${CMAKE_BINARY_DIR}"
            --quiet
            ${TIDY_FILES}
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
        COMMENT "Running clang-tidy on source/ (${TIDY_FILES} files)"
        VERBATIM
    )
    message(STATUS "clang-tidy target: enabled (${CLANG_TIDY_EXE})")
else()
    message(STATUS "clang-tidy target: skipped (clang-tidy not found)")
endif()

# ========================================================
# 9. Linux 桌面与图标安装规则
# ========================================================
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    include(GNUInstallDirs)
    install(TARGETS devpiano
        RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
    )
    install(FILES assets/branding/linux/devpiano.desktop
        DESTINATION ${CMAKE_INSTALL_DATADIR}/applications
    )
    install(FILES assets/branding/app-icon/icon-256.png
        DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/256x256/apps
        RENAME devpiano.png
    )
    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/assets/branding/app-icon/app-icon.svg")
        install(FILES assets/branding/app-icon/app-icon.svg
            DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps
            RENAME devpiano.svg
        )
    endif()
endif()
