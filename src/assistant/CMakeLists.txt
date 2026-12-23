add_library(microcad_assistant STATIC
    include/microcad/assistant/ChatHistory.hpp
    include/microcad/assistant/ChatProvider.hpp
    include/microcad/assistant/ClaudeClient.hpp
    include/microcad/assistant/ClaudeStream.hpp
    include/microcad/assistant/Conversation.hpp
    include/microcad/assistant/KeyStore.hpp
    src/ChatHistory.cpp
    src/ClaudeClient.cpp
    src/ClaudeStream.cpp
    src/Conversation.cpp
    src/KeyStore.cpp
    src/Said.hpp
)
add_library(MicroCAD::assistant ALIAS microcad_assistant)

set_target_properties(microcad_assistant PROPERTIES
    AUTOMOC ON
)

target_include_directories(microcad_assistant
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
)

target_link_libraries(microcad_assistant
    PUBLIC
        Qt6::Core
    PRIVATE
        MicroCAD::core_text
        Qt6::Network
        microcad_warnings
        microcad_sanitizers
)

if(WIN32)
    target_link_libraries(microcad_assistant PRIVATE advapi32)
endif()
