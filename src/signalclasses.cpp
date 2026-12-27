// Copyright (c) David Muse
// See the COPYING file for more information

#include <rudiments/signalclasses.h>
#include <rudiments/process.h>
#include <rudiments/error.h>
#include <rudiments/bytestring.h>
#if !defined(RUDIMENTS_HAVE_SIGACTION)
	#include <rudiments/linkedlist.h>
#endif

#ifdef RUDIMENTS_HAVE_UNISTD_H
	#include <unistd.h>
#endif
#ifdef RUDIMENTS_HAVE_STDLIB_H
	#include <stdlib.h>
#endif
#ifdef RUDIMENTS_HAVE_WINDOWS_H
	#include <windows.h>
#endif

#include <stdio.h>

class signalsetprivate {
	friend class signalset;
	friend class signalmanager;
	friend class signalhandler;
	private:
		#if defined(RUDIMENTS_HAVE_SIGACTION)
			sigset_t	_sigset;
		#else
			linkedlist< int32_t >	_siglist;
		#endif
};

class signalhandlerprivate {
	friend class signalmanager;
	friend class signalhandler;
	private:
		signalset	*_sset;
		int32_t		_flags;
		void		(*_handler)(int32_t);
		#if defined(RUDIMENTS_HAVE_SIGACTION)
			struct sigaction	_handlerstruct;
		#endif
		#if defined(RUDIMENTS_HAVE_SETCONSOLECTRLHANDLER)
			static void	(*_ctrlhandler[NSIG])(int32_t);
			static LONG	_ctrlblocked[NSIG];
			static LONG	_ctrlpending[NSIG];
			static LONG	_ctrlrunning[NSIG];
			static DWORD	_ctrlowner[NSIG];
			static LONG	_ctrlhandlerlock;
			static bool	_ctrlinstalled;
			static BOOL WINAPI	_ctrlHandler(DWORD ctrltype);
			static void	_ctrlDeliver(int32_t sig);
			static BOOL	_ctrlRun(int32_t sig, bool arrived);
			static BOOL	_ctrlCall(int32_t sig, bool arrived);
			static bool	_installCtrlHandler();
			static HANDLE 	_timer;
			static void	(*_alarmhandler)(int32_t);
			static LONG	_alarmblocked;
			static LONG	_alarmpending;
			static LONG	_alarmhandlerlock;
			static VOID CALLBACK	_alarmHandler(PVOID aPrameter,
						BOOLEAN timerorwaitfired);
			static void	_alarmAction();
		#endif
		#if defined(RUDIMENTS_HAVE_SETUNHANDLEDEXCEPTIONFILTER)
			struct crashstate {
				int32_t			sig;
				volatile bool		pending;
				struct crashstate	*outer;
			};
			static void	(*_crashhandler[NSIG])(int32_t);
			static LONG	_crashblocked[NSIG];
			static LONG	_crashpending[NSIG];
			static DWORD	_crashtls;
			static LONG	_crashtlslock;
			static LONG	_crashhandlerlock;
			static void	_allocCrashTls();
			static void	_installCrashFilter();
			static void	_crashDeliver(int32_t sig);
			static int32_t	_crashSignal(DWORD code);
			static LONG WINAPI	_crashFilter(
						struct _EXCEPTION_POINTERS *ei);
			static LONG	_crashDispatch(EXCEPTION_POINTERS *ei,
							crashstate *outer);
			static void	_crashCall(void (*handler)(int32_t),
							int32_t sig,
							crashstate *st);
		#endif
		#if defined(RUDIMENTS_HAVE_SETCONSOLECTRLHANDLER) || \
			defined(RUDIMENTS_HAVE_SETUNHANDLEDEXCEPTIONFILTER)
			static HANDLE	_waitevent;
			static LONG	_waiting;
			static void	_wakeWaiter();
			static bool	_waitForSignals(signalset *mask,
							signalset *saved);
		#endif
};

// signalset methods
signalset::signalset() : object() {
	pvt=new signalsetprivate;
	removeAllSignals();
}

signalset::~signalset() {

	// set NOTE in ~threadmutex()
	if (!pvt) {
		return;
	}

	#if !defined(RUDIMENTS_HAVE_SIGACTION)
		pvt->_siglist.clear();
	#endif

	signalsetprivate	*tmppvt=pvt;
	pvt=NULL;
	delete tmppvt;
}

bool signalset::addSignal(int32_t signum) {
	#if defined(RUDIMENTS_HAVE_SIGACTION)
		return !sigaddset(&pvt->_sigset,signum);
	#else
		if (!pvt->_siglist.find(signum)) {
			pvt->_siglist.append(signum);
		}
		return true;
	#endif
}

