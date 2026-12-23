# ADR 0083: AI chat

- Status: accepted
- Date: 2026-12-23

## Context

Language models can help with drawing, but CAD programs join them badly or not at all. We want a chat beside the drawing, as in the editors of JetBrains. Later it is to draw what is described or shown on a photo. This stage is the chat alone.

## Decision

1. `src/assistant` is a new module without windows: conversations, providers, the store of keys and the history. It depends on Qt Core and Network, and the UI depends on it.
2. `ChatProvider` hides the service. The first one is Claude (`ClaudeClient`), through its HTTP interface, since there is no official library for C++. `ClaudeStream` puts the answer together from the events in which it comes.
3. Every user has an own key and pays for it. The key is kept in Windows Credential Manager, never in the settings, drawings or chats, and is not shown again. It is sent only to the address of the provider, over https and without following redirects.
4. The chat is off until the user turns it on. The settings say what is sent, to whom and who pays.
5. The chat sees neither the drawing nor files. The model is told the names of the commands, in the language of the program, so that it does not make them up.
6. A conversation is only added to. Claude signs its thinking and checks that what was before it has not changed, so its answers are kept and sent back as they came, and the instructions are fixed when a chat begins.
7. An answer that was stopped keeps its text and loses the thinking, which cannot be sent back unfinished. A refused question stays on the screen but is not sent again.
8. When the chosen model declines a question for safety reasons, Claude may pass it to another of its models. The name under the answer says which one answered. Haiku does not have this.
9. An answer is shown as Markdown without HTML, and nothing in it is loaded, neither pictures nor files: a text of a model must not make the program reach for an address. Links open in the browser when clicked, and only web ones.
10. Every chat is a file of its own in the data folder of the user.

## Consequences

- Another provider needs only its own `ChatProvider`; conversations go over to it as texts.
- On systems other than Windows a key is kept until the program is closed.
- The list of models is in the program and must be updated with it.
- Tests use a small server on the same computer and made-up keys. No test asks the real service.
- Drawing, pictures and other providers come in the next stages.
