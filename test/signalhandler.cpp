// Copyright (c) David Muse
// See the file COPYING for more information

#include <rudiments/signalclasses.h>
#include <rudiments/process.h>
#include <rudiments/stringbuffer.h>
#include <rudiments/charstring.h>
#include <rudiments/bytestring.h>
#include <rudiments/directory.h>
#include <rudiments/permissions.h>
#include <rudiments/file.h>
#include <rudiments/snooze.h>
#include <rudiments/error.h>
#include <rudiments/stdio.h>
#include "test.cpp"
#ifdef _WIN32
	#include <intrin.h>
	#include <windows.h>
#endif

// the child creates this file once its handler is set
#define READYFILE	"signalhandlerready"

// the child creates this file to show that it got past a point, and the
// parent removes it
#define MARKFILE	"signalhandlermark"

// Both names end with the parent's process id, so that two runs in one
// directory do not share the files.
const char *fileName(stringbuffer *name, const char *base, pid_t parentpid) {
	name->append(base)->append('.')->append((int64_t)parentpid);
	return name->getString();
}

// the name of a file, in the parent
const char *parentFileName(stringbuffer *name, const char *base) {
	return fileName(name,base,process::getProcessId());
}

// the name of a file, in the child
const char *childFileName(stringbuffer *name, const char *base) {
	return fileName(name,base,process::getParentProcessId());
}

// the exit code of a child that no signal ended
#define NOSIGNAL	99

// the exit code of a child that could not use up the per-thread slots
#define TLSLEFT		98

// send signal 0 to the child, which only checks that it runs
#define SIGNAL0		-1

#ifdef _WIN32
	// exit codes of a process that Ctrl-C, Ctrl-Break or a crash ends
	#define CTRLCEXIT	((int32_t)0xC000013A)
	#define SEGVEXIT	((int32_t)0xC0000005)
	#define FPEEXIT		((int32_t)0xC0000094)
	#define ILLEXIT		((int32_t)0xC000001D)
	#define ABRTEXIT	((int32_t)0xE06D7363)
#endif

// the signal that the handler got
volatile int32_t	gotsig=0;
void recordSignal(int32_t sig) {
	gotsig=sig;
}

// the signal that a handler that should not run got
volatile int32_t	gotother=0;
void recordOtherSignal(int32_t sig) {
	gotother=sig;
}

void handleCrashSignal(int32_t sig) {
	// A crash handler that returns after a real fault runs again and
	// again on Windows, so end the process here, with the signal it got
	// as the exit code.
	process::exitImmediately(sig);
}

// the last signal that countCrashSignal got, and how often it ran
volatile int32_t	crashgot=0;
volatile int32_t	crashcount=0;

// whether every raise that a handler made returned true
volatile bool		nestedok=true;

// a crash handler that returns, which runs once for a raised or sent signal
void countCrashSignal(int32_t sig) {
	crashgot=sig;
	crashcount++;
}

pid_t	childpid=-1;
bool	timedout=false;
void handleTimeout(int32_t sig) {
	timedout=true;
	if (childpid>0) {
		process::sendSignal(childpid,SIGKILL);
	}
}

bool waitForReady() {
	stringbuffer	name;
	parentFileName(&name,READYFILE);
	for (uint16_t i=0; i<100; i++) {
		if (file::exists(name.getString())) {
			return true;
		}
		snooze::microsnooze(0,100000);
	}
	return false;
}

bool runChild(const char *cmd,
			const char *mode,
			int32_t sig,
			bool detached,
			int32_t killedby,
			int32_t exitstatus) {

	stringbuffer	readyname;
	parentFileName(&readyname,READYFILE);
	file::remove(readyname.getString());

	// Send the signal to the child alone, never raise it, which on
	// Windows reaches every process on the console.
	const char	*args[]={"signalhandler",mode,NULL};
	childpid=process::spawn(cmd,args,detached);
	if (childpid==-1) {
		return false;
	}

	// The parent's own alarm kills a child that outlives it, so a broken
	// handler in the child fails the test rather than hanging it.
	signalmanager::alarm(60);

	// send the signal
	bool	sent=true;
	if (sig) {
		sent=(waitForReady() &&
			process::sendSignal(childpid,
					(sig==SIGNAL0)?0:sig));
		if (!sent) {
			process::sendSignal(childpid,SIGKILL);
		}
	}

	// wait for the child
	#ifdef _WIN32
		int32_t	status=-1;
		bool	waited=process::wait(childpid,&status);
	#else
		childstatechange	state=EXIT_CHILDSTATECHANGE;
		int32_t			status=-1;
		int32_t			signum=0;
		bool	waited=(process::getChildStateChange(
						childpid,true,true,true,
						&state,&status,&signum,
						NULL)==childpid);
	#endif
	signalmanager::alarm(0);
	file::remove(readyname.getString());
	if (!sent || !waited || timedout) {
		return false;
	}

	// signal 0 finds no process that has ended
	if (sig==SIGNAL0 && process::sendSignal(childpid,0)) {
		return false;
	}

	// check how the child ended
	#ifdef _WIN32
		if (killedby==SIGINT || killedby==SIGTERM) {
			return (status==CTRLCEXIT);
		}
		if (killedby==SIGSEGV) {
			return (status==SEGVEXIT);
		}
		if (killedby==SIGFPE) {
			return (status==FPEEXIT);
		}
		if (killedby==SIGILL) {
			return (status==ILLEXIT);
		}
		if (killedby==SIGABRT) {
			return (status==ABRTEXIT);
		}
		return (status==exitstatus);
	#else
		if (killedby) {
			return (state==TERMINATED_CHILDSTATECHANGE &&
							signum==killedby);
		}
		return (state==EXIT_CHILDSTATECHANGE && status==exitstatus);
	#endif
}

// how many signals the parent got in the raise cases, never reset
volatile int32_t	parentgot=0;
void countParentSignal(int32_t sig) {
	parentgot++;
}

// A child that raises a signal in itself shares the parent's console, so
// the parent must get no signal.
bool runRaiseChild(const char *cmd, const char *mode, int32_t killedby) {
	int32_t	before=parentgot;
	bool	result=runChild(cmd,mode,0,false,killedby,0);
	#ifdef _WIN32
		// the parent's handler runs on its own thread, so give it time
		snooze::macrosnooze(1);
	#endif
	return (result && parentgot==before);
}

// A child that makes the mark file must also end as the mode expects.
bool runMarkChild(const char *cmd, const char *mode, int32_t killedby) {
	stringbuffer	markname;
	parentFileName(&markname,MARKFILE);
	file::remove(markname.getString());
	bool	result=runChild(cmd,mode,0,true,killedby,0);
	bool	marked=file::exists(markname.getString());
	file::remove(markname.getString());
	return (result && marked);
}

void createReadyFile() {
	stringbuffer	name;
	childFileName(&name,READYFILE);
	file::createFile(name.getString(),
			permissions::parsePermString("rw-------"));
}

void createMarkFile() {
	stringbuffer	name;
	childFileName(&name,MARKFILE);
	file::createFile(name.getString(),
			permissions::parsePermString("rw-------"));
}

void waitForSignal() {
	for (uint16_t i=0; i<10 && !gotsig; i++) {
		snooze::macrosnooze(1);
	}
}

void waitForCrashSignal() {
	for (uint16_t i=0; i<10 && !crashcount; i++) {
		snooze::macrosnooze(1);
	}
}

void waitForShutDownFlag() {
	for (uint16_t i=0; i<10 && !process::getShutDownFlag(); i++) {
		snooze::macrosnooze(1);
	}
}

void setDeletedHandler(void (*handler)(int32_t), int32_t sig) {

	// set a handler, then delete the object
	signalhandler	*deleted=new signalhandler;
	deleted->setHandler(handler);
	deleted->handleSignal(sig);
	delete deleted;

	// fill the freed memory with junk
	for (uint16_t i=1; i<=64; i++) {
		byte_t	*junk=new byte_t[i*8];
		bytestring::set(junk,0xa5,i*8);
	}
}

void setHandler(void (*handler)(int32_t), int32_t sig) {
	signalhandler	hndlr;
	hndlr.setHandler(handler);
	hndlr.handleSignal(sig);
}

void setAllHandlers(void (*handler)(int32_t)) {
	setHandler(handler,SIGSEGV);
	setHandler(handler,SIGFPE);
	setHandler(handler,SIGILL);
	setHandler(handler,SIGABRT);
}

void ignoreOnly(int32_t sig) {
	signalset	ignoreset;
	ignoreset.addSignal(sig);
	signalmanager::ignoreSignals(&ignoreset);
}

// the signal that a mode name ends with
int32_t modeSignal(const char *mode) {
	const char	*name=charstring::findLast(mode,'-')+1;
	if (!charstring::compare(name,"segv")) {
		return SIGSEGV;
	}
	if (!charstring::compare(name,"fpe")) {
		return SIGFPE;
	}
	if (!charstring::compare(name,"ill")) {
		return SIGILL;
	}
	return SIGABRT;
}

// make a real fault on Windows, not a raise
void fault(int32_t sig) {
	#ifdef _WIN32
		volatile int32_t	*badptr=NULL;
		volatile int32_t	zero=0;
		volatile int32_t	result;
		switch (sig) {
			case SIGSEGV:
				*badptr=1;
				break;
			case SIGFPE:
				result=1/zero;
				// use the result
				if (result==2) {
					process::exitImmediately(NOSIGNAL);
				}
				break;
			case SIGILL:
				__ud2();
				break;
			case SIGABRT:
				throw 1;
		}
	#else
		process::raiseSignal(sig);
	#endif
}

// The child of a ctrlc-* or ctrlbreak-* mode.  Ctrl-C is SIGINT and
// Ctrl-Break is SIGTERM.  Returns the exit code, which is 0 when the
// signal had the effect that the mode expects, and a mode that expects
// the signal to end the process returns NOSIGNAL if it did not.
int32_t ctrlMode(const char *mode) {

	// the signal that the parent sends, and the other one
	bool		ctrlc=!charstring::compare(mode,"ctrlc-",6);
	int32_t		sig=(ctrlc)?SIGINT:SIGTERM;
	int32_t		other=(ctrlc)?SIGTERM:SIGINT;
	const char	*what=mode+((ctrlc)?6:10);

	// keep the handlers alive, as a program that sets them does
	signalhandler	hndlr;
	signalhandler	otherhndlr;
	void		(*dfl)(int32_t)=(void(*)(int32_t))SIG_DFL;
	void		(*ign)(int32_t)=(void(*)(int32_t))SIG_IGN;

	if (!charstring::compare(what,"none")) {

		// the signal should end this process

	} else if (!charstring::compare(what,"default")) {

		// the signal should end this process
		hndlr.setHandler(dfl);
		hndlr.handleSignal(sig);

	} else if (!charstring::compare(what,"ignore")) {

		// ignore the signal
		hndlr.setHandler(ign);
		hndlr.handleSignal(sig);
		createReadyFile();
		snooze::macrosnooze(3);
		return 0;

	} else if (!charstring::compare(what,"handler")) {

		// handle the signal
		hndlr.setHandler(recordSignal);
		hndlr.handleSignal(sig);
		createReadyFile();
		waitForSignal();
		return (gotsig==sig)?0:NOSIGNAL;

	} else if (!charstring::compare(what,"deleted")) {

		// handle the signal with a deleted handler
		setDeletedHandler(recordSignal,sig);
		createReadyFile();
		waitForSignal();
		return (gotsig==sig)?0:NOSIGNAL;

	} else if (!charstring::compare(what,"both")) {

		// only the handler of the signal should run
		hndlr.setHandler((ctrlc)?recordSignal:recordOtherSignal);
		hndlr.handleSignal(SIGINT);
		otherhndlr.setHandler((ctrlc)?recordOtherSignal:recordSignal);
		otherhndlr.handleSignal(SIGTERM);
		createReadyFile();
		waitForSignal();
		return (gotsig==sig && !gotother)?0:NOSIGNAL;

	} else if (!charstring::compare(what,"ignoreother")) {

		// the signal should end this process
		hndlr.setHandler(ign);
		hndlr.handleSignal(other);

	} else if (!charstring::compare(what,"handlerother")) {

		// the signal should end this process, and not run the handler
		hndlr.setHandler(recordSignal);
		hndlr.handleSignal(other);

	} else if (!charstring::compare(what,"ignoresigs")) {

		// ignore the signal
		ignoreOnly(sig);
		createReadyFile();
		snooze::macrosnooze(3);
		return 0;

	} else if (!charstring::compare(what,"ignoresigsother")) {

		// the signal should end this process
		ignoreOnly(other);

	} else if (!charstring::compare(what,"shutdownflag")) {

		// the signal should set the shut down flag
		process::setShutDownFlagOnShutDown();
		createReadyFile();
		waitForShutDownFlag();
		return (process::getShutDownFlag())?0:NOSIGNAL;
	}

	// wait for the signal to end this process
	createReadyFile();
	snooze::macrosnooze(10);
	return NOSIGNAL;
}