bool signalset::addAllSignals() {
	#if defined(RUDIMENTS_HAVE_SIGACTION)
		return !sigfillset(&pvt->_sigset);
	#else
		#ifdef SIGHUP
			addSignal(SIGHUP);
		#endif
		#ifdef SIGINT
			addSignal(SIGINT);
		#endif
		#ifdef SIGQUIT
			addSignal(SIGQUIT);
		#endif
		#ifdef SIGILL
			addSignal(SIGILL);
		#endif
		#ifdef SIGTRAP
			addSignal(SIGTRAP);
		#endif
		#ifdef SIGABRT
			addSignal(SIGABRT);
		#endif
		#ifdef SIGIOT
			addSignal(SIGIOT);
		#endif
		#ifdef SIGBUS
			addSignal(SIGBUS);
		#endif
		#ifdef SIGFPE
			addSignal(SIGFPE);
		#endif
		#ifdef SIGUSR1
			addSignal(SIGUSR1);
		#endif
		#ifdef SIGSEGV
			addSignal(SIGSEGV);
		#endif
		#ifdef SIGUSR2
			addSignal(SIGUSR2);
		#endif
		#ifdef SIGPIPE
			addSignal(SIGPIPE);
		#endif
		#ifdef SIGALRM
			addSignal(SIGALRM);
		#endif
		#ifdef SIGTERM
			addSignal(SIGTERM);
		#endif
		#ifdef SIGSTKFLT
			addSignal(SIGSTKFLT);
		#endif
		#ifdef SIGCHLD
			addSignal(SIGCHLD);
		#endif
		#ifdef SIGCONT
			addSignal(SIGCONT);
		#endif
		#ifdef SIGSTOP
			addSignal(SIGSTOP);
		#endif
		#ifdef SIGTSTP
			addSignal(SIGTSTP);
		#endif
		#ifdef SIGTTIN
			addSignal(SIGTTIN);
		#endif
		#ifdef SIGTTOU
			addSignal(SIGTTOU);
		#endif
		#ifdef SIGURG
			addSignal(SIGURG);
		#endif
		#ifdef SIGXCPU
			addSignal(SIGXCPU);
		#endif
		#ifdef SIGXFSZ
			addSignal(SIGXFSZ);
		#endif
		#ifdef SIGVTALRM
			addSignal(SIGVTALRM);
		#endif
		#ifdef SIGPROF
			addSignal(SIGPROF);
		#endif
		#ifdef SIGWINCH
			addSignal(SIGWINCH);
		#endif
		#ifdef SIGIO
			addSignal(SIGIO);
		#endif
		#ifdef SIGPOLL
			addSignal(SIGPOLL);
		#endif
		#ifdef SIGPWR
			addSignal(SIGPWR);
		#endif
		#ifdef SIGUNUSED
			addSignal(SIGUNUSED);
		#endif
		#ifdef SIGEMT
			addSignal(SIGEMT);
		#endif
		#ifdef SIGSYS
			addSignal(SIGSYS);
		#endif
		#ifdef SIGWAITING
			addSignal(SIGWAITING);
		#endif
		#ifdef SIGLWP
			addSignal(SIGLWP);
		#endif
		#ifdef SIGFREEZE
			addSignal(SIGFREEZE);
		#endif
		#ifdef SIGTHAW
			addSignal(SIGTHAW);
		#endif
		#ifdef SIGCANCEL
			addSignal(SIGCANCEL);
		#endif
		#ifdef SIGLOST
			addSignal(SIGLOST);
		#endif
		#ifdef _SIGRTMIN
			addSignal(_SIGRTMIN);
		#endif
		#ifdef _SIGRTMAX
			addSignal(_SIGRTMAX);
		#endif
		#ifdef SIGRTMIN
			addSignal(SIGRTMIN);
		#endif
		#ifdef SIGRTMAX
			addSignal(SIGRTMAX);
		#endif
		return true;
	#endif
}

bool signalset::removeSignal(int32_t signum) {
	#if defined(RUDIMENTS_HAVE_SIGACTION)
		return !sigdelset(&pvt->_sigset,signum);
	#else
		pvt->_siglist.remove(signum);
		return true;
	#endif
}

bool signalset::removeShutDownSignals() {
	return removeSignal(SIGINT) &&
		removeSignal(SIGTERM)
		#ifdef SIGQUIT
		&& removeSignal(SIGQUIT)
		#endif
		#ifdef SIGHUP
		&& removeSignal(SIGHUP)
		#endif
		#ifdef SIGXCPU
		&& removeSignal(SIGXCPU)
		#endif
		#ifdef SIGXFSZ
		&& removeSignal(SIGXFSZ)
		#endif
		#ifdef SIGPWR
		&& removeSignal(SIGPWR)
		#endif
		;
}

bool signalset::removeCrashSignals() {
	return removeSignal(SIGABRT) &&
		removeSignal(SIGFPE) &&
		removeSignal(SIGILL) &&
		removeSignal(SIGSEGV)
		#ifdef SIGBUS
		&& removeSignal(SIGBUS)
		#endif
		#ifdef SIGBUS
		&& removeSignal(SIGBUS)
		#endif
		#ifdef SIGIOT
		&& removeSignal(SIGIOT)
		#endif
		#ifdef SIGEMT
		&& removeSignal(SIGEMT)
		#endif
		#ifdef SIGSYS
		&& removeSignal(SIGSYS)
		#endif
		;
}

bool signalset::removeAllSignals() {
	#if defined(RUDIMENTS_HAVE_SIGACTION)
		return !sigemptyset(&pvt->_sigset);
	#else
		pvt->_siglist.clear();
		return true;
	#endif
}

int32_t signalset::getSignalIsInSet(int32_t signum) {
	#if defined(RUDIMENTS_HAVE_SIGACTION)
		return sigismember(&pvt->_sigset,signum);
	#else
		return (pvt->_siglist.find(signum)!=NULL);
	#endif
}

#if defined(RUDIMENTS_HAVE_SETCONSOLECTRLHANDLER) || \
	defined(RUDIMENTS_HAVE_SETUNHANDLEDEXCEPTIONFILTER)
HANDLE	signalhandlerprivate::_waitevent=NULL;
LONG	signalhandlerprivate::_waiting=0;

void signalhandlerprivate::_wakeWaiter() {

	// The event only goes from NULL to a real one, so a read of it needs
	// no lock.  This can run on the thread of a fault that continues after
	// the handler, so keep the last error.
	HANDLE	e=_waitevent;
	if (e) {
		DWORD	err=GetLastError();
		SetEvent(e);
		SetLastError(err);
	}
}

