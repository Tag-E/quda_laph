//include local headers
#include "tier1_infrastructure/stop_watch.h"
#include "tier1_infrastructure/laph_stdio.h"

// general namespace for Laph library
namespace LaphEnv {

// **********************************************************

//method to start the timing; prints a warning if called in running state
void StopWatch::start()
{

 //if in running state, a non-fatal warning is printed
 if (m_timer.running){
    printLaph("Warning: calling start() on running StopWatch");}

 //if not in running state, the timer is started
 else{
    m_timer.start();}

}

//method to stop the timing; prints a warning if called not in running state
void StopWatch::stop()
{

 //if in running state, the timer is stopped
 if (m_timer.running){
    m_timer.stop();}

 //if not in running state, a non-fatal warning is printed
 else{
    printLaph("Warning: calling stop() on stopped StopWatch");}

}

//method to reset the timing; delegates directly to QUDA (no running-state check here)
void StopWatch::reset()
{
 m_timer.reset(nullptr,nullptr,0);
}

//getter for the total time (double) on the host machine; raises an error if called in running state
double StopWatch::getTimeInSeconds() const
{
 
 //if in running state, an error is raised
 if (m_timer.running){
    errorLaph("Can only query total time from a stopped StopWatch");}
 
 //if not in running state, the cumulative time from the start is returned
 return m_timer.time;

}

//getter for the time (double) from the last interval; can be called in running state
double StopWatch::getLastIntervalInSeconds() const
{
 return m_timer.last_interval;
}

//return true if the timer is in running state
bool StopWatch::isRunning() const
{
 return m_timer.running;
}

// ****************************************************
}
