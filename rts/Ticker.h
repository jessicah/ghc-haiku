/* -----------------------------------------------------------------------------
 *
 * (c) The GHC Team 2005
 *
 * Interface to the OS-specific implementation of a regular time signal.
 *
 * ---------------------------------------------------------------------------*/

#pragma once

#include "BeginPrivate.h"

typedef void (*TickProc)(int);

/* The ticker is initialised in a blocked state. Use unblockTicker to start. */
void initTicker(Time interval, TickProc handle_tick);

/* Stop and terminate the ticker. It does not need to be stopped first. */
void exitTicker(void);

/* Block and unblock the ticker handle_tick action.
 *
 * The blockTicker action is *synchronous*. When it returns the caller is
 * guaranteed that the tick action is blocked. The unblockTicker may be
 * asynchronous.
 *
 * These should be used for the purpose of *concurrency safety*: to prevent
 * the tick action from running concurrently with some other critical section.
 *
 * The blockTicker action is moderately expensive (because it is synchronous)
 * and the implementation is optimised on the assumption that this action is
 * infrequent (e.g. compared to tick frequency).
 *
 * It is *not* safe to call these functions from within the tick handler itself.
 *
 * It is safe to use these functions concurrently from multiple threads. They
 * are *not* idempotent however: each thread must pair up each blockTicker call
 * with exactly one corresponding unblockTicker. Additionally, initTicker acts
 * like blockTicker and also must be matched by a corresponding unblockTicker.
 */
void blockTicker(void);
void unblockTicker(void);

/* Pause and unpause (resume) the ticker.
 *
 * The pauseTicker and unpauseTicker actions are *asynchronous*. After calling
 * pauseTicker, the ticker will pause eventually, but there may be another tick
 * action before it does pause (and theoretically there could be several but
 * in practice this is unlikely). Similarly, after calling unpauseTicker the
 * ticker will start up again eventually, but there is an unspecified delay
 * between the unpause and the next tick action (but in practice it is short).
 *
 * This should be used for the purpose of *efficiency*: to avoid unnecessary
 * OS thread wakeups caused by the ticker.
 *
 * The pairing of unpauseTicker and the handle_tick action form a
 * synchonises-with relation: values written before unpauseTicker can be
 * read from the resulting handle_tick action.
 *
 * It *is* safe to call these functions from within the tick handler itself.
 *
 * It is safe to use these functions concurrently from multiple threads, but
 * note that they *are* idempotent. This means it is not appropriate to use
 * paired pause/unpause calls concurrently. They can be used by threads based
 * on consistent use of some shared state or observation.
 */
void pauseTicker(void);
void unpauseTicker(void);

#if defined(THREADED_RTS)
void wakeUpRtsViaTicker(void);
#endif

#include "EndPrivate.h"
