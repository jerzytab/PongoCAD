# ADR 0085: Drawing from the AI chat

- Status: accepted
- Date: 2026-12-23

## Context

The user writes "draw a horseshoe" and the model should draw it ([ADR 0083](0083-ai-chat.md)). A model makes mistakes, and the drawing belongs to the user.

## Decision

1. The model gets eight tools: reading objects, looking at a picture, adding, changing, transforming and removing objects, setting a layer and counting. They work through `ScriptDocument`, so a script and the chat understand the same objects. There is no tool for files, printing or scripts, whatever the drawing or the user says.
2. It works on a copy. `DrawingDraft` shows the copy over the drawing: blue for what is new or different, red for what goes. The user takes it with Apply, as one step to undo, or discards it. Nothing else changes the drawing.
3. When the user changes the drawing meanwhile, the steps of the model are done again on the new one, with the ids of its own objects renamed; the model is told that the ids are new. When they no longer fit, the draft cannot be taken until the user undoes the change.
4. A draft stays with its drawing when another tab or the block editor is opened. Until the next question the tools then refuse to work, so an answer never draws in a drawing it was not asked about.
5. The state of the drawing goes with each question as a note that is not shown in the chat. It is kept with the question and never changed later, since Claude and Gemini check that the chat they get back is the same. For that reason pictures stay in the history too, and the tools are fixed when a chat begins: chats from before this stage only talk.
6. The tools are described in the part of JSON Schema that all the providers take. Each client translates calls and results; calls made by another provider are given in the new one's own form.
7. Ollama is asked what each model can do. One without tools gets neither the tools nor the note and is told that it cannot draw; one that sees no pictures is told to check the drawing by reading it. The context for drawing is 16384 tokens.
8. After 40 rounds of tools the model is stopped and the user decides whether it goes on, because each round costs money.
9. The settings say what is sent: the description with every question, objects and pictures when the model draws.

## Consequences

- Texts in a drawing reach the model and could try to instruct it. The worst they can do is a bad proposal, which the user sees before taking it.
- Chats with many pictures take more room on the disk.
- The size of dimension texts follows the dimension style; the model cannot change styles.
- No test asks a real service.