bool signalhandlerprivate::_waitForSignals(signalset *mask, signalset *saved) {

	// Arm the wait before the mask is applied, so that a handler that the
	// mask delivers on this thread wakes it.  A handler that ran with no
	// waiter left the event set.  Let the next wait run only after the
	// restore, or it could change the mask in the middle of it.
	bool	result=false;
	#ifdef _MSC_VER
		// Restore the mask, and let the next wait run, even if a
		// handler that runs on this thread leaves by an unwind.  A
		// function with a __try can hold no C++ objects.
		__try {
			ResetEvent(_waitevent);
			if (signalmanager::ignoreSignals(mask)) {
				result=(WaitForSingleObject(
						_waitevent,INFINITE)==
						WAIT_OBJECT_0);
			}
		} __finally {
			__try {
				signalmanager::ignoreSignals(saved);
			} __finally {
				InterlockedExchange(&_waiting,0);
			}
		}
	#else
		ResetEvent(_waitevent);
		if (signalmanager::ignoreSignals(mask)) {
			result=(WaitForSingleObject(_waitevent,INFINITE)==
							WAIT_OBJECT_0);
		}
		signalmanager::ignoreSignals(saved);
		InterlockedExchange(&_waiting,0);
	#endif
	return result;
}
#endif

#ifdef RUDIMENTS_HAVE_CREATETIMERQUEUETIMER
HANDLE			signalhandlerprivate::_timer=INVALID_HANDLE_VALUE;
void			(*signalhandlerprivate::_alarmhandler)(int32_t)=NULL;
LONG			signalhandlerprivate::_alarmblocked=0;
LONG			signalhandlerprivate::_alarmpending=0;
LONG			signalhandlerprivate::_alarmhandlerlock=0;

VOID signalhandlerprivate::_alarmHandler(PVOID parameter,
						BOOLEAN timerorwaitfired) {

	// While SIGALRM is blocked, the alarm stays pending, and the
	// ignoreSignals() or waitForSignals() call that unblocks it delivers
	// it.  Each side takes the pending flag with InterlockedExchange, so
	// only one delivers it.
	InterlockedExchange(&_alarmpending,1);
	if (_alarmblocked) {
		return;
	}
	if (InterlockedExchange(&_alarmpending,0)) {
		_alarmAction();
	}
}

void signalhandlerprivate::_alarmAction() {

	void	(*handler)(int32_t)=_alarmhandler;

	// ignore the alarm
	if (handler==(void(*)(int32_t))SIG_IGN) {
		return;
	}

	// With no handler, end the process at once, as SIGALRM does on Unix,
	// with the exit code that a Unix shell shows for it.  This runs on a
	// timer thread, so exit() and ExitProcess() could deadlock there.
	if (!handler || handler==(void(*)(int32_t))SIG_DFL) {
		TerminateProcess(GetCurrentProcess(),128+SIGALRM);
		return;
	}

	handler(SIGALRM);
	_wakeWaiter();
}
#endif

uint32_t signalmanager::alarm(uint32_t seconds) {
	#if defined(RUDIMENTS_HAVE_CREATETIMERQUEUETIMER) && \
						_WIN32_WINNT>=0x0500
		if (signalhandlerprivate::_timer!=INVALID_HANDLE_VALUE) {
			DeleteTimerQueueTimer(
				NULL,signalhandlerprivate::_timer,NULL);
			signalhandlerprivate::_timer=INVALID_HANDLE_VALUE;
		}
		if (seconds) {
			CreateTimerQueueTimer(
					&signalhandlerprivate::_timer,NULL,
					signalhandlerprivate::_alarmHandler,
					NULL,seconds*1000,
					0,WT_EXECUTEONLYONCE);
		}
		return 0;
	#elif defined(RUDIMENTS_HAVE_ALARM)
		return ::alarm(seconds);
	#else
		RUDIMENTS_SET_ENOSYS
		return 0;
	#endif
}

