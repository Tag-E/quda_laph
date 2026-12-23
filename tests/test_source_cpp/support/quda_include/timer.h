#pragma once

// *******************************************************************************************************************
// *                                                                                                                 *
// *   Stand-in for QUDA's timer.h, for the C++ tests only (tests/test_source_cpp/).                                 *
// *                                                                                                                 *
// *   quda_laph's StopWatch (source/tier1_infrastructure/stop_watch.h) keeps its time in a quda::Timer<false>, the  *
// *   host-side timer of QUDA. QUDA's timer.h also defines the device-side timer, with GPU events, and includes     *
// *   QUDA's internal headers for that; it cannot be compiled without a GPU build. This stand-in defines only the   *
// *   host-side timer, with the members StopWatch uses (running, time, last_interval, start, stop, reset), and      *
// *   reproduces their behaviour in QUDA's timer.h at the commit whose quda.h the tests use                         *
// *   (QUDA_HEADERS_COMMIT in tests/test_source_cpp/CMakeLists.txt):                                                *
// *                                                                                                                 *
// *     - start() on a running timer does not restart it: it counts one more start (ref_count), and the matching    *
// *       stop() only takes that count back;                                                                        *
// *     - stop() measures the interval since start() (last_interval), adds it to the total (time) and stops;        *
// *     - stop() on a timer that is not running prints an error, and still adds the previous last_interval to the   *
// *       total and counts the call, as QUDA does (StopWatch never calls it so: it checks running first);           *
// *     - reset() of a running timer is a fatal error (errorQuda, which the stand-in turns into an exception).      *
// *                                                                                                                 *
// *   Times are measured with gettimeofday(), as QUDA does on the host (microsecond resolution).                    *
// *                                                                                                                 *
// *******************************************************************************************************************

#include <sys/time.h>  // gettimeofday, struct timeval: the wall-clock time, in seconds and microseconds
#include <cstdio>      // std::fprintf, for the non-fatal error messages that QUDA prints with printfQuda
#include "util_quda.h" // errorQuda (the stand-in): reset() of a running timer is fatal

namespace quda {

/** @brief Stand-in for QUDA's Timer: a stopwatch that accumulates the time between start() and stop() calls.
 *
 *  @tparam device  false: measures host (CPU) time, the only kind the stand-in provides. QUDA's Timer<true>
 *                  measures GPU time with device events; using it in a test stops the compilation.
 */
template <bool device = false> struct Timer {
  static_assert(!device, "the stand-in of QUDA's Timer measures host time only (Timer<false>)");

  double time = 0.0;           ///< the total time of all start/stop intervals so far, in seconds
  double last_interval = 0.0;  ///< the length of the last measured interval, in seconds
  timeval host_start{};        ///< when the timer was last started
  timeval host_stop{};         ///< when the timer was last stopped (or peeked at)
  bool running = false;        ///< true between start() and stop()
  int count = 0;               ///< the number of completed intervals (calls of stop())
  int ref_count = 0;           ///< the number of start() calls on the running timer still waiting for their stop()

  /** @brief Starts the timer; on a running timer, only counts one more start (the arguments are not used). */
  void start(const char* = nullptr, const char* = nullptr, int = 0)
  {
    if (running) {  // already running: remember the extra start, so that the matching stop() is not the real one
      ref_count++;
      return;
    }
    gettimeofday(&host_start, nullptr);
    running = true;
  }

  /** @brief Sets last_interval to the time since start(), without stopping; false (and a message) if not running.
   *
   *  @param func, file, line  where the call comes from, for the message (may be null)
   */
  bool peek(const char* func = nullptr, const char* file = nullptr, int line = 0)
  {
    if (!running) {
      std::fprintf(stderr, "ERROR: Cannot peek an unstarted timer (%s:%d in %s())\n", file ? file : "", line,
                   func ? func : "");
      return false;
    }
    gettimeofday(&host_stop, nullptr);
    // the interval in seconds: whole seconds plus microseconds (each difference may be negative, the sum is not)
    const long seconds = host_stop.tv_sec - host_start.tv_sec;
    const long microseconds = host_stop.tv_usec - host_start.tv_usec;
    last_interval = seconds + 0.000001 * microseconds;
    return true;
  }

  /** @brief Stops the timer and adds the interval since start() to the total; see peek() for the arguments.
   *
   *  The stop() matching an extra start() (ref_count > 0) only takes that start back and leaves the timer running.
   */
  bool stop(const char* func = nullptr, const char* file = nullptr, int line = 0)
  {
    if (ref_count > 0) {
      ref_count--;
      return true;
    }
    const bool measured = peek(func, file, line);
    time += last_interval;  // as QUDA does, also when peek() failed (the timer was not running)
    count++;
    running = false;
    return measured;
  }

  /** @brief The length of the last measured interval, in seconds. */
  double last() { return last_interval; }

  /** @brief Sets the times and the count to zero; on a running timer, a fatal error (errorQuda).
   *
   *  @param func, file, line  where the call comes from, for the message (may be null)
   */
  void reset(const char* func, const char* file, int line)
  {
    if (running) {
      std::fprintf(stderr, "ERROR: Cannot reset a started timer (%s:%d in %s())\n", file ? file : "", line,
                   func ? func : "");
      errorQuda("Aborting");
    }
    time = 0.0;
    last_interval = 0.0;
    count = 0;
  }
};

/** @brief The name QUDA gives the host-side timer. */
using host_timer_t = Timer<false>;

}  // namespace quda
