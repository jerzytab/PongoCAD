# ADR 0086: Pictures in the AI chat

- Status: accepted
- Date: 2026-12-23

## Context

The user has a sketch or a photo with dimensions and wants it drawn ([ADR 0085](0085-drawing-from-the-chat.md)).

## Decision

1. Pictures are pasted into the question, dragged onto the chat or chosen from the disk, up to five for a question. A text copied by an office program together with its picture is pasted as text.
2. Each is made at most 2000 pixels long, put on white and written anew, as PNG or, when that is over 1 MB, as JPEG. So the place and time a photo carries are not sent. Photos are turned the way the phone says.
3. The model is told to count the shape from the dimensions, not from the pixels, to check that they add up, and to ask for those that are missing or cannot be read.
4. A picture is not sent to a model that does not see pictures; the user is told to choose another.
5. Pictures of a chat are files in a folder beside it, named by their content; the JSON only refers to them. Otherwise the list of recent chats would have to read them all. Older chats with pictures inside the JSON can still be read.

## Consequences

- The pictures go to the provider again with every further step of the chat, which costs.
- How well a sketch is read depends on the model; the draft and the question about missing dimensions are what protects the user.