bool signalmanager::ignoreSignals(signalset *sset) {
	#if defined(RUDIMENTS_HAVE_SETCONSOLECTRLHANDLER) || \
		defined(RUDIMENTS_HAVE_SETUNHANDLEDEXCEPTIONFILTER)
		#ifdef RUDIMENTS_HAVE_CREATETIMERQUEUETIMER
			// block or unblock SIGALRM
			InterlockedExchange(
				&signalhandlerprivate::_alarmblocked,
				sset->getSignalIsInSet(SIGALRM)!=0);
		#endif
		#if defined(RUDIMENTS_HAVE_SETUNHANDLEDEXCEPTIONFILTER)
			// block or unblock the crash signals
			InterlockedExchange(
				&signalhandlerprivate::_crashblocked[SIGABRT],
				sset->getSignalIsInSet(SIGABRT)!=0);
			InterlockedExchange(
				&signalhandlerprivate::_crashblocked[SIGFPE],
				sset->getSignalIsInSet(SIGFPE)!=0);
			InterlockedExchange(
				&signalhandlerprivate::_crashblocked[SIGILL],
				sset->getSignalIsInSet(SIGILL)!=0);
			InterlockedExchange(
				&signalhandlerprivate::_crashblocked[SIGSEGV],
				sset->getSignalIsInSet(SIGSEGV)!=0);
			if (signalhandlerprivate::_crashblocked[SIGABRT] ||
				signalhandlerprivate::_crashblocked[SIGFPE] ||
				signalhandlerprivate::_crashblocked[SIGILL] ||
				signalhandlerprivate::_crashblocked[SIGSEGV]) {
				signalhandlerprivate::_installCrashFilter();
			}
		#endif
		bool	result=true;
		#if defined(RUDIMENTS_HAVE_SETCONSOLECTRLHANDLER)
			// block or unblock Ctrl-C and Ctrl-Break
			InterlockedExchange(
				&signalhandlerprivate::_ctrlblocked[SIGINT],
				sset->getSignalIsInSet(SIGINT)!=0);
			InterlockedExchange(
				&signalhandlerprivate::_ctrlblocked[SIGTERM],
				sset->getSignalIsInSet(SIGTERM)!=0);
			if (signalhandlerprivate::_ctrlblocked[SIGINT] ||
				signalhandlerprivate::_ctrlblocked[SIGTERM]) {
				result=signalhandlerprivate::
						_installCtrlHandler();
			}
		#endif

		// Set the whole mask before anything is delivered, as on Unix,
		// so that a handler runs with the new mask.
		#ifdef RUDIMENTS_HAVE_CREATETIMERQUEUETIMER
			// deliver the pending alarm
			if (!signalhandlerprivate::_alarmblocked &&
				InterlockedExchange(
					&signalhandlerprivate::_alarmpending,
					0)) {
				signalhandlerprivate::_alarmAction();
			}
		#endif
		#if defined(RUDIMENTS_HAVE_SETUNHANDLEDEXCEPTIONFILTER)
			// deliver the pending crash signals
			signalhandlerprivate::_crashDeliver(SIGABRT);
			signalhandlerprivate::_crashDeliver(SIGFPE);
			signalhandlerprivate::_crashDeliver(SIGILL);
			signalhandlerprivate::_crashDeliver(SIGSEGV);
		#endif
		#if defined(RUDIMENTS_HAVE_SETCONSOLECTRLHANDLER)
			// deliver the pending Ctrl-C and Ctrl-Break
			signalhandlerprivate::_ctrlDeliver(SIGINT);
			signalhandlerprivate::_ctrlDeliver(SIGTERM);
		#endif
		return result;
	#elif defined(RUDIMENTS_HAVE_SIGACTION)
		int32_t	result;
		error::clearError();
		do {
			#ifdef RUDIMENTS_HAVE_PTHREAD_SIGMASK
				result=pthread_sigmask(SIG_SETMASK,
						&sset->pvt->_sigset,NULL);
			#else
				result=sigprocmask(SIG_SETMASK,
						&sset->pvt->_sigset,NULL);
			#endif
		} while (result==-1 && error::getErrorNumber()==EINTR &&
						!process::getShutDownFlag());
		return !result;
	#elif defined(RUDIMENTS_HAVE_SIGNAL)
		bool	result=true;
		for (listnode< int32_t > *node=
				sset->pvt->_siglist.getFirst();
				node; node=node->getNext()) {
			result=(result &&
				(signal(node->getValue(),SIG_IGN)!=SIG_ERR));
		}
		return result;
	#else
		RUDIMENTS_SET_ENOSYS
		return false;
	#endif
}

bool signalmanager::waitForSignals(signalset *sset) {
	#ifdef RUDIMENTS_HAVE_KILL
		error::clearError();
		if (!sset) {
			signalset	none;
			sigsuspend(&none.pvt->_sigset);
		} else {
			sigsuspend(&sset->pvt->_sigset);
		}
		return error::getErrorNumber()==EINTR;
	#elif defined(RUDIMENTS_HAVE_SETCONSOLECTRLHANDLER) || \
		defined(RUDIMENTS_HAVE_SETUNHANDLEDEXCEPTIONFILTER)

		// The mask is process-wide, and a wait sets it and restores it,
		// so one thread waits at a time.
		if (InterlockedExchange(&signalhandlerprivate::_waiting,1)) {
			error::setErrorNumber(EBUSY);
			return false;
		}

		// create the event that the handlers set
		if (!signalhandlerprivate::_waitevent) {
			signalhandlerprivate::_waitevent=
					CreateEvent(NULL,FALSE,FALSE,NULL);
			if (!signalhandlerprivate::_waitevent) {
				InterlockedExchange(
					&signalhandlerprivate::_waiting,0);
				error::setErrorNumber(EAGAIN);
				return false;
			}
		}

		// save the current mask
		signalset	saved;
		#if defined(RUDIMENTS_HAVE_SETCONSOLECTRLHANDLER)
			if (signalhandlerprivate::_ctrlblocked[SIGINT]) {
				saved.addSignal(SIGINT);
			}
			if (signalhandlerprivate::_ctrlblocked[SIGTERM]) {
				saved.addSignal(SIGTERM);
			}
		#endif
		#ifdef RUDIMENTS_HAVE_CREATETIMERQUEUETIMER
			if (signalhandlerprivate::_alarmblocked) {
				saved.addSignal(SIGALRM);
			}
		#endif
		#if defined(RUDIMENTS_HAVE_SETUNHANDLEDEXCEPTIONFILTER)
			if (signalhandlerprivate::_crashblocked[SIGABRT]) {
				saved.addSignal(SIGABRT);
			}
			if (signalhandlerprivate::_crashblocked[SIGFPE]) {
				saved.addSignal(SIGFPE);
			}
			if (signalhandlerprivate::_crashblocked[SIGILL]) {
				saved.addSignal(SIGILL);
			}
			if (signalhandlerprivate::_crashblocked[SIGSEGV]) {
				saved.addSignal(SIGSEGV);
			}
		#endif

		// wait with the mask, then restore the saved one
		signalset	none;
		if (!signalhandlerprivate::_waitForSignals(
						(sset)?sset:&none,&saved)) {
			return false;
		}

		// Set this after the restore, as the handlers that it runs can
		// change it.
		error::setErrorNumber(EINTR);
		return true;
	#else
		RUDIMENTS_SET_ENOSYS
		return false;
	#endif
}

