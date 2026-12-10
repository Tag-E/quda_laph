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
 * The clock is the host's wall clock (gettimeofday, microsecond resolution): GPU work
 * that is only queued must be synchronised (e.g. cudaDeviceSynchronize) before @c stop().
 * Copy construction and assignment are disabled (deleted).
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

    /** @brief Resets the accumulated time and the last interval to zero.  On a running timer, QUDA's timer reports an error and aborts the program. */
    void reset();

    /** @brief Returns the total accumulated time in seconds.  Calling it while the timer is running is a fatal error (@c errorLaph aborts the program). */
    double getTimeInSeconds() const;

    /** @brief Returns the duration of the most recent completed start/stop interval in seconds.  While the timer is running, this is the interval before the current one. */
    double getLastIntervalInSeconds() const;

    /** @brief Returns @c true if the timer is currently running (between a @c start() and @c stop() call). */
    bool isRunning() const;

};

// **********************************************************************
}
#endif
