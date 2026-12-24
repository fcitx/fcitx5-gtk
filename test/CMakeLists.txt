if (ENABLE_GTK4_IM_MODULE)
    add_executable(test-gtk4-imcontext testgtk4imcontext.cpp)
    set_target_properties(test-gtk4-imcontext PROPERTIES
      COMPILE_FLAGS "-fno-exceptions")
    target_link_libraries(test-gtk4-imcontext PRIVATE im-fcitx5-gtk4-core)

    find_program(WESTON_EXECUTABLE weston)
    if (WESTON_EXECUTABLE)
        add_test(NAME test-gtk4-imcontext
          COMMAND /bin/sh "${CMAKE_CURRENT_SOURCE_DIR}/run-weston.sh"
            "${WESTON_EXECUTABLE}"
            "${CMAKE_CURRENT_BINARY_DIR}"
            $<TARGET_FILE:test-gtk4-imcontext>)
    endif()
endif()