bool signalmanager::getBlockedSignals(signalset *sset) {
	#ifdef RUDIMENTS_HAVE_KILL
		int32_t	result;
		error::clearError();
		do {
			result=sigpending(&sset->pvt->_sigset);
		} while (result==-1 && error::getErrorNumber()==EINTR &&
						!process::getShutDownFlag());
		return !result;
	#elif defined(RUDIMENTS_HAVE_SETCONSOLECTRLHANDLER) || \
		defined(RUDIMENTS_HAVE_SETUNHANDLEDEXCEPTIONFILTER)

		sset->removeAllSignals();
		#if defined(RUDIMENTS_HAVE_SETCONSOLECTRLHANDLER)
			// _ctrlHandler sets the pending flag even while the
			// signal is unblocked, for a moment, or until the
			// handler that runs returns.
			if (signalhandlerprivate::_ctrlblocked[SIGINT] &&
				signalhandlerprivate::_ctrlpending[SIGINT]) {
				sset->addSignal(SIGINT);
			}
			if (signalhandlerprivate::_ctrlblocked[SIGTERM] &&
				signalhandlerprivate::_ctrlpending[SIGTERM]) {
				sset->addSignal(SIGTERM);
			}
		#endif
		#ifdef RUDIMENTS_HAVE_CREATETIMERQUEUETIMER
			// _alarmHandler sets the pending flag for a moment even
			// while SIGALRM is unblocked.
			if (signalhandlerprivate::_alarmblocked &&
				signalhandlerprivate::_alarmpending) {
				sset->addSignal(SIGALRM);
			}
		#endif
		#if defined(RUDIMENTS_HAVE_SETUNHANDLEDEXCEPTIONFILTER)
			if (signalhandlerprivate::_crashblocked[SIGABRT] &&
				signalhandlerprivate::_crashpending[SIGABRT]) {
				sset->addSignal(SIGABRT);
			}
			if (signalhandlerprivate::_crashblocked[SIGFPE] &&
				signalhandlerprivate::_crashpending[SIGFPE]) {
				sset->addSignal(SIGFPE);
			}
			if (signalhandlerprivate::_crashblocked[SIGILL] &&
				signalhandlerprivate::_crashpending[SIGILL]) {
				sset->addSignal(SIGILL);
			}
			if (signalhandlerprivate::_crashblocked[SIGSEGV] &&
				signalhandlerprivate::_crashpending[SIGSEGV]) {
				sset->addSignal(SIGSEGV);
			}
		#endif
		return true;
	#else
		RUDIMENTS_SET_ENOSYS
		return false;
	#endif
}

// signalhandler methods
signalhandler::signalhandler() : object() {
	pvt=new signalhandlerprivate;
	pvt->_sset=NULL;
	pvt->_flags=0;
	pvt->_handler=NULL;
}

signalhandler::~signalhandler() {
	// set NOTE in ~threadmutex()
	signalhandlerprivate	*tmppvt=pvt;
	pvt=NULL;
	delete tmppvt;
}

void signalhandler::setHandler(void (*handler)(int32_t)) {
	pvt->_handler=handler;
}

void (*signalhandler::getHandler())(int32_t) {
	return pvt->_handler;
}

void signalhandler::removeAllFlags() {
	pvt->_flags=0;
}

void signalhandler::addFlag(int32_t flag) {
	pvt->_flags|=flag;
}

void signalhandler::removeFlag(int32_t flag) {
	pvt->_flags&=(~flag);
}

int32_t signalhandler::getFlags() {
	return pvt->_flags;
}

void signalhandler::setMask(signalset *sset) {
	pvt->_sset=sset;
}

const signalset *signalhandler::getMask() {
	return pvt->_sset;
}

bool signalhandler::handleSignal(int32_t signum) {
	return handleSignal(signum,NULL);
}

#if defined(RUDIMENTS_HAVE_SETCONSOLECTRLHANDLER)
// the exit code of a process that Ctrl-C or Ctrl-Break ends, which older
// headers do not define
#ifndef STATUS_CONTROL_C_EXIT
	#define STATUS_CONTROL_C_EXIT	((DWORD)0xC000013AL)
#endif

void	(*signalhandlerprivate::_ctrlhandler[NSIG])(int32_t)={NULL};
LONG	signalhandlerprivate::_ctrlblocked[NSIG]={0};
LONG	signalhandlerprivate::_ctrlpending[NSIG]={0};
LONG	signalhandlerprivate::_ctrlrunning[NSIG]={0};
DWORD	signalhandlerprivate::_ctrlowner[NSIG]={0};
LONG	signalhandlerprivate::_ctrlhandlerlock=0;
bool	signalhandlerprivate::_ctrlinstalled=false;

BOOL WINAPI signalhandlerprivate::_ctrlHandler(DWORD ctrltype) {

	// Ctrl-C is SIGINT and Ctrl-Break is SIGTERM
	int32_t	sig=0;
	switch (ctrltype) {
		case CTRL_C_EVENT:
			sig=SIGINT;
			break;
		case CTRL_BREAK_EVENT:
			sig=SIGTERM;
			break;
		case CTRL_CLOSE_EVENT:
		case CTRL_LOGOFF_EVENT:
		case CTRL_SHUTDOWN_EVENT:
		default:
			return TRUE;
	}

	// While the signal is blocked, the event stays pending, and the
	// ignoreSignals() or waitForSignals() call that unblocks it delivers
	// it.
	InterlockedExchange(&_ctrlpending[sig],1);
	return _ctrlRun(sig,true);
}

