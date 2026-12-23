# ADR 0087: What the AI chat costs, and the user's own instructions

- Status: accepted
- Date: 2026-12-23

## Context

The user pays the provider for each answer, and drawing takes many steps, each with the whole chat sent again. The user also has rules that hold for every drawing: units, layers, the way of dimensioning.

## Decision

1. Every provider reports the tokens of an answer. They are divided into read, read again (cheaper), kept for later (dearer) and written, so that no token is counted twice.
2. The cost is counted from a price list in `Usage.cpp`, once, when the answer comes, and saved with it: a later change of prices does not change old chats. Prices for long questions and changes announced with a date are taken into account.
3. When Claude hands a question over to another model, each part is counted by the prices of its own model. A refusal before the first word is not counted, as it is usually free.
4. Below an answer is what the whole question took, with all the steps; above the input field is the sum of the chat. A model that is not on the list, as those of Ollama, has only tokens.
5. The user's instructions are written in the settings and added to the program's own when a chat begins. A chat that has begun keeps its instructions, as providers check that its beginning is unchanged.

## Consequences

- The cost is an estimate: it leaves out taxes, discounts and free limits. The tooltip says so and points to the page of the provider.
- The price list must be updated with the list of models.
- From 12 January 2027 Google charges for keeping the text of a chat with Gemini 4 models but does not report how much was kept; all that is new is counted as kept, so the sum is rather too high.
- Answers of OpenAI that are stopped by the user have no count, and other stopped answers may be counted too low.
