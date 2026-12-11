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
		 *  142.  A handler runs in a different thread.  An
		 *  alarm that comes while SIGALRM is in the set
		 *  passed to ignoreSignals() waits until a later
		 *  call leaves SIGALRM out, and runs in the thread
		 *  that makes that call.
		 *
		 *  Returns the number of seconds that were
		 *  remaining until any previously scheduled
		 *  alarm was to be delivered or 0 if there
		 *  was no previously scheduled alarm. */
		static	uint32_t	alarm(uint32_t seconds);

		/** Ignore signal "signum".
		 *  Returns true on success and false on failure. */
		static	bool	ignoreSignals(signalset *sset);

		/** Wait until a signal NOT in the signal set "mask" has been
		 *  received.
		 *  Returns true on success and false on failure. */
		static	bool	waitForSignals(signalset *mask);

		/** Sets "sset" to the set of signals that were raised, but
		 *  blocked during the most recent call to waitForSignals().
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
		 *  the event end the process, as if no handler was
		 *  set, and SIG_IGN ignores it.  For SIGABRT,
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
		 *  the event end the process, as if no handler was
		 *  set, and SIG_IGN ignores it.  For SIGABRT,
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