void signalhandlerprivate::_ctrlDeliver(int32_t sig) {

	// The handler runs on this thread before ignoreSignals() or
	// waitForSignals() returns, as on Unix.
	_ctrlRun(sig,false);
}

BOOL signalhandlerprivate::_ctrlRun(int32_t sig, bool arrived) {

	// An unblock inside the handler, on the thread that runs it, runs the
	// pending event at once, as on Unix, where the unblock replaces the
	// mask that the handler runs with.  A thread writes only its own id or
	// 0 there, so the check needs no lock.
	if (!arrived && _ctrlowner[sig]==GetCurrentThreadId()) {
		return _ctrlCall(sig,arrived);
	}

	// While the handler runs, on another thread or further up this one,
	// an event stays pending, and the thread that runs the handler runs it
	// again after it returns, as on Unix.  Each event sets the pending
	// flag before it tries the running flag, and that thread checks the
	// pending flag again after it clears the running flag, so no event is
	// lost in between.
	BOOL	result=TRUE;
	while (result && !_ctrlblocked[sig] && _ctrlpending[sig] &&
			!InterlockedExchange(&_ctrlrunning[sig],1)) {
		_ctrlowner[sig]=GetCurrentThreadId();
		#ifdef _MSC_VER
			// Clear the flag even if the handler leaves by an
			// unwind.  A function with a __try can hold no C++
			// objects.
			__try {
				result=_ctrlCall(sig,arrived);
			} __finally {
				_ctrlowner[sig]=0;
				InterlockedExchange(&_ctrlrunning[sig],0);
			}
		#else
			result=_ctrlCall(sig,arrived);
			_ctrlowner[sig]=0;
			InterlockedExchange(&_ctrlrunning[sig],0);
		#endif
	}
	return result;
}

BOOL signalhandlerprivate::_ctrlCall(int32_t sig, bool arrived) {

	// Run the handler for each pending event.  The running flag keeps this
	// to one thread, but an install of SIG_IGN clears the pending flag too,
	// so take it with InterlockedExchange.  The handler can change while
	// it runs, so read it again for each event.
	while (!_ctrlblocked[sig] &&
			InterlockedExchange(&_ctrlpending[sig],0)) {

		// ignore the signal
		void	(*handler)(int32_t)=_ctrlhandler[sig];
		if (handler==(void(*)(int32_t))SIG_IGN) {
			continue;
		}

		// With no handler, on the thread of a Ctrl-C or Ctrl-Break,
		// return FALSE, so that Windows ends the process as it does
		// when no handler is set.  On the thread of an unblock, end
		// the process at once, with the exit code that Windows gives a
		// Ctrl-C or Ctrl-Break that no handler takes.  That can be any
		// thread, including a timer thread, so do not use exit() or
		// ExitProcess().
		if (!handler || handler==(void(*)(int32_t))SIG_DFL) {
			if (arrived) {
				return FALSE;
			}
			TerminateProcess(GetCurrentProcess(),
						STATUS_CONTROL_C_EXIT);
			return TRUE;
		}

		handler(sig);
		_wakeWaiter();
	}
	return TRUE;
}

bool signalhandlerprivate::_installCtrlHandler() {
	if (!_ctrlinstalled) {
		_ctrlinstalled=(SetConsoleCtrlHandler(_ctrlHandler,TRUE)==TRUE);
	}
	return _ctrlinstalled;
}
#endif

#if defined(RUDIMENTS_HAVE_SETUNHANDLEDEXCEPTIONFILTER)
// process::raiseSignal() and process::sendSignal() put this value on the
// exceptions that they raise.  It must match the one in process.cpp.
#define CRASHRAISEDMARKER	0x72756469

void	(*signalhandlerprivate::_crashhandler[NSIG])(int32_t)={NULL};
LONG	signalhandlerprivate::_crashblocked[NSIG]={0};
LONG	signalhandlerprivate::_crashpending[NSIG]={0};
DWORD	signalhandlerprivate::_crashtls=TLS_OUT_OF_INDEXES;
LONG	signalhandlerprivate::_crashtlslock=0;
LONG	signalhandlerprivate::_crashhandlerlock=0;

void signalhandlerprivate::_allocCrashTls() {

	// Allocate the slot under a lock, or two first installs at once could
	// both write the index.  The index only goes from TLS_OUT_OF_INDEXES to
	// a real one, and a DWORD read is atomic, so an install that finds a
	// real one takes no lock.  A failed TlsAlloc is tried again at each
	// later install.
	if (_crashtls!=TLS_OUT_OF_INDEXES) {
		return;
	}
	while (InterlockedExchange(&_crashtlslock,1)) {
		Sleep(1);
	}
	if (_crashtls==TLS_OUT_OF_INDEXES) {
		_crashtls=TlsAlloc();
	}
	InterlockedExchange(&_crashtlslock,0);
}

void signalhandlerprivate::_installCrashFilter() {

	// allocate the per-thread handler slot
	_allocCrashTls();

	// This replaces the filter that the program or the C runtime set, and
	// does not call it.  The C runtime's filter acts only on an uncaught
	// C++ throw.
	SetUnhandledExceptionFilter(_crashFilter);
}

void signalhandlerprivate::_crashDeliver(int32_t sig) {

	// A raise runs the handler on this thread before ignoreSignals() or
	// waitForSignals() returns, as on Unix, or ends the process if there
	// is no handler.  Each side takes the pending flag with
	// InterlockedExchange, so only one delivers it.
	if (!_crashblocked[sig] && InterlockedExchange(&_crashpending[sig],0)) {
		process::raiseSignal(sig);
	}
}

