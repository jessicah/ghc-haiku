/*
 * RTS periodic timers.
 *
 */

#include "Rts.h"
#include "Ticker.h"
#include <windows.h>
#include <stdio.h>
#include <process.h>

static Time tick_interval = 0;
static TickProc tick_proc = NULL;

static Mutex lock; // To protect the timer and state vars below
static HANDLE timer_queue = NULL;
static HANDLE timer       = NULL;
static int blocked_count;
static bool paused;

static VOID CALLBACK tick_callback(
  PVOID lpParameter STG_UNUSED,
  BOOLEAN TimerOrWaitFired STG_UNUSED
  )
{
    tick_proc(0);
}

// We use the CreateTimerQueue() API which has been around since
// Windows 2000.  Apparently it gives bad results before Windows 7,
// though: http://www.virtualdub.org/blog/pivot/entry.php?id=272
//
// Even with the improvements in Windows 7, this timer isn't going to
// be very useful for profiling with a max usable resolution of
// 15ms. Unfortunately we don't have anything better.

// Update as of 2020-04-02:
// It seems we can get somewhat reliable resolution even for intervals
// at 1ms which had an average error of <5%.
// This seems to be the case starting at some point during the
// Windows 7 lifetime and any newer versions of windows.

void
initTicker (Time interval, TickProc handle_tick)
{
    ASSERT(timer_queue == NULL);
    tick_interval = interval;
    tick_proc = handle_tick;

    OS_INIT_LOCK(&lock);
    blocked_count = 1; // starts blocked
    paused = false;
    timer_queue = CreateTimerQueue();
    if (timer_queue == NULL) {
        sysErrorBelch("CreateTimerQueue");
        stg_exit(EXIT_FAILURE);
    }
}

static void startTicker(void) {
    ASSERT(timer_queue != NULL && timer == NULL);
    DWORD interval = TimeToMS(tick_interval); // ms
    BOOL r = CreateTimerQueueTimer(&timer,
                                   timer_queue,
                                   tick_callback,
                                   NULL,     // callback param
                                   interval, // inital interval
                                   interval, // recurrant interval
                                   WT_EXECUTEINTIMERTHREAD);
    //TODO: using WT_EXECUTEINTIMERTHREAD is fine for context switching, and
    // plausibly also ok for profile sampling but is way out for eventlog
    // flushing. The eventlog flush does a global synchronisation of all
    // capabilities and I/O! And with eventlog providers, it calls arbitrary
    // user code. This is not ok! See issue #27250.
    if (r == 0) {
        sysErrorBelch("CreateTimerQueueTimer");
        stg_exit(EXIT_FAILURE);
    }
    ASSERT(timer != NULL);
}

static void stopTicker(bool synchronous) {
    ASSERT(timer_queue != NULL && timer != NULL);
    // From the docs for DeleteTimerQueueTimer
    // If this parameter is INVALID_HANDLE_VALUE, the function waits for any
    // running timer callback functions to complete before returning.
    HANDLE completion = synchronous ? INVALID_HANDLE_VALUE : NULL;
    DeleteTimerQueueTimer(timer_queue, timer, completion);
    timer = NULL;
}

// Synchronous. Not idempotent.
void blockTicker(void)
{
    OS_ACQUIRE_LOCK(&lock);
    if (blocked_count == 0 && !paused) {
        stopTicker(true /* synchronous */);
    }
    blocked_count++;
    OS_RELEASE_LOCK(&lock);
}

// Asynchronous. Not idempotent.
void unblockTicker(void)
{
    OS_ACQUIRE_LOCK(&lock);
    if (blocked_count == 1 && !paused) {
        startTicker();
    }
    blocked_count--;
    OS_RELEASE_LOCK(&lock);
}

// Asynchronous. Idempotent.
void pauseTicker(void)
{
    OS_ACQUIRE_LOCK(&lock);
    if (!paused && blocked_count == 0) {
        /* pauseTicker is called from within the handle_tick, so stopping
         * the ticker here /must/ be asynchronous or we will deadlock! */
        stopTicker(false /* asynchronous */);
    }
    paused = true;
    OS_RELEASE_LOCK(&lock);
}

// Asynchronous. Idempotent.
void unpauseTicker(void)
{
    OS_ACQUIRE_LOCK(&lock);
    if (paused && blocked_count == 0) {
        startTicker();
    }
    paused = false;
    OS_RELEASE_LOCK(&lock);
}

void exitTicker(void)
{
    ASSERT(timer_queue != NULL);
    blockTicker();
    // From the docs for DeleteTimerQueueEx:
    //   If this parameter is INVALID_HANDLE_VALUE, the function waits
    //   for all callback functions to complete before returning.
    // This is a belt-and-braces approach to ensuring exitTicker is synchronous,
    // since blockTicker() is already synchronous and there's only one timer.
    HANDLE completion = INVALID_HANDLE_VALUE;
    DeleteTimerQueueEx(timer_queue, completion);
    timer_queue = NULL;
}