// The child of a crashraise-*, crashsend-*, crashraiseret-* or
// crashsendret-* mode.  It sets handlers for all four crash signals, then
// raises the signal that the mode names in itself, or waits for the parent
// to send it.  Returns the exit code, which is 0 when a handler that
// returns ran once, and NOSIGNAL if it did not.  The other modes expect
// the handler to end the process.
int32_t crashSignalMode(const char *mode) {

	int32_t	sig=modeSignal(mode);
	bool	raised=false;

	if (!charstring::compare(mode,"crashraise-",11)) {

		// the handler should end this process with the signal as the
		// exit code
		setAllHandlers(handleCrashSignal);
		process::raiseSignal(sig);

	} else if (!charstring::compare(mode,"crashsend-",10)) {

		// the handler should end this process with the signal as the
		// exit code
		setAllHandlers(handleCrashSignal);
		createReadyFile();
		snooze::macrosnooze(10);

	} else if (!charstring::compare(mode,"crashraiseret-",14)) {

		// the handler should run once, and the raise should return
		setAllHandlers(countCrashSignal);
		raised=process::raiseSignal(sig);
		return (raised && crashgot==sig && crashcount==1)?
							0:NOSIGNAL;

	} else if (!charstring::compare(mode,"crashsendret-",13)) {

		// the handler should run once, so wait for more calls
		setAllHandlers(countCrashSignal);
		createReadyFile();
		waitForCrashSignal();
		snooze::macrosnooze(1);
		return (crashgot==sig && crashcount==1)?0:NOSIGNAL;
	}
	return NOSIGNAL;
}

// the signal that faultInHandler makes a fault of
volatile int32_t	faultsig=0;

// raise SIGSEGV, whose handler should run at once
void raiseSegvFromHandler(int32_t sig) {
	if (!process::raiseSignal(SIGSEGV)) {
		nestedok=false;
	}
	if (crashcount!=1) {
		nestedok=false;
	}
}

// count the signal, then raise it once more, which waits for this handler
// to return
void raiseSameFromHandler(int32_t sig) {
	crashcount++;
	if (crashcount==1) {
		if (!process::raiseSignal(sig) || crashcount!=1) {
			nestedok=false;
		}
	}
}

// count the signal, then raise the next one down: SIGFPE, SIGILL, SIGSEGV
void raiseNextFromHandler(int32_t sig) {
	crashcount++;
	int32_t	next=0;
	if (sig==SIGFPE) {
		next=SIGILL;
	} else if (sig==SIGILL) {
		next=SIGSEGV;
	}
	if (next && !process::raiseSignal(next)) {
		nestedok=false;
	}
}

// make a fault of another signal
void faultInHandler(int32_t sig) {
	fault(faultsig);
}

// make a fault of the same signal
void faultSameInHandler(int32_t sig) {
	fault(sig);
}

// make the signal end the process, raise it, then mark that the raise
// returned
void raiseDefaultAndMark(int32_t sig) {
	setHandler((void(*)(int32_t))SIG_DFL,sig);
	process::raiseSignal(sig);
	createMarkFile();
}

// throw and catch inside the handler
#ifdef _MSC_VER
	// this program is built without /EHsc, which is enough for a catch in
	// the function that throws
	#pragma warning(disable:4530)
#endif
void throwAndCatch(int32_t sig) {
	try {
		throw 1;
	} catch (int) {
		crashcount++;
	}
}

#ifdef _WIN32
// throw out of the handler on the first run, end the process on the second
void throwOnce(int32_t sig) {
	crashcount++;
	if (crashcount==1) {
		throw 1;
	}
	process::exitImmediately(sig);
}
#endif

#ifdef _WIN32
// the handlers of a faultnested or faultmiddle mode: each raises the next
// signal, SIGSEGV then SIGFPE then SIGILL, and the last makes a real fault
volatile int32_t	nestedruns[3]={0,0,0};
volatile int32_t	nestedlast=0;
volatile int32_t	nestedfault=0;

int32_t nestedIndex(int32_t sig) {
	return (sig==SIGSEGV)?0:((sig==SIGFPE)?1:2);
}

int32_t nestedNext(int32_t sig) {
	return (sig==SIGSEGV)?SIGFPE:((sig==SIGFPE)?SIGILL:SIGSEGV);
}

// end this process with NOSIGNAL if the handler runs a second time
void faultNestedHandler(int32_t sig) {
	nestedruns[nestedIndex(sig)]++;
	if (nestedruns[nestedIndex(sig)]>1) {
		process::exitImmediately(NOSIGNAL);
	}
	if (sig==nestedlast) {
		fault(nestedfault);
	} else {
		process::raiseSignal(nestedNext(sig));
	}
}

// set the handler of each signal that the chain from first to last uses
void setNestedChain(int32_t first, int32_t last, int32_t fltsig) {
	nestedlast=last;
	nestedfault=fltsig;
	int32_t	sig=first;
	while (true) {
		setHandler(faultNestedHandler,sig);
		if (sig==last) {
			break;
		}
		sig=nestedNext(sig);
	}
}

// how often the SIGFPE and SIGSEGV handlers of a raiseback or stale mode ran
volatile int32_t	fperuns=0;
volatile int32_t	segvruns=0;

// raise SIGSEGV on the first run, end the process on a third
void raisebackFpe(int32_t sig) {
	fperuns++;
	if (fperuns>2) {
		process::exitImmediately(NOSIGNAL);
	}
	if (fperuns==1) {
		if (!process::raiseSignal(SIGSEGV) || fperuns!=1) {
			nestedok=false;
		}
	}
}

// raise SIGFPE, which returns at once while the SIGFPE handler runs
void raisebackSegv(int32_t sig) {
	segvruns++;
	if (segvruns>1) {
		process::exitImmediately(NOSIGNAL);
	}
	if (!process::raiseSignal(SIGFPE) || fperuns!=1) {
		nestedok=false;
	}
}

// the per-thread slots of a noslot mode
DWORD	tlsslots[2048];

// take every free per-thread slot, and return how many, or -1 if they
// never ran out
int32_t useAllTlsSlots() {
	for (int32_t i=0; i<2048; i++) {
		tlsslots[i]=TlsAlloc();
		if (tlsslots[i]==TLS_OUT_OF_INDEXES) {
			return i;
		}
	}
	return -1;
}

// free the first count slots that useAllTlsSlots took
void freeTlsSlots(int32_t count) {
	for (int32_t i=0; i<count; i++) {
		TlsFree(tlsslots[i]);
	}
}
#endif

#ifdef _MSC_VER
// make a fault that the handler's own __try catches
void faultInOwnTry(int32_t sig) {
	__try {
		fault(SIGSEGV);
	} __except(EXCEPTION_EXECUTE_HANDLER) {
		crashcount++;
	}
}

// the filter of staleRaise catches only the fault that the handler makes
volatile int32_t	stalefault=0;
volatile int32_t	stalecaught=0;

LONG staleFilter() {
	return (stalefault)?EXCEPTION_EXECUTE_HANDLER:
				EXCEPTION_CONTINUE_SEARCH;
}

// raise SIGSEGV inside a __try that catches only the fault of its handler
__declspec(noinline) void staleRaise() {
	__try {
		if (!process::raiseSignal(SIGSEGV)) {
			nestedok=false;
		}
	} __except(staleFilter()) {
		stalefault=0;
		stalecaught++;
	}
}

// fault on the first run, which staleRaise catches, and end the process on
// a third
void staleSegv(int32_t sig) {
	segvruns++;
	if (segvruns>2) {
		process::exitImmediately(NOSIGNAL);
	}
	if (segvruns==1) {
		stalefault=1;
		fault(SIGSEGV);
	}
}

// raise SIGSEGV twice from the same call path
void staleFpe(int32_t sig) {
	fperuns++;
	if (fperuns>1) {
		process::exitImmediately(NOSIGNAL);
	}
	staleRaise();
	staleRaise();
}
#endif

