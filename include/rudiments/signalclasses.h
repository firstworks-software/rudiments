// Copyright (c) David Muse
// See the COPYING file for more information.

#ifndef RUDIMENTS_SIGNALCLASSES_H
#define RUDIMENTS_SIGNALCLASSES_H

#include <rudiments/private/signalclassesincludes.h>

/** A signalset it just a collection of signals.  Many signal-related functions
 *  take signalsets for arguments.  The signalset class makes signalsets
 *  easy to manage. */
class RUDIMENTS_DLLSPEC signalset : public object {
	friend class signalmanager;
	friend class signalhandler;
	public:

		/** Creates an instance of the signalset class. */
		signalset();

		/** Deletes this instance of the signalset class. */
		~signalset();

		/** Add the signal "signum" to the set.
		 *  Returns true on success and false on failure. */
		bool	addSignal(int32_t signum);

		/** Add all signals to the set.
		 *  Returns true on success and false on failure. */
		bool	addAllSignals();

		/** Remove the signal "signum" from the set.
		 *  Returns true on success and false on failure. */
		bool	removeSignal(int32_t signum);

		/** Remove signals from the set that the process
		 *  class listens for in its handleShutDown() method. */
		bool	removeShutDownSignals();

		/** Remove signals from the set that the process
		 *  class listens for in its handleCrash() method. */
		bool	removeCrashSignals();

		/** Remove all signals from the set.
		 *  Returns true on success and false on failure. */
		bool	removeAllSignals();

		/** Returns 1 if the signal "signum" is in the 
		 *  set, 0 if it is not and -1 on error. */
		int32_t	getSignalIsInSet(int32_t signum);

	#include <rudiments/private/signalset.h>
};



/** The signalmanager class provides methods for sending, blocking and waiting 
 *  for signals. */
class RUDIMENTS_DLLSPEC signalmanager {
	public:
		/** Sends signal SIGALRM to self after "seconds"
		 *  have elapsed.  If "seconds" is 0, the alarm
		 *  is disabled.  Calling this method cancels
		 *  any previously set alarm.
		 *
		 *  On Windows, if no handler is set for SIGALRM,
		 *  then the alarm ends the process with exit code
		 *  142.  A handler runs in a timer thread.  An
		 *  alarm that comes while ignoreSignals() or the
		 *  mask of waitForSignals() blocks SIGALRM waits
		 *  until a later call to either one unblocks it,
		 *  and then runs in the thread that makes that
		 *  call.
		 *
		 *  Returns the number of seconds that were
		 *  remaining until any previously scheduled
		 *  alarm was to be delivered or 0 if there
		 *  was no previously scheduled alarm.  Where
		 *  there is no alarm, as in a build for Windows
		 *  before 2000, sets the error number to ENOSYS
		 *  and returns 0. */
		static	uint32_t	alarm(uint32_t seconds);

		/** Blocks the signals in the signal set "sset" and unblocks
		 *  every other signal.
		 *
		 *  On Windows, a Ctrl-C (SIGINT) or Ctrl-Break
		 *  (SIGTERM) that comes while blocked, or a crash
		 *  signal that is raised or sent while blocked,
		 *  waits until a later call unblocks it, and then
		 *  runs in the thread that makes that call.  With
		 *  no handler or SIG_DFL, a Ctrl-C or Ctrl-Break
		 *  then ends the process with exit code 0xC000013A.
		 *  With no SIGINT handler, this is true for Ctrl-C
		 *  only if Ctrl-C is not disabled.  A process started
		 *  with CREATE_NEW_PROCESS_GROUP has Ctrl-C disabled,
		 *  and one that an ssh session starts can have it
		 *  disabled, as process::sendSignal() describes.
		 *
		 *  Returns true on success and false on failure. */
		static	bool	ignoreSignals(signalset *sset);

		/** Wait until a signal NOT in the signal set "mask" has been
		 *  received and its handler has run.  The signals in "mask"
		 *  are blocked during the wait, and the mask from before
		 *  the call is restored before it returns.  A NULL "mask"
		 *  blocks no signal.
		 *
		 *  On Windows:
		 *  - The mask is the same for every thread, so a call to
		 *    ignoreSignals() by another thread during the wait is
		 *    undone when the wait restores the mask.
		 *  - One thread waits at a time.  A call while another
		 *    wait runs, including a call in a handler that the
		 *    wait runs, returns false and sets the error number
		 *    to EBUSY.
		 *  - A Ctrl-C or Ctrl-Break that "mask" blocks is held
		 *    until a call unblocks it.  If the restored mask
		 *    unblocks it, it runs in the thread that waits,
		 *    before the wait returns.  If the restored mask
		 *    blocks it too, it stays pending.
		 *  - In a SIGINT or SIGTERM handler, a wait is ended by
		 *    a Ctrl-C or Ctrl-Break that is already pending and
		 *    that "mask" does not block, which the wait runs in
		 *    the same thread.  A new one of the handler's own
		 *    signal does not end it, as it waits until the
		 *    handler returns.  In a handler that Windows runs
		 *    for a Ctrl-C or Ctrl-Break, a new one of the other
		 *    signal does not end it either, as Windows runs one
		 *    of those handlers at a time.
		 *  - A handler that returns on any thread ends the wait,
		 *    not only a handler on the thread that waits.
		 *  - A handler that the wait runs on the thread that
		 *    waits can leave by a throw.  In a build with the
		 *    Microsoft compiler, the mask is then restored, and
		 *    a later wait works.  In other builds, the mask may
		 *    not be restored, and every later wait fails with
		 *    EBUSY.
		 *  - As with ignoreSignals(), a mask that blocks a crash
		 *    signal sets the unhandled exception filter again,
		 *    in place of one that the program set since.
		 *
		 *  Returns true and sets the error number to EINTR when a
		 *  handler has run, and false on failure. */
		static	bool	waitForSignals(signalset *mask);

