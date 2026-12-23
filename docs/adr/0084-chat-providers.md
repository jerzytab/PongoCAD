# ADR 0084: Providers of the AI chat

- Status: accepted
- Date: 2026-12-23

## Context

The chat ([ADR 0083](0083-ai-chat.md)) could ask Claude only. Users have keys of other services, some want a model on their own computer, and the drawing from the chat should be tried with several models from the beginning.

## Decision

1. There are four providers: Claude, Gemini (`streamGenerateContent`), OpenAI (Responses) and Ollama (`/api/chat`). Each is used through its own interface, not through one that pretends to be another: only so do the signed thoughts, efforts and errors work.
2. `WebProvider` does what is the same: the connection, the key only over https or to this computer, no redirects, stopping and patience. A provider adds the address, the headers, the body, an `AnswerReader` for its stream and what its errors mean (`Fault`).
3. Every provider has its own key in the key store. The key goes in a header, never in the address.
4. The model is chosen in one list of all the providers that can be asked. A chat may go over to another provider: it gets the earlier answers as plain text, since signed parts are only for the one that made them. Gemini gets them only for the same model.
5. While the chosen provider has no key, one that has is asked. This is never done for Ollama: a chat meant for this computer must not go to the internet by itself.
6. OpenAI is told not to store the answers (`store: false`), so the whole chat is sent each time, with the encrypted thinking.
7. The models of Ollama are asked for when the chat or its settings are opened. Those that work on the servers of Ollama are marked. The context is set to 8192 tokens, as the usual 4096 is hardly more than the instructions.
8. The settings say of each provider who makes it, where the key is from and what happens to the data; also that Google may use what is sent with a free key.

## Consequences

- The lists of models of Claude, Gemini and OpenAI are in the program and must be updated with it.
- How long a model in Ollama thinks cannot be chosen.
- Tests use a small server on the same computer. No test asks a real service.
