# Input Handling System

## Requirements

The machine has several input subsystems: IR ball sensing, a break beam sensor, hit targets, sensed solenoids.

Each of these subsystems senses what the ball does to an element of the playfield. Its driver senses the event, processes it and publishes it. The subsystems never talk to each other. They only publish their events.

The main loop hands those events to the game host, and the [playfield components](game-abstraction.md#playfield-components) turn them into the pinball events a game gets. The game handles those by calling other subsystems to create things like visual effects or point scoring. The **Input Handling System** is the place to organize these events so that a game can use them.

Complex game mechanics need the input system to meet these requirements:

- The game logic can tell the order in which events happened, whichever subsystem detected which.
- The game logic can tell how much time passed between two events, so a timing window can be judged.
- An event can additionally carry a payload that the game logic consumes.
- No event is lost while the loop is busy with a display redraw, an LED frame or anything else, as long as its queue has space left.
- Events can be read out and dispatched without an interrupt, so the game logic runs in the main loop.

## Concept

Every subsystem writes its events to a separate queue as it detects them, each stamped with the moment of detection. The input handling system serves the oldest event across those queues on request. The main loop asks for it at a single point. The game logic therefore sees one ordered stream and never runs inside an interrupt handler.

A driver event carries its type, its source inside the subsystem, its timestamp and one payload field of 32 bits, interpreted according to the type. A read compares only the timestamps.

Each queue has one writer and one reader, so none needs a lock and no interrupt is ever disabled for one. A read searches the front of every queue for the oldest event and compares their times with [`before()`](general-design.md#time-measurement). The lookup cost is acceptable at the estimated maximum of eleven producers. A queue with no room left drops the newest event and counts it in `dropped()`. A driver whose queue cannot attach gets a queue that drops every event, so an interrupt that publishes needs no check.

> A real-time event is handled by the subsystem that detects it, and the message that it happened is reported afterwards. A sensed solenoid triggering is such an event.

Device faults reach the queue through the device monitor, which [error-handling](error-handling.md#device-faults) describes. The `Device` list stands in [driver-design](driver-design.md#devices).

## API

[`firmware/src/core/event-queue.h`](../../firmware/src/core/event-queue.h) holds the queue.

## What else was considered

| Approach | Outcome |
|---|---|
| A callback per subsystem, called where the event is detected | The game logic runs wherever detection happened, an interrupt included. Each subsystem reaches it by a path of a different length, so the order is whatever those paths make it |
| The game polls every subsystem once per loop pass | The order becomes the polling order, which has nothing to do with real time, and anything happening twice between two passes collapses into one |
| The game diffs a driver's state each pass | As above, and every change between two passes disappears. A rule can still query that state |
| The payload as a type parameter, `Event<TPayload>` | Every payload type gives a separate event type, and one queue carries one type, so the one ordered stream falls apart |
| FreeRTOS's message queues | Its queue neither stamps an event nor brings several subsystems into one order. The timestamp and the ordering would be written on top of it anyway. FreeRTOS also briefly blocks interrupts for every event a driver publishes to such a queue. Each event would cost more than in the lock-free queues and gain nothing |