int32_t signalhandlerprivate::_crashSignal(DWORD code) {
	switch (code) {
		case EXCEPTION_ACCESS_VIOLATION:
		case EXCEPTION_IN_PAGE_ERROR:
		case EXCEPTION_ARRAY_BOUNDS_EXCEEDED:
		case EXCEPTION_DATATYPE_MISALIGNMENT:
		case EXCEPTION_STACK_OVERFLOW:
			return SIGSEGV;
		case EXCEPTION_ILLEGAL_INSTRUCTION:
		case EXCEPTION_PRIV_INSTRUCTION:
			return SIGILL;
		case EXCEPTION_FLT_DENORMAL_OPERAND:
		case EXCEPTION_FLT_DIVIDE_BY_ZERO:
		case EXCEPTION_FLT_INEXACT_RESULT:
		case EXCEPTION_FLT_INVALID_OPERATION:
		case EXCEPTION_FLT_OVERFLOW:
		case EXCEPTION_FLT_STACK_CHECK:
		case EXCEPTION_FLT_UNDERFLOW:
		case EXCEPTION_INT_DIVIDE_BY_ZERO:
		case EXCEPTION_INT_OVERFLOW:
			return SIGFPE;
		case 0xE06D7363:
			// uncaught c++ throw, or process::raiseSignal(SIGABRT)
			// or process::sendSignal(SIGABRT)
			return SIGABRT;
	}
	return 0;
}

LONG WINAPI signalhandlerprivate::_crashFilter(
					struct _EXCEPTION_POINTERS *ei) {
	return _crashDispatch(ei,NULL);
}

LONG signalhandlerprivate::_crashDispatch(EXCEPTION_POINTERS *ei,
						crashstate *outer) {

	// abort() and raise() go through the CRT, which ends the process
	// with exit code 3, so a SIGABRT handler is only reached by an
	// uncaught C++ throw, or by process::raiseSignal() or
	// process::sendSignal(), which raise the same exception code.
	EXCEPTION_RECORD	*record=ei->ExceptionRecord;
	int32_t	sig=_crashSignal(record->ExceptionCode);
	if (!sig) {
		return EXCEPTION_CONTINUE_SEARCH;
	}

	// tell a raise from a real fault
	bool	raised=(record->NumberParameters==1 &&
			record->ExceptionInformation[0]==CRASHRAISEDMARKER);

	// While the signal is blocked, a raise or a send of it stays pending,
	// and the ignoreSignals() or waitForSignals() call that unblocks it
	// runs the handler.  Set the flag before the second check, as
	// _alarmHandler does, so that either that call or this one delivers
	// it.  A real fault or a C++ throw of a blocked signal ends the
	// process.
	if (_crashblocked[sig]) {
		if (!raised) {
			return EXCEPTION_CONTINUE_SEARCH;
		}
		InterlockedExchange(&_crashpending[sig],1);
		if (_crashblocked[sig] ||
			!InterlockedExchange(&_crashpending[sig],0)) {
			return EXCEPTION_CONTINUE_EXECUTION;
		}
	}

	// The filter of each outer frame also sees a fault that an inner
	// frame passes on, so start from the innermost handler on this thread.
	// TlsGetValue clears the last error, so keep it.
	if (_crashtls!=TLS_OUT_OF_INDEXES) {
		DWORD	err=GetLastError();
		crashstate	*inner=(crashstate *)TlsGetValue(_crashtls);
		SetLastError(err);
		if (inner) {
			outer=inner;
		}
	}

	// While the signal's handler runs on this thread, a raise of the
	// signal waits until the handler returns, and a real fault of it
	// ends the process, as on Unix.  A C++ throw is never held back,
	// as abort() unblocks SIGABRT on Unix.  Without the per-thread slot,
	// _crashCall gives the handler no frame, and either one ends the
	// process.
	for (crashstate *s=outer; s; s=s->outer) {
		if (s->sig==sig && (sig!=SIGABRT || raised)) {
			if (raised) {
				s->pending=true;
				return EXCEPTION_CONTINUE_EXECUTION;
			}
			return EXCEPTION_CONTINUE_SEARCH;
		}
	}

	// run the handler, and again after each raise that waited
	crashstate	st;
	st.sig=sig;
	st.outer=outer;
	do {
		void	(*handler)(int32_t)=_crashhandler[sig];

		// With no handler, pass the exception on, so that Windows ends
		// the process with the exception code.  A crash signal cannot
		// be ignored, so SIG_IGN acts as SIG_DFL.
		if (!handler ||
			handler==(void(*)(int32_t))SIG_DFL ||
			handler==(void(*)(int32_t))SIG_IGN) {
			return EXCEPTION_CONTINUE_SEARCH;
		}

		st.pending=false;
		_crashCall(handler,sig,&st);
	} while (st.pending);
	_wakeWaiter();
	return EXCEPTION_CONTINUE_EXECUTION;
}

void signalhandlerprivate::_crashCall(void (*handler)(int32_t),
					int32_t sig,
					crashstate *st) {
	#ifdef _MSC_VER
		// Without the slot, the filter of an outer frame cannot see
		// that this handler runs, and would run it again for a real
		// fault inside it.  So run it with no frame, and then a crash
		// inside it ends the process, as in a gcc build.
		DWORD	tls=_crashtls;
		if (tls==TLS_OUT_OF_INDEXES) {
			handler(sig);
			return;
		}

		// track the innermost handler on this thread
		TlsSetValue(tls,st);

		// Windows never passes a crash inside the handler to the
		// unhandled exception filter, so this frame's filter dispatches
		// it, on the faulting stack.  A function with a __try can hold
		// no C++ objects.
		__try {
			__try {
				handler(sig);
			} __except(_crashDispatch(
					GetExceptionInformation(),st)) {
			}
		} __finally {
			// Pop on an unwind past this frame too, or the next
			// crash would see a handler that no longer runs.
			TlsSetValue(tls,st->outer);
		}
	#else
		handler(sig);
	#endif
}
#endif