// The child of a crash-nested-* mode.  A handler of one crash signal makes
// another crash, then the mode checks what ran.  Returns the exit code,
// which is 0 when the crash had the effect that the mode expects, and
// NOSIGNAL if it did not.  A mode that expects the crash to end the process
// returns NOSIGNAL if it did not.  The noslot mode returns TLSLEFT if it
// could not use up the per-thread slots.
int32_t crashNestedMode(const char *mode) {

	const char	*what=mode+13;
	int32_t		sig=modeSignal(mode);
	void		(*dfl)(int32_t)=(void(*)(int32_t))SIG_DFL;
	bool		raised=false;

	if (!charstring::compare(what,"other")) {

		// the SIGSEGV handler should have run when the raise returns
		setHandler(raiseSegvFromHandler,SIGFPE);
		setHandler(countCrashSignal,SIGSEGV);
		raised=process::raiseSignal(SIGFPE);
		return (raised && nestedok && crashgot==SIGSEGV &&
						crashcount==1)?0:NOSIGNAL;

	} else if (!charstring::compare(what,"same-",5)) {

		// the handler should have run twice when the raise returns
		setHandler(raiseSameFromHandler,sig);
		raised=process::raiseSignal(sig);
		return (raised && nestedok && crashcount==2)?0:NOSIGNAL;

	} else if (!charstring::compare(what,"fault-",6)) {

		// the handler of the fault should end this process with the
		// signal as the exit code
		int32_t	other=(sig==SIGSEGV)?SIGFPE:SIGSEGV;
		faultsig=sig;
		setHandler(faultInHandler,other);
		setHandler(handleCrashSignal,sig);
		process::raiseSignal(other);
		return NOSIGNAL;

	} else if (!charstring::compare(what,"twolevels")) {

		// all three handlers should have run when the raise returns
		setHandler(raiseNextFromHandler,SIGFPE);
		setHandler(raiseNextFromHandler,SIGILL);
		setHandler(raiseNextFromHandler,SIGSEGV);
		raised=process::raiseSignal(SIGFPE);
		return (raised && nestedok && crashcount==3)?0:NOSIGNAL;

	} else if (!charstring::compare(what,"default-",8)) {

		// the raise in the handler should return, then the signal
		// should end this process
		setHandler(raiseDefaultAndMark,sig);
		process::raiseSignal(sig);
		return NOSIGNAL;

	} else if (!charstring::compare(what,"otherdefault")) {

		// the raise in the handler should end this process
		setHandler(dfl,SIGSEGV);
		setHandler(raiseSegvFromHandler,SIGFPE);
		process::raiseSignal(SIGFPE);
		return NOSIGNAL;

	} else if (!charstring::compare(what,"catch")) {

		// the handler catches its own throw, so no other handler runs
		setHandler(throwAndCatch,SIGSEGV);
		setHandler(recordOtherSignal,SIGABRT);
		raised=process::raiseSignal(SIGSEGV);
		return (raised && crashcount==1 && !gotother)?0:NOSIGNAL;

	#ifdef _WIN32
	} else if (!charstring::compare(what,"throwabrt")) {

		// the handler should run again, and end this process with
		// exit code SIGABRT
		setHandler(throwOnce,SIGABRT);
		fault(SIGABRT);
		return NOSIGNAL;

	} else if (!charstring::compare(what,"faultsame-",10)) {

		// the fault in the handler should end this process
		setHandler(faultSameInHandler,sig);
		fault(sig);
		return NOSIGNAL;

	} else if (!charstring::compare(what,"faultnested2-",13)) {

		// the fault in the inner handler should end this process
		setNestedChain(nestedNext(nestedNext(sig)),sig,sig);
		process::raiseSignal(nestedNext(nestedNext(sig)));
		return NOSIGNAL;

	} else if (!charstring::compare(what,"faultnested3-",13)) {

		// the fault in the innermost handler should end this process
		setNestedChain(nestedNext(sig),sig,sig);
		process::raiseSignal(nestedNext(sig));
		return NOSIGNAL;

	} else if (!charstring::compare(what,"faultmiddle3")) {

		// the fault of the middle signal, in the innermost handler,
		// should end this process
		setNestedChain(SIGFPE,SIGSEGV,SIGILL);
		process::raiseSignal(SIGFPE);
		return NOSIGNAL;

	} else if (!charstring::compare(what,"raiseback")) {

		// the SIGFPE handler should run twice when the raise returns
		setHandler(raisebackFpe,SIGFPE);
		setHandler(raisebackSegv,SIGSEGV);
		raised=process::raiseSignal(SIGFPE);
		return (raised && nestedok && fperuns==2 &&
						segvruns==1)?0:NOSIGNAL;

	} else if (!charstring::compare(what,"noslot")) {

		// with no per-thread slot free when the handlers are set, the
		// raise inside the SIGILL handler should end this process,
		// and the SIGSEGV handler should not run
		int32_t	taken=useAllTlsSlots();
		if (taken==-1) {
			return TLSLEFT;
		}
		setNestedChain(SIGILL,SIGSEGV,SIGFPE);
		freeTlsSlots(taken);
		process::raiseSignal(SIGILL);
		return NOSIGNAL;
	#endif

	#ifdef _MSC_VER
	} else if (!charstring::compare(what,"seh")) {

		// the handler's own __try should catch the fault, so no other
		// handler runs
		setHandler(faultInOwnTry,SIGFPE);
		setHandler(recordOtherSignal,SIGSEGV);
		raised=process::raiseSignal(SIGFPE);
		return (raised && crashcount==1 && !gotother)?0:NOSIGNAL;

	} else if (!charstring::compare(what,"stale")) {

		// the SIGSEGV handler should run again after the program
		// caught its fault
		setHandler(staleFpe,SIGFPE);
		setHandler(staleSegv,SIGSEGV);
		raised=process::raiseSignal(SIGFPE);
		return (raised && nestedok && fperuns==1 && segvruns==2 &&
						stalecaught==1)?0:NOSIGNAL;
	#endif
	}
	return NOSIGNAL;
}

#ifdef _WIN32
// the thread that ran countBlockedSignal, in the crash, Ctrl, alarm and wait
// modes
volatile DWORD	handlerthread=0;
#endif

// a handler for any signal that returns, and notes the thread that it ran on
void countBlockedSignal(int32_t sig) {
	crashgot=sig;
	crashcount++;
	#ifdef _WIN32
		handlerthread=GetCurrentThreadId();
	#endif
}

// a crash handler that is slow, to show that a send waits for it
void countSlowSignal(int32_t sig) {
	snooze::microsnooze(1,500000);
	countBlockedSignal(sig);
}

// whether the handler of sig ran once, on the calling thread
bool ranOnceHere(int32_t sig) {
	#ifdef _WIN32
		return (crashcount==1 && crashgot==sig &&
				handlerthread==GetCurrentThreadId());
	#else
		// this program has one thread
		return (crashcount==1 && crashgot==sig);
	#endif
}

// The child of a crashsendself-* mode.  A crash signal is sent to this
// process, and the handler should have run once, on this thread, when the
// send returns.  Returns 0 if so, and NOSIGNAL if not.
int32_t crashSendSelfMode(const char *mode) {

	int32_t	sig=modeSignal(mode);
	bool	sent=false;

	if (!charstring::compare(mode,"crashsendself-long")) {

		// the send should wait for the slow handler
		setHandler(countSlowSignal,SIGSEGV);
		sent=process::sendSignal(process::getProcessId(),SIGSEGV);
		return (sent && ranOnceHere(SIGSEGV))?0:NOSIGNAL;
	}

	// the send should run the handler
	setAllHandlers(countBlockedSignal);
	sent=process::sendSignal(process::getProcessId(),sig);
	return (sent && ranOnceHere(sig))?0:NOSIGNAL;
}

#ifdef _WIN32
// unblock every signal
void unblockAll() {
	signalset	emptyset;
	signalmanager::ignoreSignals(&emptyset);
}

// The child of a crash-blocked-* mode.  A crash signal is raised or sent
// while signalmanager::ignoreSignals blocks it.  Returns the exit code,
// which is 0 when the signal had the effect that the mode expects, and
// NOSIGNAL if it did not.  A mode that expects the process to end returns
// NOSIGNAL if it did not.
int32_t crashBlockedMode(const char *mode) {

	const char	*what=mode+14;
	int32_t		sig=modeSignal(mode);
	bool		raised=false;

	if (!charstring::compare(what,"raise-",6)) {

		// the raise should return with the handler not run, then the
		// unblock should run it once, on this thread
		setHandler(countBlockedSignal,sig);
		ignoreOnly(sig);
		raised=process::raiseSignal(sig);
		if (!raised || crashcount) {
			return NOSIGNAL;
		}
		unblockAll();
		return (ranOnceHere(sig))?0:NOSIGNAL;

	} else if (!charstring::compare(what,"twice")) {

		// two raises should run the handler once, at the unblock
		setHandler(countBlockedSignal,SIGSEGV);
		ignoreOnly(SIGSEGV);
		raised=process::raiseSignal(SIGSEGV);
		raised=(process::raiseSignal(SIGSEGV) && raised);
		if (!raised || crashcount) {
			return NOSIGNAL;
		}
		unblockAll();
		return (ranOnceHere(SIGSEGV))?0:NOSIGNAL;

	} else if (!charstring::compare(what,"default-",8)) {

		// the raise should return, then the unblock should end this
		// process with the signal as the exit code
		setHandler((void(*)(int32_t))SIG_DFL,sig);
		ignoreOnly(sig);
		if (!process::raiseSignal(sig)) {
			return NOSIGNAL;
		}
		createMarkFile();
		unblockAll();
		return NOSIGNAL;

	} else if (!charstring::compare(what,"send-",5)) {

		// the send should return with the handler not run, then the
		// unblock should run it once, on this thread
		setHandler(countBlockedSignal,sig);
		ignoreOnly(sig);
		raised=process::sendSignal(process::getProcessId(),sig);
		if (!raised || crashcount) {
			return NOSIGNAL;
		}
		unblockAll();
		return (ranOnceHere(sig))?0:NOSIGNAL;

	} else if (!charstring::compare(what,"throw")) {

		// an uncaught throw is no raise, so it should end this process
		// with exit code SIGABRT
		setHandler(countBlockedSignal,SIGABRT);
		ignoreOnly(SIGABRT);
		throw 1;

	} else if (!charstring::compare(what,"nohandler-raise-",16)) {

		// with no handler set, the raise should return, then the
		// unblock should end this process with the signal as the
		// exit code
		ignoreOnly(sig);
		if (!process::raiseSignal(sig)) {
			return NOSIGNAL;
		}
		createMarkFile();
		unblockAll();
		return NOSIGNAL;

	} else if (!charstring::compare(what,"nohandler-send-",15)) {

		// with no handler set, the send should return, then the
		// unblock should end this process with the signal as the
		// exit code
		ignoreOnly(sig);
		if (!process::sendSignal(process::getProcessId(),sig)) {
			return NOSIGNAL;
		}
		createMarkFile();
		unblockAll();
		return NOSIGNAL;

	} else if (!charstring::compare(what,"nohandler-throw")) {

		// with no handler set, an uncaught throw should still end
		// this process with exit code SIGABRT
		ignoreOnly(SIGABRT);
		throw 1;

	} else if (!charstring::compare(what,"nohandler-other")) {

		// with no crash signal blocked, an uncaught throw should end
		// this process with the C runtime's exit code, 3
		ignoreOnly(SIGINT);
		throw 1;
	}
	return NOSIGNAL;
}

// whether the raise on the helper of the ctrl-blocked-overlap-int and
// ctrl-blocked-unblock-int modes returned true, and whether the helper ended
// in time
bool	raisedonhelper=false;
bool	joinedhelper=false;

// raise SIGINT on the helper
DWORD WINAPI raiseIntOnHelper(LPVOID param) {
	raisedonhelper=process::raiseSignal(SIGINT);
	return 0;
}

// raise SIGINT on a helper, and wait up to 10 seconds for the helper
void raiseIntAndJoin() {
	DWORD	id;
	HANDLE	helper=CreateThread(NULL,0,raiseIntOnHelper,NULL,0,&id);
	if (helper) {
		joinedhelper=(WaitForSingleObject(helper,10000)==WAIT_OBJECT_0);
		CloseHandle(helper);
	}
}

// how many runs of the ctrl-blocked-overlap-int mode's handler are under way,
// and whether two ever were at once
LONG	overlapdepth=0;
bool	overlapped=false;

// count the signal, and on the first run raise it again on a helper
void countAndRaiseOnHelper(int32_t sig) {
	if (InterlockedIncrement(&overlapdepth)>1) {
		overlapped=true;
	}
	countBlockedSignal(sig);
	if (crashcount==1) {
		raiseIntAndJoin();
	}
	InterlockedDecrement(&overlapdepth);
}

// whether the unblock in the ctrl-blocked-unblock-int mode's handler ran the
// raise that waited for the handler
bool	unblockran=false;

