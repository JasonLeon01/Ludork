if(NOT WITH_EDITOR_BRIDGE)
    message(FATAL_ERROR
        "LudorkEditorBridge and LudorkLiveDebug are disabled in ${CONFIGURATION}. "
        "Use Debug or configure an editable Standalone build with -DLUDORK_BUILD_STANDALONE=ON.")
endif()