bool signalhandler::handleSignal(int32_t signum, signalhandler *oldhandler) {
	#if defined(RUDIMENTS_HAVE_SETCONSOLECTRLHANDLER) || \
		defined(RUDIMENTS_HAVE_SETUNHANDLEDEXCEPTIONFILTER)
		#ifdef RUDIMENTS_HAVE_CREATETIMERQUEUETIMER
			if (signum==SIGALRM) {
				// copy handler, return previous
				// Swap under a lock, or two installs at once
				// could both get back the same previous
				// handler.
				while (InterlockedExchange(
						&signalhandlerprivate::
						_alarmhandlerlock,1)) {
					Sleep(1);
				}
				void	(*prev)(int32_t)=
					signalhandlerprivate::_alarmhandler;
				signalhandlerprivate::_alarmhandler=
						pvt->_handler;
				InterlockedExchange(&signalhandlerprivate::
						_alarmhandlerlock,0);
				if (oldhandler) {
					oldhandler->pvt->_handler=prev;
				}
				return true;
			}
		#endif
		void	(*prev)(int32_t)=NULL;
		switch (signum) {
			#if defined(RUDIMENTS_HAVE_SETCONSOLECTRLHANDLER)
			case SIGINT:
			case SIGTERM:
				// copy handler, return previous
				// Swap under a lock, as for SIGALRM.
				while (InterlockedExchange(
						&signalhandlerprivate::
						_ctrlhandlerlock,1)) {
					Sleep(1);
				}
				prev=signalhandlerprivate::
						_ctrlhandler[signum];
				signalhandlerprivate::_ctrlhandler[signum]=
						pvt->_handler;
				InterlockedExchange(&signalhandlerprivate::
						_ctrlhandlerlock,0);
				if (oldhandler) {
					oldhandler->pvt->_handler=prev;
				}

				// As on Unix, SIG_IGN discards a pending
				// signal.
				if (pvt->_handler==
						(void(*)(int32_t))SIG_IGN) {
					InterlockedExchange(
						&signalhandlerprivate::
						_ctrlpending[signum],0);
				}

				// A new process group, or an ssh session,
				// starts with Ctrl-C disabled, and then
				// Ctrl-C reaches no handler and does not end
				// the process.  Enable it, unless SIGINT is
				// ignored.
				if (signum==SIGINT && pvt->_handler!=
						(void(*)(int32_t))SIG_IGN) {
					SetConsoleCtrlHandler(
						(PHANDLER_ROUTINE)NULL,FALSE);
				}

				return signalhandlerprivate::
						_installCtrlHandler();
			#endif
			#if defined(RUDIMENTS_HAVE_SETUNHANDLEDEXCEPTIONFILTER)
			case SIGABRT:
			case SIGFPE:
			case SIGILL:
			case SIGSEGV:
				// Swap the handler under a lock, or two
				// installs at once could both get back the
				// same previous handler.
				while (InterlockedExchange(
						&signalhandlerprivate::
						_crashhandlerlock,1)) {
					Sleep(1);
				}
				prev=signalhandlerprivate::
						_crashhandler[signum];
				signalhandlerprivate::_crashhandler[signum]=
						pvt->_handler;
				InterlockedExchange(&signalhandlerprivate::
						_crashhandlerlock,0);
				if (oldhandler) {
					oldhandler->pvt->_handler=prev;
				}

				signalhandlerprivate::_installCrashFilter();
				return true;
			#endif
		}
		if (oldhandler) {
			oldhandler->pvt->_handler=NULL;
		}
		RUDIMENTS_SET_ENOSYS
		return false;
	#elif defined(RUDIMENTS_HAVE_SIGACTION)
		struct sigaction	oldaction;
		int32_t			result;
		if (pvt->_sset) {
			bytestring::copy(&pvt->_handlerstruct.sa_mask,
						&pvt->_sset->pvt->_sigset,
						sizeof(sigset_t));
		} else {
			sigemptyset(&pvt->_handlerstruct.sa_mask);
		}
		pvt->_handlerstruct.sa_flags=pvt->_flags;
		#ifdef RUDIMENTS_SIGNAL_HANDLER_INT
			pvt->_handlerstruct.sa_handler=
					(void(*)(int))pvt->_handler;
		#else
			pvt->_handlerstruct.sa_handler=
					(void(*)(void))pvt->_handler;
		#endif
		error::clearError();
		do {
			result=sigaction(signum,&pvt->_handlerstruct,
								&oldaction);
		} while (result==-1 && error::getErrorNumber()==EINTR &&
						!process::getShutDownFlag());
		if (oldhandler) {
			oldhandler->pvt->_handlerstruct=oldaction;
		}
		return !result;
	#elif defined(RUDIMENTS_HAVE_SIGNAL)
		void (*prev)(int)=signal(signum,pvt->_handler);
		if (oldhandler) {
			oldhandler->pvt->_handler=prev;
		}
		return (prev!=SIG_ERR);
	#else
		RUDIMENTS_SET_ENOSYS
		return false;
	#endif
}

bool signalhandler::supportsSignalHandlerParameter() {
	#ifdef RUDIMENTS_SIGNAL_HANDLER_INT
		return true;
	#else
		return false;
	#endif
}