// count the signal, and on the first run raise it again on a helper, then
// unblock every signal
void countRaiseOnHelperAndUnblock(int32_t sig) {
	countBlockedSignal(sig);
	if (crashcount==1) {
		raiseIntAndJoin();
		unblockAll();
		unblockran=(crashcount==2);
	}
}

// The child of a ctrl-blocked-* mode.  A Ctrl-C (SIGINT) or Ctrl-Break
// (SIGTERM) is raised while signalmanager::ignoreSignals blocks it.  Returns
// the exit code, which is 0 when the signal had the effect that the mode
// expects, and NOSIGNAL if it did not.  A mode that expects the process to
// end returns NOSIGNAL if it did not.
int32_t ctrlBlockedMode(const char *mode) {

	const char	*what=mode+13;
	int32_t		sig=(!charstring::compare(
				charstring::findLast(mode,'-')+1,"int"))?
				SIGINT:SIGTERM;
	void		(*ign)(int32_t)=(void(*)(int32_t))SIG_IGN;
	signalset	blocked;
	signalset	pending;
	bool		raised=false;

	if (!charstring::compare(what,"handler-",8)) {

		// two raises should return with the handler not run, then the
		// unblock should run it once, on this thread
		setHandler(countBlockedSignal,sig);
		ignoreOnly(sig);
		raised=process::raiseSignal(sig);
		raised=(process::raiseSignal(sig) && raised);
		if (!raised || crashcount) {
			return NOSIGNAL;
		}
		unblockAll();
		return (ranOnceHere(sig))?0:NOSIGNAL;

	} else if (!charstring::compare(what,"default-",8) ||
			!charstring::compare(what,"nohandler-",10)) {

		// with SIG_DFL or no handler, the raise should return, then
		// the unblock should end this process with the Ctrl-C exit code
		if (!charstring::compare(what,"default-",8)) {
			setHandler((void(*)(int32_t))SIG_DFL,sig);
		}
		ignoreOnly(sig);
		if (!process::raiseSignal(sig)) {
			return NOSIGNAL;
		}
		createMarkFile();
		unblockAll();
		return NOSIGNAL;

	} else if (!charstring::compare(what,"ignore-int")) {

		// with SIG_IGN, the raise should be pending while blocked, and
		// the unblock should drop it
		setHandler(ign,SIGINT);
		ignoreOnly(SIGINT);
		if (!process::raiseSignal(SIGINT) ||
				!signalmanager::getBlockedSignals(&pending) ||
				pending.getSignalIsInSet(SIGINT)!=1) {
			return NOSIGNAL;
		}
		unblockAll();
		return (signalmanager::getBlockedSignals(&pending) &&
				!pending.getSignalIsInSet(SIGINT))?0:NOSIGNAL;

	} else if (!charstring::compare(what,"discard-int")) {

		// SIG_IGN should discard the pending raise, so the handler that
		// is set after it should not run at the unblock
		setHandler(countBlockedSignal,SIGINT);
		ignoreOnly(SIGINT);
		if (!process::raiseSignal(SIGINT) ||
				!signalmanager::getBlockedSignals(&pending) ||
				pending.getSignalIsInSet(SIGINT)!=1) {
			return NOSIGNAL;
		}
		setHandler(ign,SIGINT);
		if (!signalmanager::getBlockedSignals(&pending) ||
				pending.getSignalIsInSet(SIGINT)) {
			return NOSIGNAL;
		}
		setHandler(countBlockedSignal,SIGINT);
		unblockAll();
		return (!crashcount)?0:NOSIGNAL;

	} else if (!charstring::compare(what,"getblocked")) {

		// each raise while blocked should be pending on its own
		setHandler(countBlockedSignal,SIGINT);
		setHandler(countBlockedSignal,SIGTERM);
		blocked.addSignal(SIGINT);
		blocked.addSignal(SIGTERM);
		signalmanager::ignoreSignals(&blocked);
		if (!signalmanager::getBlockedSignals(&pending) ||
				pending.getSignalIsInSet(SIGINT) ||
				pending.getSignalIsInSet(SIGTERM)) {
			return NOSIGNAL;
		}
		if (!process::raiseSignal(SIGINT) ||
				!signalmanager::getBlockedSignals(&pending) ||
				pending.getSignalIsInSet(SIGINT)!=1 ||
				pending.getSignalIsInSet(SIGTERM)) {
			return NOSIGNAL;
		}
		if (!process::raiseSignal(SIGTERM) ||
				!signalmanager::getBlockedSignals(&pending) ||
				pending.getSignalIsInSet(SIGINT)!=1 ||
				pending.getSignalIsInSet(SIGTERM)!=1 ||
				crashcount) {
			return NOSIGNAL;
		}

		// the unblock should run both, so none is pending
		unblockAll();
		return (crashcount==2 &&
			signalmanager::getBlockedSignals(&pending) &&
			!pending.getSignalIsInSet(SIGINT) &&
			!pending.getSignalIsInSet(SIGTERM))?0:NOSIGNAL;

	} else if (!charstring::compare(what,"overlap-int")) {

		// A raise on another thread while the handler that the unblock
		// runs is still running should wait until the handler returns,
		// then run it again on this thread, so it never runs twice at
		// once.
		setHandler(countAndRaiseOnHelper,SIGINT);
		ignoreOnly(SIGINT);
		if (!process::raiseSignal(SIGINT) || crashcount) {
			return NOSIGNAL;
		}
		unblockAll();
		return (raisedonhelper && joinedhelper && !overlapped &&
				crashcount==2 && crashgot==SIGINT &&
				handlerthread==GetCurrentThreadId())?0:NOSIGNAL;

	} else if (!charstring::compare(what,"unblock-int")) {

		// An unblock in the handler, on the thread that runs it, should
		// run the raise that waits for the handler at once.
		setHandler(countRaiseOnHelperAndUnblock,SIGINT);
		ignoreOnly(SIGINT);
		if (!process::raiseSignal(SIGINT) || crashcount) {
			return NOSIGNAL;
		}
		unblockAll();
		return (raisedonhelper && joinedhelper && unblockran &&
				crashcount==2 && crashgot==SIGINT &&
				handlerthread==GetCurrentThreadId())?0:NOSIGNAL;
	}
	return NOSIGNAL;
}
#endif

#ifdef _WIN32
// the helper thread of a wait-* mode
volatile DWORD	helperthread=0;

// the thread that ran the SIGSEGV handler of the wait-restore mode, and how
// often it ran
volatile DWORD		segvthread=0;
volatile int32_t	segvcount=0;

// whether the wait held the SIGFPE that the wait-restore mode raised
volatile bool	held=false;

// whether the wait-busy mode's helper is about to wait, and whether its
// wait returned true with EINTR
volatile bool	helperwaiting=false;
volatile bool	helperwaited=false;

// wait, and return whether the wait returned true with EINTR
bool waitInterrupted(signalset *mask) {
	return (signalmanager::waitForSignals(mask) &&
			error::getErrorNumber()==EINTR);
}

// start a helper thread
HANDLE startHelper(LPTHREAD_START_ROUTINE func) {
	DWORD	id;
	return CreateThread(NULL,0,func,NULL,0,&id);
}

// Make the ready file a second after the helper starts, so that the parent
// does not send the signal before the wait.
DWORD WINAPI delayedReady(LPVOID param) {
	snooze::macrosnooze(1);
	createReadyFile();
	return 0;
}

// raise SIGSEGV a second after the helper starts
DWORD WINAPI raiseSegvLater(LPVOID param) {
	helperthread=GetCurrentThreadId();
	snooze::macrosnooze(1);
	process::raiseSignal(SIGSEGV);
	return 0;
}

// raise SIGFPE, which the wait holds, then SIGSEGV, which ends the wait
DWORD WINAPI raiseHeldThenSegv(LPVOID param) {
	helperthread=GetCurrentThreadId();
	snooze::macrosnooze(1);
	held=(process::raiseSignal(SIGFPE) && !crashcount);
	process::raiseSignal(SIGSEGV);
	return 0;
}

// the signal that the wait-blocked modes' helper looks for, and whether it
// saw it pending
volatile int32_t	pendingsig=0;
volatile bool		sawpending=false;

// Make the ready file a second after the helper starts, wait up to 10
// seconds for the parent's signal to be pending, then raise SIGSEGV, which
// ends the wait.
DWORD WINAPI readyThenEndWhenPending(LPVOID param) {
	helperthread=GetCurrentThreadId();
	snooze::macrosnooze(1);
	createReadyFile();
	signalset	pending;
	for (uint16_t i=0; i<100 && !sawpending; i++) {
		if (signalmanager::getBlockedSignals(&pending) &&
				pending.getSignalIsInSet(pendingsig)==1) {
			sawpending=true;
		} else {
			snooze::microsnooze(0,100000);
		}
	}
	process::raiseSignal(SIGSEGV);
	return 0;
}

// wait in the helper
DWORD WINAPI waitInHelper(LPVOID param) {
	helperwaiting=true;
	helperwaited=waitInterrupted(NULL);
	return 0;
}

// wait up to 10 seconds for the helper to be about to wait
bool waitForHelperWaiting() {
	for (uint16_t i=0; i<100 && !helperwaiting; i++) {
		snooze::microsnooze(0,100000);
	}
	return helperwaiting;
}

// wait up to 10 seconds for a blocked alarm to be pending, so that the
// handler never runs on the timer thread
bool waitForPendingAlarm() {
	signalset	pending;
	for (uint16_t i=0; i<100; i++) {
		if (signalmanager::getBlockedSignals(&pending) &&
				pending.getSignalIsInSet(SIGALRM)==1) {
			return true;
		}
		snooze::microsnooze(0,100000);
	}
	return false;
}

// count the SIGSEGV of the wait-restore mode, and note its thread
void countSegv(int32_t sig) {
	segvcount++;
	segvthread=GetCurrentThreadId();
}

// whether the handler of sig ran once, on another thread
bool ranOnceElsewhere(int32_t sig) {
	return (crashcount==1 && crashgot==sig &&
			handlerthread!=GetCurrentThreadId());
}

#ifdef _MSC_VER
// count the signal, then throw out of the handler
void countAndThrow(int32_t sig) {
	crashcount++;
	throw 1;
}
#endif

