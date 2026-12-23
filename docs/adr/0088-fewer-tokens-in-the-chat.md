# ADR 0088: Fewer tokens in the AI chat

- Status: accepted
- Date: 2026-12-23

## Context

A small sketch drawn from a photo took 36 thousand tokens. The services keep nothing between requests, so each step of the model sends the instructions, the tools, the photo and all that was said before once more. Of four steps two only served the program: counting coordinates and asking for a picture of the result.

## Decision

1. Numbers and points in the tools may be sums, as "80-2*5, 0". The program counts them with the calculator of QUICKCALC, so the model need not count first and read the results. A point is one text, which is also shorter than a list in the answer and in the description of the tools. Lists of numbers from older chats still work.
2. After a round of calls that changed objects the program adds a picture of them to the last such result. It does not when a call failed, when the model has asked for a picture itself, or when it says with `more` that it goes on drawing. Pictures stay in the chat and are sent again too, so there is one for a round at most.
3. The instructions and the descriptions of the tools say each thing once. They tell the model that steps cost money.

## Consequences

- A chat that has begun keeps its old tools and instructions; the change is seen in new chats.
- The thinking of the model is not shorter. It is most of the price and is chosen by the user.
- A model that draws in many rounds without `more` gets pictures it may not need.
