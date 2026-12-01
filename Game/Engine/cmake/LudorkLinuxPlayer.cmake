set(linux_player_libraries
    Engine GlobalCore GlobalFunctions LudorkRuntime LudorkStandard lua_cjson
    LuaSF LuaSF_lua_shared LuaGlue
    sfml-system sfml-window sfml-graphics sfml-audio sfml-network)
set_target_properties(Main PROPERTIES INSTALL_RPATH "$ORIGIN/Binaries")
set_target_properties(${linux_player_libraries} PROPERTIES INSTALL_RPATH "$ORIGIN")
foreach(library IN LISTS linux_player_libraries)
    # Build-time stub generators also keep copies of these libraries beside their executables.
    list(APPEND installed_library_names "^$<TARGET_SONAME_FILE_NAME:${library}>$")
    list(APPEND built_library_paths "$<TARGET_FILE:${library}>")
endforeach()

install(TARGETS Main ${linux_player_libraries}
    RUNTIME DESTINATION usr/game COMPONENT LudorkLinuxPlayer EXCLUDE_FROM_ALL
    LIBRARY DESTINATION usr/game/Binaries COMPONENT LudorkLinuxPlayer EXCLUDE_FROM_ALL NAMELINK_SKIP)

if(LUDORK_ENABLE_FFMPEG)
    foreach(library IN LISTS LUDORK_FFMPEG_RUNTIME_FILES)
        get_filename_component(name "${library}" NAME)
        install(FILES "$<TARGET_FILE_DIR:Main>/${name}"
            DESTINATION usr/game/Binaries COMPONENT LudorkLinuxPlayer EXCLUDE_FROM_ALL)
    endforeach()
endif()

string(CONFIGURE [=[
    set(built_libraries "@built_library_paths@")
    set(installed_names "@installed_library_names@")
    # The loader, glibc, display driver and device manager belong to the running system.
    file(GET_RUNTIME_DEPENDENCIES
        EXECUTABLES "$<TARGET_FILE:Main>"
        LIBRARIES ${built_libraries}
        RESOLVED_DEPENDENCIES_VAR dependencies
        PRE_EXCLUDE_REGEXES ${installed_names}
            "^ld-linux" "^linux-vdso"
            "^lib(c|dl|m|pthread|resolv|rt|util)[.]so[.]"
            "^lib(GL|GLX|OpenGL|EGL|X11|xcb|udev)[.]so[.]"
            "^lib(avutil|avcodec|avformat|swresample|swscale)[.]so[.]")
    set(manifest "@CMAKE_CURRENT_BINARY_DIR@/linux-player-system-libraries.txt")
    file(WRITE "${manifest}" "")
    foreach(dependency IN LISTS dependencies)
        file(INSTALL DESTINATION "${CMAKE_INSTALL_PREFIX}/usr/game/Binaries"
            TYPE SHARED_LIBRARY FOLLOW_SYMLINK_CHAIN FILES "${dependency}")
        file(APPEND "${manifest}" "${dependency}\n")
    endforeach()
]=] dependency_install @ONLY)
install(CODE "${dependency_install}" COMPONENT LudorkLinuxPlayer EXCLUDE_FROM_ALL)