// The child of a wait-* mode.  It waits with signalmanager::waitForSignals,
// or checks the signals that are pending, then checks what ran.  Returns the
// exit code, which is 0 when the wait had the effect that the mode expects,
// and NOSIGNAL if it did not.
int32_t waitMode(const char *mode) {

	const char	*what=mode+5;
	void		(*ign)(int32_t)=(void(*)(int32_t))SIG_IGN;
	signalset	blocked;
	signalset	pending;
	HANDLE		helper=NULL;
	bool		waited=false;

	if (!charstring::compare(what,"ctrlc") ||
		!charstring::compare(what,"ctrlbreak")) {

		// the parent's Ctrl-C or Ctrl-Break should end the wait
		int32_t	sig=(!charstring::compare(what,"ctrlc"))?
							SIGINT:SIGTERM;
		setHandler(recordSignal,sig);
		if (!startHelper(delayedReady)) {
			return NOSIGNAL;
		}
		waited=waitInterrupted(NULL);
		return (waited && gotsig==sig)?0:NOSIGNAL;

	} else if (!charstring::compare(what,"crashsend")) {

		// the parent's SIGSEGV should end the wait, from another
		// thread
		setHandler(countBlockedSignal,SIGSEGV);
		if (!startHelper(delayedReady)) {
			return NOSIGNAL;
		}
		waited=waitInterrupted(NULL);
		return (waited && ranOnceElsewhere(SIGSEGV))?0:NOSIGNAL;

	} else if (!charstring::compare(what,"crashthread")) {

		// a SIGSEGV raised on the helper should end the wait
		setHandler(countBlockedSignal,SIGSEGV);
		if (!startHelper(raiseSegvLater)) {
			return NOSIGNAL;
		}
		waited=waitInterrupted(NULL);
		return (waited && crashcount==1 && crashgot==SIGSEGV &&
				handlerthread==helperthread)?0:NOSIGNAL;

	} else if (!charstring::compare(what,"alarm")) {

		// the alarm should end the wait, from a timer thread
		setHandler(countBlockedSignal,SIGALRM);
		signalmanager::alarm(1);
		waited=waitInterrupted(NULL);
		return (waited && ranOnceElsewhere(SIGALRM))?0:NOSIGNAL;

	} else if (!charstring::compare(what,"pending-alarm")) {

		// the wait should run the pending alarm on this thread, and
		// return at once
		setHandler(countBlockedSignal,SIGALRM);
		ignoreOnly(SIGALRM);
		signalmanager::alarm(1);
		if (!waitForPendingAlarm() || crashcount) {
			return NOSIGNAL;
		}
		waited=waitInterrupted(NULL);
		return (waited && ranOnceHere(SIGALRM))?0:NOSIGNAL;

	} else if (!charstring::compare(what,"pending-crash")) {

		// the wait should run the pending SIGFPE on this thread, and
		// return at once
		setHandler(countBlockedSignal,SIGFPE);
		ignoreOnly(SIGFPE);
		if (!process::raiseSignal(SIGFPE) || crashcount) {
			return NOSIGNAL;
		}
		waited=waitInterrupted(NULL);
		return (waited && ranOnceHere(SIGFPE))?0:NOSIGNAL;

	} else if (!charstring::compare(what,"pending-ctrlc") ||
			!charstring::compare(what,"pending-ctrlbreak")) {

		// The wait should run the pending Ctrl-C or Ctrl-Break on this
		// thread, and return at once.  The alarm ends a wait that the
		// signal does not end.
		int32_t	sig=(!charstring::compare(what,"pending-ctrlc"))?
							SIGINT:SIGTERM;
		setHandler(countBlockedSignal,sig);
		setHandler(recordOtherSignal,SIGALRM);
		ignoreOnly(sig);
		if (!process::raiseSignal(sig) || crashcount) {
			return NOSIGNAL;
		}
		signalmanager::alarm(5);
		waited=waitInterrupted(NULL);
		signalmanager::alarm(0);
		return (waited && ranOnceHere(sig) && !gotother)?0:NOSIGNAL;

	} else if (!charstring::compare(what,"restore")) {

		// The wait should hold the SIGFPE, end at the SIGSEGV, and
		// run the SIGFPE handler on this thread when it restores the
		// mask.  Then SIGFPE should no longer be blocked.
		setHandler(countBlockedSignal,SIGFPE);
		setHandler(countSegv,SIGSEGV);
		blocked.addSignal(SIGFPE);
		helper=startHelper(raiseHeldThenSegv);
		if (!helper) {
			return NOSIGNAL;
		}
		waited=waitInterrupted(&blocked);
		WaitForSingleObject(helper,INFINITE);
		if (!waited || !held || segvcount!=1 ||
					segvthread!=helperthread ||
					!ranOnceHere(SIGFPE)) {
			return NOSIGNAL;
		}
		return (process::raiseSignal(SIGFPE) && crashcount==2)?
								0:NOSIGNAL;

	} else if (!charstring::compare(what,"ignored")) {

		// the parent's Ctrl-C is ignored, so only the alarm should
		// end the wait
		setHandler(ign,SIGINT);
		setHandler(countBlockedSignal,SIGALRM);
		signalmanager::alarm(3);
		if (!startHelper(delayedReady)) {
			return NOSIGNAL;
		}
		waited=waitInterrupted(NULL);
		return (waited && ranOnceElsewhere(SIGALRM))?0:NOSIGNAL;

	} else if (!charstring::compare(what,"blocked") ||
			!charstring::compare(what,"blocked-ctrlbreak")) {

		// The wait should hold the parent's Ctrl-C or Ctrl-Break, end
		// at the helper's SIGSEGV, and run the held signal's handler
		// on this thread when it restores the mask.
		int32_t	sig=(!charstring::compare(what,"blocked"))?
							SIGINT:SIGTERM;
		setHandler(countBlockedSignal,sig);
		setHandler(countSegv,SIGSEGV);
		blocked.addSignal(sig);
		pendingsig=sig;
		helper=startHelper(readyThenEndWhenPending);
		if (!helper) {
			return NOSIGNAL;
		}
		waited=waitInterrupted(&blocked);
		WaitForSingleObject(helper,INFINITE);
		return (waited && sawpending && segvcount==1 &&
				segvthread==helperthread &&
				ranOnceHere(sig))?0:NOSIGNAL;

	} else if (!charstring::compare(what,"busy")) {

		// a wait while the helper waits should fail with EBUSY, and
		// the alarm should end the helper's wait
		setHandler(countBlockedSignal,SIGALRM);
		signalmanager::alarm(2);
		helper=startHelper(waitInHelper);
		if (!helper || !waitForHelperWaiting()) {
			return NOSIGNAL;
		}

		// The flag is set just before the helper's wait, so give the
		// helper a moment to take it.  If this wait wins anyway, the
		// helper's wait fails with EBUSY and the alarm ends this one.
		// The helper is given up on after 10 seconds.
		snooze::microsnooze(0,100000);
		bool	busy=(!signalmanager::waitForSignals(NULL) &&
					error::getErrorNumber()==EBUSY);
		bool	ended=(WaitForSingleObject(helper,10000)==
							WAIT_OBJECT_0);
		return (busy && ended && helperwaited &&
				ranOnceElsewhere(SIGALRM))?0:NOSIGNAL;

	} else if (!charstring::compare(what,"getblocked")) {

		// a raise and an alarm while blocked should both be pending
		setHandler(countBlockedSignal,SIGFPE);
		setHandler(countBlockedSignal,SIGALRM);
		blocked.addSignal(SIGFPE);
		blocked.addSignal(SIGALRM);
		signalmanager::ignoreSignals(&blocked);
		if (!signalmanager::getBlockedSignals(&pending) ||
				pending.getSignalIsInSet(SIGFPE) ||
				pending.getSignalIsInSet(SIGALRM)) {
			return NOSIGNAL;
		}
		process::raiseSignal(SIGFPE);
		signalmanager::alarm(1);
		if (!waitForPendingAlarm() ||
				!signalmanager::getBlockedSignals(&pending) ||
				pending.getSignalIsInSet(SIGFPE)!=1 ||
				pending.getSignalIsInSet(SIGALRM)!=1 ||
				pending.getSignalIsInSet(SIGSEGV)) {
			return NOSIGNAL;
		}

		// the unblock should run both, so none is pending
		unblockAll();
		return (crashcount==2 &&
			signalmanager::getBlockedSignals(&pending) &&
			!pending.getSignalIsInSet(SIGFPE) &&
			!pending.getSignalIsInSet(SIGALRM))?0:NOSIGNAL;

	#ifdef _MSC_VER
	} else if (!charstring::compare(what,"throw")) {

		// a throw out of the alarm handler that the wait runs should
		// leave the wait with SIGALRM blocked again
		setHandler(countAndThrow,SIGALRM);
		ignoreOnly(SIGALRM);
		signalmanager::alarm(1);
		if (!waitForPendingAlarm()) {
			return NOSIGNAL;
		}
		bool	caught=false;
		try {
			signalmanager::waitForSignals(NULL);
		} catch (int) {
			caught=true;
		}
		if (!caught || crashcount!=1) {
			return NOSIGNAL;
		}

		// a later alarm should be held, and a later wait should run it
		setHandler(recordSignal,SIGALRM);
		signalmanager::alarm(1);
		if (!waitForPendingAlarm() || gotsig) {
			return NOSIGNAL;
		}
		waited=waitInterrupted(NULL);
		return (waited && gotsig==SIGALRM)?0:NOSIGNAL;

	} else if (!charstring::compare(what,"throw-crash")) {

		// a throw out of the SIGFPE handler that the wait runs should
		// leave the wait with SIGFPE blocked again
		setHandler(countAndThrow,SIGFPE);
		ignoreOnly(SIGFPE);
		if (!process::raiseSignal(SIGFPE) || crashcount) {
			return NOSIGNAL;
		}
		bool	caught=false;
		try {
			signalmanager::waitForSignals(NULL);
		} catch (int) {
			caught=true;
		}
		if (!caught || crashcount!=1) {
			return NOSIGNAL;
		}

		// a later raise should be held, and a later wait should run it
		setHandler(countBlockedSignal,SIGFPE);
		if (!process::raiseSignal(SIGFPE) || crashcount!=1 ||
				!signalmanager::getBlockedSignals(&pending) ||
				pending.getSignalIsInSet(SIGFPE)!=1) {
			return NOSIGNAL;
		}
		waited=waitInterrupted(NULL);
		return (waited && crashcount==2 && crashgot==SIGFPE)?
								0:NOSIGNAL;
	#endif
	}
	return NOSIGNAL;
}
#endif

// how often each handler ran, SIGINT first
volatile int32_t	handled[2]={0,0};

int32_t handledIndex(int32_t sig) {
	return (sig==SIGINT)?0:1;
}

void countSignal(int32_t sig) {
	handled[handledIndex(sig)]++;
}

// count the signal, then raise the other one
void countAndRaiseOther(int32_t sig) {
	int32_t	other=(sig==SIGINT)?SIGTERM:SIGINT;
	countSignal(sig);
	if (!process::raiseSignal(other)) {
		nestedok=false;
	}
	#ifndef _WIN32
		// the handler mask is empty, so the other handler has run
		if (!handled[handledIndex(other)]) {
			nestedok=false;
		}
	#endif
}

// count the signal, then raise it once more
void countAndRaiseSame(int32_t sig) {
	countSignal(sig);
	if (handled[handledIndex(sig)]==1 && !process::raiseSignal(sig)) {
		nestedok=false;
	}
}

// make the signal end the process, then raise it
void raiseDefault(int32_t sig) {
	setHandler((void(*)(int32_t))SIG_DFL,sig);
	process::raiseSignal(sig);
}