		/** Sets "sset" to the set of signals that were raised while
		 *  blocked, and that have not yet been delivered.
		 *  Returns true on success and false on failure. */
		static	bool	getBlockedSignals(signalset *sset);
};


/** The signalhandler class provides methods for catching and handling
 *  signals. */
class RUDIMENTS_DLLSPEC signalhandler : public object {
	public:

		/** Creates an instance of the signalhandler class. */
		signalhandler();

		/** Deletes this instance of the signalhandler class. */
		~signalhandler();

		/** Sets the function to call when the process
		 *  receives the signal. */
		void	setHandler(void (*handler)(int32_t));

		/** Returns a pointer to the function that will be
		 *  called when the process receives the signal. */
		void    (*getHandler())(int32_t);

		/** Instructs the program to handle "signum" by calling
		 *  the handler set previously in setHandler().  May
		 *  be called multiple times to associate the same
		 *  handler with several signals.
		 *
		 *  On Windows, SIGINT is Ctrl-C and SIGTERM is
		 *  Ctrl-Break.  For either, a SIG_DFL handler lets
		 *  the event end the process, and SIG_IGN ignores it.
		 *  A SIGINT handler other than SIG_IGN (SIG_DFL too)
		 *  enables Ctrl-C.  With no handler, a Ctrl-C ends
		 *  the process only if Ctrl-C is not disabled, as
		 *  process::sendSignal() describes.  An event that
		 *  comes while its handler runs waits until the
		 *  handler returns, as on Unix.  A call in the
		 *  handler to ignoreSignals() or waitForSignals(),
		 *  with a mask that does not block the signal, runs
		 *  it at once.
		 *  For SIGABRT,
		 *  SIGFPE, SIGILL and SIGSEGV, SIG_IGN acts as
		 *  SIG_DFL.
		 *
		 *  Returns true on success and false on failure. */
		bool	handleSignal(int32_t signum);

		/** Instructs the program to handle "signum" by calling
		 *  the handler set previously in setHandler().  May
		 *  be called multiple times to associate the same
		 *  handler with several signals.  Populates oldhandler
		 *  with the values that were used to handle this signal
		 *  prior to this call.
		 *
		 *  On Windows, SIGINT is Ctrl-C and SIGTERM is
		 *  Ctrl-Break.  For either, a SIG_DFL handler lets
		 *  the event end the process, and SIG_IGN ignores it.
		 *  A SIGINT handler other than SIG_IGN (SIG_DFL too)
		 *  enables Ctrl-C.  With no handler, a Ctrl-C ends
		 *  the process only if Ctrl-C is not disabled, as
		 *  process::sendSignal() describes.  An event that
		 *  comes while its handler runs waits until the
		 *  handler returns, as on Unix.  A call in the
		 *  handler to ignoreSignals() or waitForSignals(),
		 *  with a mask that does not block the signal, runs
		 *  it at once.
		 *  For SIGABRT,
		 *  SIGFPE, SIGILL and SIGSEGV, SIG_IGN acts as
		 *  SIG_DFL.
		 *
		 *  Returns true on success and false on failure. */
		bool	handleSignal(int32_t signum, signalhandler *oldhandler);
		
		/** Remove all signal flags. */
		void	removeAllFlags();

		/** Add "flag" to the set of flags modifying the
	 	 *  behavior of this signal handler. */
		void	addFlag(int32_t flag);

		/** Remove "flag" from the set of flags modifying the
	 	 *  behavior of this signal handler. */
		void	removeFlag(int32_t flag);

		/** Returns the set of flags modifying the behavior of 
		 *  this signal handler. */
		int32_t	getFlags();


		/**  Explicitly sets the mask to "sset". */
		void		setMask(signalset *sset);

		/** Returns the current signal mask. */
		const signalset	*getMask();

		/** The function that you pass into setHandler() must have a
		 *  void (*)(int32_t) signature.
		 *
		 *  However, on some platforms, the native signal handling
		 *  frameworks do not actually pass the signal into the signal
		 *  handler in this parameter.  As a result, on those platforms,
		 *  inside the signal handler, the parameter will have an
		 *  undefined value and must be ignored.
		 * 
		 *  This method will return true if the platform's native
		 *  signal handling framework passes anything into the
		 *  parameter and false otherwise. */
		static	bool	supportsSignalHandlerParameter();

	#include <rudiments/private/signalhandler.h>

};

#endif
