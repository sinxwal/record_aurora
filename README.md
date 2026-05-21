# record AuroraOS

AuroraOS specific implementation for record package called by record_platform_interface.

# This plugin for flutter_aurora >= 3.35.7
* supported codecs wav, pcm, opus

## Add to ./aurora/CMakeLists.txt
```c++

set(VO_AACENC_RUNTIME_LIBRARY "${pkgcfg_lib_VO_AACENC_vo-aacenc}")
if(VO_AACENC_RUNTIME_LIBRARY AND EXISTS "${VO_AACENC_RUNTIME_LIBRARY}")
    get_filename_component(VO_AACENC_RUNTIME_LIBRARY_REAL "${VO_AACENC_RUNTIME_LIBRARY}" REALPATH)
    get_filename_component(VO_AACENC_RUNTIME_LIBRARY_REAL_NAME "${VO_AACENC_RUNTIME_LIBRARY_REAL}" NAME)

    add_custom_command(
        TARGET ${BINARY_NAME}
        POST_BUILD
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different
                "${VO_AACENC_RUNTIME_LIBRARY_REAL}"
                "${PROJECT_BINARY_DIR}/bundle/lib/${VO_AACENC_RUNTIME_LIBRARY_REAL_NAME}"
        COMMAND "${CMAKE_COMMAND}" -E create_symlink
                "${VO_AACENC_RUNTIME_LIBRARY_REAL_NAME}"
                "${PROJECT_BINARY_DIR}/bundle/lib/libvo-aacenc.so.0"
        VERBATIM
    )
endif()

```

## Add to ./aurora/desktop/<app_name>.desktop `Permissions=Microphone`
```
[Desktop Entry]
Type=Application
Name=record_example
Comment=A new Flutter project.
Icon=com.llfbandit.record_example
Exec=/usr/bin/com.llfbandit.record_example
X-Nemo-Application-Type=silica-qt5

[X-Application]
Permissions=Microphone
OrganizationName=com.llfbandit
ApplicationName=record_example
```