// The child of a raise-int-* or raise-term-* mode.  It raises SIGINT or
// SIGTERM in itself.  Returns the exit code, which is 0 when the raise had
// the effect that the mode expects, and NOSIGNAL if it did not.  A mode that
// expects the raise to end the process returns NOSIGNAL if it did not.
int32_t raiseMode(const char *mode) {

	// the signal to raise, and the other one
	const char	*name=mode+6;
	bool		isint=!charstring::compare(name,"int-",4);
	int32_t		sig=(isint)?SIGINT:SIGTERM;
	int32_t		other=(isint)?SIGTERM:SIGINT;
	const char	*what=name+((isint)?4:5);

	// keep the handlers alive, as a program that sets them does
	signalhandler	hndlr;
	signalhandler	otherhndlr;
	void		(*dfl)(int32_t)=(void(*)(int32_t))SIG_DFL;
	void		(*ign)(int32_t)=(void(*)(int32_t))SIG_IGN;
	bool		raised=false;

	if (!charstring::compare(what,"none")) {

		// the raise should end this process
		process::raiseSignal(sig);
		return NOSIGNAL;

	} else if (!charstring::compare(what,"default")) {

		// the raise should end this process
		hndlr.setHandler(dfl);
		hndlr.handleSignal(sig);
		process::raiseSignal(sig);
		return NOSIGNAL;

	} else if (!charstring::compare(what,"ignore")) {

		// ignore the raise
		hndlr.setHandler(ign);
		hndlr.handleSignal(sig);
		return (process::raiseSignal(sig))?0:NOSIGNAL;

	} else if (!charstring::compare(what,"handler")) {

		// the handler should have run when the raise returns
		hndlr.setHandler(recordSignal);
		hndlr.handleSignal(sig);
		raised=process::raiseSignal(sig);
		return (raised && gotsig==sig)?0:NOSIGNAL;

	} else if (!charstring::compare(what,"ignoresigs")) {

		// the handler should not run
		hndlr.setHandler(recordSignal);
		hndlr.handleSignal(sig);
		ignoreOnly(sig);
		raised=process::raiseSignal(sig);
		return (raised && !gotsig)?0:NOSIGNAL;

	} else if (!charstring::compare(what,"nestedother")) {

		// both handlers should have run when the raise returns
		hndlr.setHandler(countAndRaiseOther);
		hndlr.handleSignal(sig);
		otherhndlr.setHandler(countSignal);
		otherhndlr.handleSignal(other);
		raised=process::raiseSignal(sig);
		return (raised && nestedok &&
			handled[handledIndex(sig)]==1 &&
			handled[handledIndex(other)]==1)?0:NOSIGNAL;

	} else if (!charstring::compare(what,"nestedsame")) {

		// the handler should have run twice when the raise returns
		hndlr.setHandler(countAndRaiseSame);
		hndlr.handleSignal(sig);
		raised=process::raiseSignal(sig);
		return (raised && nestedok &&
			handled[handledIndex(sig)]==2)?0:NOSIGNAL;

	} else if (!charstring::compare(what,"nesteddie")) {

		// the raise in the handler should end this process
		hndlr.setHandler(raiseDefault);
		hndlr.handleSignal(sig);
		process::raiseSignal(sig);
		return NOSIGNAL;

	#ifdef _WIN32
	} else if (!charstring::compare(what,"disabled")) {

		// the handler should run with Ctrl-C disabled after it was set
		hndlr.setHandler(recordSignal);
		hndlr.handleSignal(sig);
		SetConsoleCtrlHandler((PHANDLER_ROUTINE)NULL,TRUE);
		raised=process::raiseSignal(sig);
		return (raised && gotsig==sig)?0:NOSIGNAL;

	} else if (!charstring::compare(what,"noconsole")) {

		// the handler should run with no console
		hndlr.setHandler(recordSignal);
		hndlr.handleSignal(sig);
		FreeConsole();
		raised=process::raiseSignal(sig);
		return (raised && gotsig==sig)?0:NOSIGNAL;
	#endif
	}
	return NOSIGNAL;
}

