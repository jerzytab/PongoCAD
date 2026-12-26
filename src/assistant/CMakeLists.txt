add_library(pongocad_assistant STATIC
    include/pongocad/assistant/AnswerReader.hpp
    include/pongocad/assistant/ChatHistory.hpp
    include/pongocad/assistant/ChatProvider.hpp
    include/pongocad/assistant/ClaudeClient.hpp
    include/pongocad/assistant/ClaudeStream.hpp
    include/pongocad/assistant/Conversation.hpp
    include/pongocad/assistant/GeminiClient.hpp
    include/pongocad/assistant/KeyStore.hpp
    include/pongocad/assistant/OllamaClient.hpp
    include/pongocad/assistant/OpenAiClient.hpp
    include/pongocad/assistant/Usage.hpp
    include/pongocad/assistant/WebProvider.hpp
    src/AnswerReader.cpp
    src/Calls.hpp
    src/ChatHistory.cpp
    src/ClaudeClient.cpp
    src/ClaudeStream.cpp
    src/Conversation.cpp
    src/Efforts.hpp
    src/Faults.cpp
    src/Faults.hpp
    src/GeminiClient.cpp
    src/KeyStore.cpp
    src/OllamaClient.cpp
    src/OpenAiClient.cpp
    src/Said.hpp
    src/Usage.cpp
    src/WebProvider.cpp
)
add_library(PongoCAD::assistant ALIAS pongocad_assistant)

set_target_properties(pongocad_assistant PROPERTIES
    AUTOMOC ON
)

target_include_directories(pongocad_assistant
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
)

target_link_libraries(pongocad_assistant
    PUBLIC
        Qt6::Core
    PRIVATE
        PongoCAD::core_text
        Qt6::Network
        pongocad_warnings
        pongocad_sanitizers
)

if(WIN32)
    target_link_libraries(pongocad_assistant PRIVATE advapi32)
endif()
