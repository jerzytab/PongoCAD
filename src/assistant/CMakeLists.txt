add_library(microcad_assistant STATIC
    include/microcad/assistant/AnswerReader.hpp
    include/microcad/assistant/ChatHistory.hpp
    include/microcad/assistant/ChatProvider.hpp
    include/microcad/assistant/ClaudeClient.hpp
    include/microcad/assistant/ClaudeStream.hpp
    include/microcad/assistant/Conversation.hpp
    include/microcad/assistant/GeminiClient.hpp
    include/microcad/assistant/KeyStore.hpp
    include/microcad/assistant/OllamaClient.hpp
    include/microcad/assistant/OpenAiClient.hpp
    include/microcad/assistant/Usage.hpp
    include/microcad/assistant/WebProvider.hpp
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