int main(int argc, const char **argv) {

	if (argc==1) {

		header("signalhandler");

		// build the path to this program
		stringbuffer	cmd;
		char	*pwd=directory::getCurrentWorkingDirectory();
		cmd.append(pwd)->append("/signalhandler");
		#ifdef _WIN32
			cmd.append(".exe");
		#endif
		delete[] pwd;

		#ifndef _WIN32
			// A shell can start this program with SIGINT or
			// SIGTERM ignored, and the child would inherit that.
			signalhandler	defaulthandler;
			defaulthandler.setHandler(
					(void(*)(int32_t))SIG_DFL);
			defaulthandler.handleSignal(SIGINT);
			defaulthandler.handleSignal(SIGTERM);
		#endif

		// bound each child
		signalhandler	timeouthandler;
		timeouthandler.setHandler(handleTimeout);
		timeouthandler.handleSignal(SIGALRM);

		stdoutput.printf("Ctrl-C...\n");
		test("no handler",
			runChild(cmd.getString(),"ctrlc-none",
						SIGINT,true,SIGINT,0));
		test("no handler, not detached",
			runChild(cmd.getString(),"ctrlc-none",
						SIGINT,false,SIGINT,0));
		test("SIG_DFL handler",
			runChild(cmd.getString(),"ctrlc-default",
						SIGINT,true,SIGINT,0));
		test("SIG_IGN handler",
			runChild(cmd.getString(),"ctrlc-ignore",
						SIGINT,true,0,0));
		test("handler",
			runChild(cmd.getString(),"ctrlc-handler",
						SIGINT,true,0,0));
		test("deleted handler",
			runChild(cmd.getString(),"ctrlc-deleted",
						SIGINT,true,0,0));
		test("SIG_IGN handler for SIGTERM only",
			runChild(cmd.getString(),"ctrlc-ignoreother",
						SIGINT,true,SIGINT,0));
		test("handler for SIGTERM only",
			runChild(cmd.getString(),"ctrlc-handlerother",
						SIGINT,true,SIGINT,0));
		test("handlers for SIGINT and SIGTERM",
			runChild(cmd.getString(),"ctrlc-both",
						SIGINT,true,0,0));
		test("SIGTERM ignored",
			runChild(cmd.getString(),"ctrlc-ignoresigsother",
						SIGINT,true,SIGINT,0));
		test("SIGINT ignored",
			runChild(cmd.getString(),"ctrlc-ignoresigs",
						SIGINT,true,0,0));
		test("shut down flag",
			runChild(cmd.getString(),"ctrlc-shutdownflag",
						SIGINT,true,0,0));
		stdoutput.printf("\n");

		stdoutput.printf("Ctrl-Break...\n");
		test("no handler",
			runChild(cmd.getString(),"ctrlbreak-none",
						SIGTERM,true,SIGTERM,0));
		test("no handler, not detached",
			runChild(cmd.getString(),"ctrlbreak-none",
						SIGTERM,false,SIGTERM,0));
		test("SIG_DFL handler",
			runChild(cmd.getString(),"ctrlbreak-default",
						SIGTERM,true,SIGTERM,0));
		test("SIG_IGN handler",
			runChild(cmd.getString(),"ctrlbreak-ignore",
						SIGTERM,true,0,0));
		test("handler",
			runChild(cmd.getString(),"ctrlbreak-handler",
						SIGTERM,true,0,0));
		test("handlers for SIGINT and SIGTERM",
			runChild(cmd.getString(),"ctrlbreak-both",
						SIGTERM,true,0,0));
		test("SIG_IGN handler for SIGINT only",
			runChild(cmd.getString(),"ctrlbreak-ignoreother",
						SIGTERM,true,SIGTERM,0));
		test("handler for SIGINT only",
			runChild(cmd.getString(),"ctrlbreak-handlerother",
						SIGTERM,true,SIGTERM,0));
		test("SIGINT ignored",
			runChild(cmd.getString(),"ctrlbreak-ignoresigsother",
						SIGTERM,true,SIGTERM,0));
		test("SIGTERM ignored",
			runChild(cmd.getString(),"ctrlbreak-ignoresigs",
						SIGTERM,true,0,0));
		test("shut down flag",
			runChild(cmd.getString(),"ctrlbreak-shutdownflag",
						SIGTERM,true,0,0));
		stdoutput.printf("\n");

		stdoutput.printf("signal 0...\n");
		test("process runs, then is gone",
			runChild(cmd.getString(),"signal0",
						SIGNAL0,true,0,0));
		stdoutput.printf("\n");

		stdoutput.printf("crash...\n");
		test("handler",
			runChild(cmd.getString(),"crash-handler",
						0,true,0,SIGSEGV));
		test("deleted handler",
			runChild(cmd.getString(),"crash-deleted",
						0,true,0,SIGSEGV));
		test("handler with SIGINT ignored",
			runChild(cmd.getString(),"crash-ignoresignals",
						0,true,0,SIGSEGV));
		test("handlers for all, SIGSEGV",
			runChild(cmd.getString(),"crash-all-segv",
						0,true,0,SIGSEGV));
		test("handlers for all, SIGFPE",
			runChild(cmd.getString(),"crash-all-fpe",
						0,true,0,SIGFPE));
		test("handlers for all, SIGILL",
			runChild(cmd.getString(),"crash-all-ill",
						0,true,0,SIGILL));
		test("handlers for all, SIGABRT",
			runChild(cmd.getString(),"crash-all-abrt",
						0,true,0,SIGABRT));
		test("handler for SIGSEGV, others SIG_DFL",
			runChild(cmd.getString(),"crash-others-default-segv",
						0,true,0,SIGSEGV));
		test("handler for SIGFPE, others SIG_DFL",
			runChild(cmd.getString(),"crash-others-default-fpe",
						0,true,0,SIGFPE));
		test("handler for SIGILL, others SIG_DFL",
			runChild(cmd.getString(),"crash-others-default-ill",
						0,true,0,SIGILL));
		test("handler for SIGABRT, others SIG_DFL",
			runChild(cmd.getString(),"crash-others-default-abrt",
						0,true,0,SIGABRT));
		test("SIG_DFL for SIGFPE, handler for SIGSEGV",
			runChild(cmd.getString(),"crash-fpe-default",
						0,true,SIGFPE,0));
		test("SIG_IGN for SIGFPE, handler for SIGSEGV",
			runChild(cmd.getString(),"crash-fpe-ignore",
						0,true,0,SIGSEGV));
		test("SIGFPE ignored, SIGSEGV handler",
			runChild(cmd.getString(),"crash-ignoresignals-other",
						0,true,0,SIGSEGV));
		test("SIGSEGV ignored then SIGINT ignored",
			runChild(cmd.getString(),"crash-ignoresignals-replaced",
						0,true,0,SIGSEGV));
		#ifdef _WIN32
		test("SIG_DFL handler",
			runChild(cmd.getString(),"crash-default",
						0,true,SIGSEGV,0));
		test("SIG_IGN handler",
			runChild(cmd.getString(),"crash-ignore",
						0,true,SIGSEGV,0));
		test("SIGFPE ignored, SIGFPE fault",
			runChild(cmd.getString(),"crash-ignoresignals-same",
						0,true,SIGFPE,0));
		#endif

		stdoutput.printf("\n");

		stdoutput.printf("crash raised...\n");
		test("SIGSEGV",
			runChild(cmd.getString(),"crashraise-segv",
						0,true,0,SIGSEGV));
		test("SIGFPE",
			runChild(cmd.getString(),"crashraise-fpe",
						0,true,0,SIGFPE));
		test("SIGILL",
			runChild(cmd.getString(),"crashraise-ill",
						0,true,0,SIGILL));
		test("SIGABRT",
			runChild(cmd.getString(),"crashraise-abrt",
						0,true,0,SIGABRT));
		stdoutput.printf("\n");

		stdoutput.printf("crash sent...\n");
		test("SIGSEGV",
			runChild(cmd.getString(),"crashsend-segv",
						SIGSEGV,true,0,SIGSEGV));
		test("SIGFPE",
			runChild(cmd.getString(),"crashsend-fpe",
						SIGFPE,true,0,SIGFPE));
		test("SIGILL",
			runChild(cmd.getString(),"crashsend-ill",
						SIGILL,true,0,SIGILL));
		test("SIGABRT",
			runChild(cmd.getString(),"crashsend-abrt",
						SIGABRT,true,0,SIGABRT));
		stdoutput.printf("\n");

		stdoutput.printf("crash raised, handler returns...\n");
		test("SIGSEGV",
			runChild(cmd.getString(),"crashraiseret-segv",
						0,true,0,0));
		test("SIGFPE",
			runChild(cmd.getString(),"crashraiseret-fpe",
						0,true,0,0));
		test("SIGILL",
			runChild(cmd.getString(),"crashraiseret-ill",
						0,true,0,0));
		test("SIGABRT",
			runChild(cmd.getString(),"crashraiseret-abrt",
						0,true,0,0));
		stdoutput.printf("\n");

		stdoutput.printf("crash sent, handler returns...\n");
		test("SIGSEGV",
			runChild(cmd.getString(),"crashsendret-segv",
						SIGSEGV,true,0,0));
		test("SIGFPE",
			runChild(cmd.getString(),"crashsendret-fpe",
						SIGFPE,true,0,0));
		test("SIGILL",
			runChild(cmd.getString(),"crashsendret-ill",
						SIGILL,true,0,0));
		test("SIGABRT",
			runChild(cmd.getString(),"crashsendret-abrt",
						SIGABRT,true,0,0));
		stdoutput.printf("\n");

		stdoutput.printf("crash sent to self...\n");
		test("SIGSEGV",
			runChild(cmd.getString(),"crashsendself-segv",
						0,true,0,0));
		test("SIGFPE",
			runChild(cmd.getString(),"crashsendself-fpe",
						0,true,0,0));
		test("SIGILL",
			runChild(cmd.getString(),"crashsendself-ill",
						0,true,0,0));
		test("SIGABRT",
			runChild(cmd.getString(),"crashsendself-abrt",
						0,true,0,0));
		test("SIGSEGV, handler takes 1500 ms",
			runChild(cmd.getString(),"crashsendself-long",
						0,true,0,0));
		stdoutput.printf("\n");

		stdoutput.printf("crash in a crash handler...\n");
		test("SIGFPE handler raises SIGSEGV",
			runChild(cmd.getString(),"crash-nested-other",
						0,true,0,0));
		test("SIGSEGV handler raises SIGSEGV",
			runChild(cmd.getString(),"crash-nested-same-segv",
						0,true,0,0));
		test("SIGFPE handler raises SIGFPE",
			runChild(cmd.getString(),"crash-nested-same-fpe",
						0,true,0,0));
		test("SIGILL handler raises SIGILL",
			runChild(cmd.getString(),"crash-nested-same-ill",
						0,true,0,0));
		test("SIGABRT handler raises SIGABRT",
			runChild(cmd.getString(),"crash-nested-same-abrt",
						0,true,0,0));
		test("SIGFPE handler faults SIGSEGV",
			runChild(cmd.getString(),"crash-nested-fault-segv",
						0,true,0,SIGSEGV));
		test("SIGSEGV handler faults SIGFPE",
			runChild(cmd.getString(),"crash-nested-fault-fpe",
						0,true,0,SIGFPE));
		test("SIGSEGV handler faults SIGILL",
			runChild(cmd.getString(),"crash-nested-fault-ill",
						0,true,0,SIGILL));
		test("SIGSEGV handler faults SIGABRT",
			runChild(cmd.getString(),"crash-nested-fault-abrt",
						0,true,0,SIGABRT));
		test("SIGFPE, SIGILL, SIGSEGV handlers raise in turn",
			runChild(cmd.getString(),"crash-nested-twolevels",
						0,true,0,0));
		test("SIGSEGV handler sets SIG_DFL and raises",
			runMarkChild(cmd.getString(),
				"crash-nested-default-segv",
				SIGSEGV));
		test("SIGFPE handler sets SIG_DFL and raises",
			runMarkChild(cmd.getString(),"crash-nested-default-fpe",
						SIGFPE));
		test("SIGILL handler sets SIG_DFL and raises",
			runMarkChild(cmd.getString(),"crash-nested-default-ill",
						SIGILL));
		test("SIGABRT handler sets SIG_DFL and raises",
			runMarkChild(cmd.getString(),
				"crash-nested-default-abrt",
				SIGABRT));
		test("SIGFPE handler raises SIGSEGV, SIG_DFL",
			runChild(cmd.getString(),"crash-nested-otherdefault",
						0,true,SIGSEGV,0));
		test("SIGSEGV handler catches its throw",
			runChild(cmd.getString(),"crash-nested-catch",
						0,true,0,0));
		#ifdef _WIN32
		test("SIGABRT handler throws",
			runChild(cmd.getString(),"crash-nested-throwabrt",
						0,true,0,SIGABRT));
		test("SIGSEGV handler faults SIGSEGV",
			runChild(cmd.getString(),"crash-nested-faultsame-segv",
						0,true,SIGSEGV,0));
		test("SIGFPE handler faults SIGFPE",
			runChild(cmd.getString(),"crash-nested-faultsame-fpe",
						0,true,SIGFPE,0));
		test("SIGILL handler faults SIGILL",
			runChild(cmd.getString(),"crash-nested-faultsame-ill",
						0,true,SIGILL,0));
		test("nested, SIGSEGV handler faults SIGSEGV",
			runChild(cmd.getString(),
				"crash-nested-faultnested2-segv",
				0,true,SIGSEGV,0));
		test("nested, SIGFPE handler faults SIGFPE",
			runChild(cmd.getString(),
				"crash-nested-faultnested2-fpe",
				0,true,SIGFPE,0));
		test("nested, SIGILL handler faults SIGILL",
			runChild(cmd.getString(),
				"crash-nested-faultnested2-ill",
				0,true,SIGILL,0));
		test("three deep, SIGSEGV handler faults SIGSEGV",
			runChild(cmd.getString(),
				"crash-nested-faultnested3-segv",
				0,true,SIGSEGV,0));
		test("three deep, SIGFPE handler faults SIGFPE",
			runChild(cmd.getString(),
				"crash-nested-faultnested3-fpe",
				0,true,SIGFPE,0));
		test("three deep, SIGILL handler faults SIGILL",
			runChild(cmd.getString(),
				"crash-nested-faultnested3-ill",
				0,true,SIGILL,0));
		test("three deep, SIGSEGV handler faults SIGILL",
			runChild(cmd.getString(),
				"crash-nested-faultmiddle3",
				0,true,SIGILL,0));
		test("SIGFPE handler raises SIGSEGV, which raises SIGFPE",
			runChild(cmd.getString(),"crash-nested-raiseback",
						0,true,0,0));
		test("SIGILL handler raises SIGSEGV, no per-thread slot free",
			runChild(cmd.getString(),"crash-nested-noslot",
						0,true,SIGSEGV,0));
		#endif
		#ifdef _MSC_VER
		test("SIGFPE handler catches its fault",
			runChild(cmd.getString(),"crash-nested-seh",
						0,true,0,0));
		test("SIGSEGV handler runs again after a caught fault",
			runChild(cmd.getString(),"crash-nested-stale",
						0,true,0,0));
		#endif
		stdoutput.printf("\n");

		#ifdef _WIN32
		stdoutput.printf("crash raised or sent while blocked...\n");
		test("SIGSEGV raised, unblock runs the handler",
			runChild(cmd.getString(),"crash-blocked-raise-segv",
					0,true,0,0));
		test("SIGFPE raised, unblock runs the handler",
			runChild(cmd.getString(),"crash-blocked-raise-fpe",
					0,true,0,0));
		test("SIGILL raised, unblock runs the handler",
			runChild(cmd.getString(),"crash-blocked-raise-ill",
					0,true,0,0));
		test("SIGABRT raised, unblock runs the handler",
			runChild(cmd.getString(),"crash-blocked-raise-abrt",
					0,true,0,0));
		test("SIGSEGV raised twice, one run",
			runChild(cmd.getString(),"crash-blocked-twice",
					0,true,0,0));
		test("SIGSEGV raised, SIG_DFL, unblock ends the process",
			runMarkChild(cmd.getString(),
				"crash-blocked-default-segv",
				SIGSEGV));
		test("SIGFPE raised, SIG_DFL, unblock ends the process",
			runMarkChild(cmd.getString(),
				"crash-blocked-default-fpe",
				SIGFPE));
		test("SIGILL raised, SIG_DFL, unblock ends the process",
			runMarkChild(cmd.getString(),
				"crash-blocked-default-ill",
				SIGILL));
		test("SIGABRT raised, SIG_DFL, unblock ends the process",
			runMarkChild(cmd.getString(),
				"crash-blocked-default-abrt",
				SIGABRT));
		test("SIGSEGV sent to self, unblock runs the handler",
			runChild(cmd.getString(),"crash-blocked-send-segv",
					0,true,0,0));
		test("SIGFPE sent to self, unblock runs the handler",
			runChild(cmd.getString(),"crash-blocked-send-fpe",
					0,true,0,0));
		test("SIGILL sent to self, unblock runs the handler",
			runChild(cmd.getString(),"crash-blocked-send-ill",
					0,true,0,0));
		test("SIGABRT sent to self, unblock runs the handler",
			runChild(cmd.getString(),"crash-blocked-send-abrt",
					0,true,0,0));
		test("throw while SIGABRT blocked ends the process",
			runChild(cmd.getString(),"crash-blocked-throw",
					0,true,SIGABRT,0));
		test("SIGSEGV raised, no handler, unblock ends the process",
			runMarkChild(cmd.getString(),
				"crash-blocked-nohandler-raise-segv",
				SIGSEGV));
		test("SIGFPE raised, no handler, unblock ends the process",
			runMarkChild(cmd.getString(),
				"crash-blocked-nohandler-raise-fpe",
				SIGFPE));
		test("SIGILL raised, no handler, unblock ends the process",
			runMarkChild(cmd.getString(),
				"crash-blocked-nohandler-raise-ill",
				SIGILL));
		test("SIGABRT raised, no handler, unblock ends the process",
			runMarkChild(cmd.getString(),
				"crash-blocked-nohandler-raise-abrt",
				SIGABRT));
		test("SIGSEGV sent, no handler, unblock ends the process",
			runMarkChild(cmd.getString(),
				"crash-blocked-nohandler-send-segv",
				SIGSEGV));
		test("throw, SIGABRT blocked, no handler, ends the process",
			runChild(cmd.getString(),
				"crash-blocked-nohandler-throw",
				0,true,SIGABRT,0));
		test("throw with SIGINT blocked ends with exit code 3",
			runChild(cmd.getString(),
				"crash-blocked-nohandler-other",
				0,true,0,3));
		stdoutput.printf("\n");

		stdoutput.printf("Ctrl-C or Ctrl-Break raised "
					"while blocked...\n");
		test("Ctrl-C raised twice, unblock runs the handler once",
			runChild(cmd.getString(),"ctrl-blocked-handler-int",
					0,true,0,0));
		test("Ctrl-Break raised twice, unblock runs the handler once",
			runChild(cmd.getString(),"ctrl-blocked-handler-term",
					0,true,0,0));
		test("Ctrl-C raised, SIG_DFL, unblock ends the process",
			runMarkChild(cmd.getString(),
				"ctrl-blocked-default-int",
				SIGINT));
		test("Ctrl-Break raised, SIG_DFL, unblock ends the process",
			runMarkChild(cmd.getString(),
				"ctrl-blocked-default-term",
				SIGTERM));
		test("Ctrl-C raised, no handler, unblock ends the process",
			runMarkChild(cmd.getString(),
				"ctrl-blocked-nohandler-int",
				SIGINT));
		test("Ctrl-Break raised, no handler, unblock ends the process",
			runMarkChild(cmd.getString(),
				"ctrl-blocked-nohandler-term",
				SIGTERM));
		test("Ctrl-C raised, SIG_IGN, pending, then dropped",
			runChild(cmd.getString(),"ctrl-blocked-ignore-int",
					0,true,0,0));
		test("SIG_IGN discards a pending Ctrl-C",
			runChild(cmd.getString(),"ctrl-blocked-discard-int",
					0,true,0,0));
		test("Ctrl-C and Ctrl-Break while blocked are pending",
			runChild(cmd.getString(),"ctrl-blocked-getblocked",
					0,true,0,0));
		test("second Ctrl-C waits for the running handler",
			runChild(cmd.getString(),"ctrl-blocked-overlap-int",
					0,true,0,0));
		test("unblock in the handler runs a second Ctrl-C at once",
			runChild(cmd.getString(),"ctrl-blocked-unblock-int",
					0,true,0,0));
		stdoutput.printf("\n");

		stdoutput.printf("wait for signals...\n");
		test("Ctrl-C ends the wait",
			runChild(cmd.getString(),"wait-ctrlc",
						SIGINT,true,0,0));
		test("Ctrl-Break ends the wait",
			runChild(cmd.getString(),"wait-ctrlbreak",
						SIGTERM,true,0,0));
		test("SIGSEGV sent ends the wait",
			runChild(cmd.getString(),"wait-crashsend",
						SIGSEGV,true,0,0));
		test("SIGSEGV raised on another thread ends the wait",
			runChild(cmd.getString(),"wait-crashthread",
						0,true,0,0));
		test("alarm ends the wait",
			runChild(cmd.getString(),"wait-alarm",
						0,true,0,0));
		test("pending alarm runs at the wait",
			runChild(cmd.getString(),"wait-pending-alarm",
						0,true,0,0));
		test("pending SIGFPE runs at the wait",
			runChild(cmd.getString(),"wait-pending-crash",
						0,true,0,0));
		test("pending Ctrl-C runs at the wait",
			runChild(cmd.getString(),"wait-pending-ctrlc",
						0,true,0,0));
		test("pending Ctrl-Break runs at the wait",
			runChild(cmd.getString(),"wait-pending-ctrlbreak",
						0,true,0,0));
		test("SIGFPE held by the wait runs at the restore",
			runChild(cmd.getString(),"wait-restore",
						0,true,0,0));
		test("SIG_IGN Ctrl-C does not end the wait",
			runChild(cmd.getString(),"wait-ignored",
						SIGINT,true,0,0));
		test("blocked Ctrl-C runs when the wait restores the mask",
			runChild(cmd.getString(),"wait-blocked",
						SIGINT,true,0,0));
		test("blocked Ctrl-Break runs when the wait restores the mask",
			runChild(cmd.getString(),"wait-blocked-ctrlbreak",
						SIGTERM,true,0,0));
		test("second wait fails with EBUSY",
			runChild(cmd.getString(),"wait-busy",
						0,true,0,0));
		test("SIGFPE and alarm while blocked are pending",
			runChild(cmd.getString(),"wait-getblocked",
						0,true,0,0));
		#ifdef _MSC_VER
		test("throw from an alarm handler at the wait leaves it",
			runChild(cmd.getString(),"wait-throw",
						0,true,0,0));
		test("throw from a SIGFPE handler at the wait leaves it",
			runChild(cmd.getString(),"wait-throw-crash",
						0,true,0,0));
		#endif
		#endif
		stdoutput.printf("\n");

		// A raise reaches only the caller, so the parent must get no
		// signal and survive.  Set handlers that record one, which on
		// Windows also enables Ctrl-C in the parent.
		signalhandler	recordhandler;
		recordhandler.setHandler(countParentSignal);
		recordhandler.handleSignal(SIGINT);
		recordhandler.handleSignal(SIGTERM);

		stdoutput.printf("raise SIGINT...\n");
		test("handler",
			runRaiseChild(cmd.getString(),"raise-int-handler",
						0));
		test("SIG_IGN handler",
			runRaiseChild(cmd.getString(),"raise-int-ignore",
						0));
		test("SIG_DFL handler",
			runRaiseChild(cmd.getString(),"raise-int-default",
						SIGINT));
		test("no handler",
			runRaiseChild(cmd.getString(),"raise-int-none",
						SIGINT));
		test("signal ignored",
			runRaiseChild(cmd.getString(),"raise-int-ignoresigs",
						0));
		test("handler raises the other signal",
			runRaiseChild(cmd.getString(),"raise-int-nestedother",
						0));
		test("handler raises the same signal",
			runRaiseChild(cmd.getString(),"raise-int-nestedsame",
						0));
		test("handler sets SIG_DFL and raises",
			runRaiseChild(cmd.getString(),"raise-int-nesteddie",
						SIGINT));
		#ifdef _WIN32
		test("Ctrl-C disabled after handler set",
			runRaiseChild(cmd.getString(),"raise-int-disabled",0));
		test("no console",
			runRaiseChild(cmd.getString(),"raise-int-noconsole",0));
		#endif
		stdoutput.printf("\n");

		stdoutput.printf("raise SIGTERM...\n");
		test("handler",
			runRaiseChild(cmd.getString(),"raise-term-handler",
						0));
		test("SIG_IGN handler",
			runRaiseChild(cmd.getString(),"raise-term-ignore",
						0));
		test("SIG_DFL handler",
			runRaiseChild(cmd.getString(),"raise-term-default",
						SIGTERM));
		test("no handler",
			runRaiseChild(cmd.getString(),"raise-term-none",
						SIGTERM));
		test("signal ignored",
			runRaiseChild(cmd.getString(),"raise-term-ignoresigs",
						0));
		test("handler raises the other signal",
			runRaiseChild(cmd.getString(),"raise-term-nestedother",
						0));
		test("handler raises the same signal",
			runRaiseChild(cmd.getString(),"raise-term-nestedsame",
						0));
		test("handler sets SIG_DFL and raises",
			runRaiseChild(cmd.getString(),"raise-term-nesteddie",
						SIGTERM));
		#ifdef _WIN32
		test("no console",
			runRaiseChild(cmd.getString(),"raise-term-noconsole",
						0));
		#endif
		stdoutput.printf("\n");

		// a late signal in the parent shows here
		snooze::macrosnooze(1);
		test("parent got no signal",parentgot==0);
		stdoutput.printf("\n");

		// restore the default handlers
		signalhandler	restorehandler;
		restorehandler.setHandler((void(*)(int32_t))SIG_DFL);
		restorehandler.handleSignal(SIGINT);
		restorehandler.handleSignal(SIGTERM);

		return 0;
	}

	const char	*mode=argv[1];

	if (!charstring::compare(mode,"ctrlc-",6) ||
		!charstring::compare(mode,"ctrlbreak-",10)) {

		return ctrlMode(mode);

	} else if (!charstring::compare(mode,"raise-",6)) {

		return raiseMode(mode);

	} else if (!charstring::compare(mode,"crashsendself-",14)) {

		return crashSendSelfMode(mode);

	} else if (!charstring::compare(mode,"crashraise",10) ||
			!charstring::compare(mode,"crashsend",9)) {

		return crashSignalMode(mode);

	} else if (!charstring::compare(mode,"crash-nested-",13)) {

		return crashNestedMode(mode);

	#ifdef _WIN32
	} else if (!charstring::compare(mode,"crash-blocked-",14)) {

		return crashBlockedMode(mode);

	} else if (!charstring::compare(mode,"ctrl-blocked-",13)) {

		return ctrlBlockedMode(mode);

	} else if (!charstring::compare(mode,"wait-",5)) {

		return waitMode(mode);
	#endif

	} else if (!charstring::compare(mode,"signal0")) {

		// signal 0 should not hurt this process
		createReadyFile();
		snooze::macrosnooze(3);
		return 0;

	} else if (!charstring::compare(mode,"crash-handler")) {

		// the handler should end this process with exit code SIGSEGV
		setHandler(handleCrashSignal,SIGSEGV);
		fault(SIGSEGV);

	} else if (!charstring::compare(mode,"crash-deleted")) {

		// the deleted handler should end this process with exit code
		// SIGSEGV
		setDeletedHandler(handleCrashSignal,SIGSEGV);
		fault(SIGSEGV);

	} else if (!charstring::compare(mode,"crash-ignoresignals")) {

		// the handler should end this process with exit code SIGSEGV
		setHandler(handleCrashSignal,SIGSEGV);
		ignoreOnly(SIGINT);
		fault(SIGSEGV);

	} else if (!charstring::compare(mode,"crash-default")) {

		// the crash should end this process
		setHandler((void(*)(int32_t))SIG_DFL,SIGSEGV);
		fault(SIGSEGV);

	} else if (!charstring::compare(mode,"crash-ignore")) {

		// the crash should end this process
		setHandler((void(*)(int32_t))SIG_IGN,SIGSEGV);
		fault(SIGSEGV);

	} else if (!charstring::compare(mode,"crash-all-",10)) {

		// the signal's own handler should end this process with the
		// signal as the exit code
		setAllHandlers(handleCrashSignal);
		fault(modeSignal(mode));

	} else if (!charstring::compare(mode,"crash-others-default-",21)) {

		// the signal's own handler should end this process with the
		// signal as the exit code
		int32_t	sig=modeSignal(mode);
		setAllHandlers((void(*)(int32_t))SIG_DFL);
		setHandler(handleCrashSignal,sig);
		fault(sig);

	} else if (!charstring::compare(mode,"crash-fpe-default")) {

		// the SIGFPE should end this process
		setHandler(handleCrashSignal,SIGSEGV);
		setHandler((void(*)(int32_t))SIG_DFL,SIGFPE);
		fault(SIGFPE);

	} else if (!charstring::compare(mode,"crash-fpe-ignore")) {

		// the SIGSEGV handler should end this process with exit code
		// SIGSEGV
		setHandler(handleCrashSignal,SIGSEGV);
		setHandler((void(*)(int32_t))SIG_IGN,SIGFPE);
		fault(SIGSEGV);

	} else if (!charstring::compare(mode,"crash-ignoresignals-other")) {

		// the SIGSEGV handler should end this process with exit code
		// SIGSEGV
		setAllHandlers(handleCrashSignal);
		ignoreOnly(SIGFPE);
		fault(SIGSEGV);

	} else if (!charstring::compare(mode,"crash-ignoresignals-same")) {

		// the SIGFPE should end this process
		setAllHandlers(handleCrashSignal);
		ignoreOnly(SIGFPE);
		fault(SIGFPE);

	} else if (!charstring::compare(mode,
					"crash-ignoresignals-replaced")) {

		// the second call unblocks SIGSEGV, so its handler should end
		// this process with exit code SIGSEGV
		setAllHandlers(handleCrashSignal);
		ignoreOnly(SIGSEGV);
		ignoreOnly(SIGINT);
		fault(SIGSEGV);
	}

	return NOSIGNAL;
}
