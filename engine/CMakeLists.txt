# The Divided Wrong engine. Plain C++17, no JUCE, no plugin code: the module's logic (Logic.h), the scales (Scales.h), the CC
# sender (CcStream, from Tetrad) and the engine: song position, clock, feedback, notes, CC (Engine); the presets (Presets.h).

add_library(dw_engine STATIC
    src/CcStream.cpp
    src/Engine.cpp
)
target_include_directories(dw_engine PUBLIC include)
target_compile_features(dw_engine PUBLIC cxx_std_17)

if(DW_BUILD_TESTS)
    add_executable(dw_engine_test tests/engine_test.cpp)
    target_link_libraries(dw_engine_test PRIVATE dw_engine)
    add_test(NAME engine COMMAND dw_engine_test)

    # Writes the engine's real MIDI stream to stdout; the mapper test and the Kayak Ummulator link test (Node.js) use it.
    add_executable(dw_ccdump tests/ccdump.cpp)
    target_link_libraries(dw_ccdump PRIVATE dw_engine)

    find_program(NODE_EXE node)
    if(NODE_EXE)
        add_test(NAME mapper
                 COMMAND ${CMAKE_COMMAND} -E env DW_CCDUMP=$<TARGET_FILE:dw_ccdump>
                         ${NODE_EXE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/mapper_test.js
                         ${CMAKE_SOURCE_DIR}/tools/mapper/DividedWrong-Mapper.js
                         ${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/Cyfucked-Mapper.js
                         ${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/Tetrad-Mapper.js)
    endif()
endif()
