#ifndef STOP_WATCH_H
#define STOP_WATCH_H

//include quda header files
#include "timer.h"


// general namespace for Laph library
namespace LaphEnv {

// ***********************************************************************
// *                                                                     *
// *   Objects of this class can be used for getting timings on the      *
// *   host.  Typical usage is                                           *
// *                                                                     *
// *      StopWatch rolex;                                               *
// *      rolex.start();   // starts the timer                           *
// *      ....do something...                                            *
// *      rolex.stop();   // halts the timer                             *
// *      cout << "total time is "<<rolex.getTimeInSeconds()<<endl;      *
// *                                                                     *
// *   The member "getTimeInSeconds()" returns the total accumulated     *
// *   time.  You can call a "stop", then a subsequent "start", and      *
// *   the time will be accumulated.  Use "reset" to set the timer       *
// *   back to zero.  "getLastIntervalInSeconds()" returns the           *
// *   time reported between the last start and stop.  Attempting        *
// *   to reset a running timer results in a fatal execution error.      *
// *                                                                     *
// ***********************************************************************


/**
 * @brief Host-side stopwatch wrapping QUDA's @c Timer<false>.
 *
 * Accumulates wall-clock time across successive @c start() / @c stop() pairs.
 * The total is retrieved with @c getTimeInSeconds(); call @c reset() to clear it.
 * Copy construction and assignment are disabled because the underlying timer
 * owns unique host-side state.
 */
class StopWatch
{

    //Quda Timer object on the host side (device=false means host)
    quda::Timer<false> m_timer;
    
    //copy constructor not allowed
    StopWatch(const StopWatch &intimer) = delete;    // no copy constructor
    
    //assignment operator not allowed
    StopWatch& operator=(const StopWatch &in) = delete;

 //public methods and attributes
 public:
 
    //default constructor
    StopWatch() {}
    
    //destructor
    ~StopWatch() {}
 
    /** @brief Starts timing; prints a non-fatal warning if the timer is already running. */
    void start();

    /** @brief Stops timing and accumulates the elapsed interval; prints a non-fatal warning if the timer is already stopped. */
    void stop();

    /** @brief Resets the accumulated time to zero.  The timer should be stopped before calling this. */
    void reset();

    /** @brief Returns the total accumulated time in seconds. @throws Fatal error (via @c errorLaph) if called while the timer is running. */
    double getTimeInSeconds() const;

    /** @brief Returns the duration of the most recent start/stop interval in seconds.  Safe to call while the timer is running. */
    double getLastIntervalInSeconds() const;

    /** @brief Returns @c true if the timer is currently running (between a @c start() and @c stop() call). */
    bool isRunning() const;

};

// **********************************************************************
}
#endif
