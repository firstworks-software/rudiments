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
#include <rudiments/stdio.h>
#include "test.cpp"

// the child creates this file once its handler is set
#define READYFILE	"signalhandlerready"

// the exit code of a child that no signal ended
#define NOSIGNAL	99

#ifdef _WIN32
	// exit codes of a process that Ctrl-Break or a crash ends
	#define CTRLCEXIT	((int32_t)0xC000013A)
	#define CRASHEXIT	((int32_t)0xC0000005)
#endif

volatile bool	gotsigint=false;
void handleSigint(int32_t sig) {
	gotsigint=true;
}

void handleCrash(int32_t sig) {
	// A crash handler that returns runs again and again on Windows,
	// so end the process here.
	process::exitImmediately(5);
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
	for (uint16_t i=0; i<100; i++) {
		if (file::exists(READYFILE)) {
			return true;
		}
		snooze::microsnooze(0,100000);
	}
	return false;
}

bool runChild(const char *cmd, const char *mode,
			bool sendsigint, int32_t killedby, int32_t exitstatus) {

	file::remove(READYFILE);

	// The child is started detached, so that on Windows it leads its
	// own process group, and Ctrl-Break reaches it and no other process.
	const char	*args[]={"signalhandler",mode,NULL};
	childpid=process::spawn(cmd,args,true);
	if (childpid==-1) {
		return false;
	}

	// The parent's own alarm kills a child that outlives it, so a broken
	// handler in the child fails the test rather than hanging it.
	signalmanager::alarm(60);

	// send Ctrl-C (Ctrl-Break on Windows)
	bool	sent=true;
	if (sendsigint) {
		sent=(waitForReady() &&
			process::sendSignal(childpid,SIGINT));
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
	file::remove(READYFILE);
	if (!sent || !waited || timedout) {
		return false;
	}

	// check how the child ended
	#ifdef _WIN32
		if (killedby==SIGINT) {
			return (status==CTRLCEXIT);
		}
		if (killedby==SIGSEGV) {
			return (status==CRASHEXIT);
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

void createReadyFile() {
	file::createFile(READYFILE,permissions::parsePermString("rw-------"));
}

void waitForSigint() {
	for (uint16_t i=0; i<10 && !gotsigint; i++) {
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
			// A shell can start this program with SIGINT ignored,
			// and the child would inherit that.
			signalhandler	defaulthandler;
			defaulthandler.setHandler(
					(void(*)(int32_t))SIG_DFL);
			defaulthandler.handleSignal(SIGINT);
		#endif

		// bound each child
		signalhandler	timeouthandler;
		timeouthandler.setHandler(handleTimeout);
		timeouthandler.handleSignal(SIGALRM);

		stdoutput.printf("Ctrl-C...\n");
		test("no handler",
			runChild(cmd.getString(),"ctrlc-none",
						true,SIGINT,0));
		test("SIG_DFL handler",
			runChild(cmd.getString(),"ctrlc-default",
						true,SIGINT,0));
		test("SIG_IGN handler",
			runChild(cmd.getString(),"ctrlc-ignore",
						true,0,0));
		test("handler",
			runChild(cmd.getString(),"ctrlc-handler",
						true,0,0));
		test("deleted handler",
			runChild(cmd.getString(),"ctrlc-deleted",
						true,0,0));
		stdoutput.printf("\n");

		stdoutput.printf("crash...\n");
		test("handler",
			runChild(cmd.getString(),"crash-handler",
						false,0,5));
		test("deleted handler",
			runChild(cmd.getString(),"crash-deleted",
						false,0,5));
		test("handler with SIGINT ignored",
			runChild(cmd.getString(),"crash-ignoresignals",
						false,0,5));
		#ifdef _WIN32
		test("SIG_DFL handler",
			runChild(cmd.getString(),"crash-default",
						false,SIGSEGV,0));
		test("SIG_IGN handler",
			runChild(cmd.getString(),"crash-ignore",
						false,SIGSEGV,0));
		#endif

		stdoutput.printf("\n");
		return 0;
	}

	const char	*mode=argv[1];

	if (!charstring::compare(mode,"ctrlc-none")) {

		// Ctrl-C should end this process
		createReadyFile();
		snooze::macrosnooze(10);

	} else if (!charstring::compare(mode,"ctrlc-default")) {

		// Ctrl-C should end this process
		signalhandler	defaulthandler;
		defaulthandler.setHandler((void(*)(int32_t))SIG_DFL);
		defaulthandler.handleSignal(SIGINT);
		createReadyFile();
		snooze::macrosnooze(10);

	} else if (!charstring::compare(mode,"ctrlc-ignore")) {

		// ignore Ctrl-C
		signalhandler	ignorehandler;
		ignorehandler.setHandler((void(*)(int32_t))SIG_IGN);
		ignorehandler.handleSignal(SIGINT);
		createReadyFile();
		snooze::macrosnooze(3);
		return 0;

	} else if (!charstring::compare(mode,"ctrlc-handler")) {

		// handle Ctrl-C
		signalhandler	inthandler;
		inthandler.setHandler(handleSigint);
		inthandler.handleSignal(SIGINT);
		createReadyFile();
		waitForSigint();
		return (gotsigint)?0:NOSIGNAL;

	} else if (!charstring::compare(mode,"ctrlc-deleted")) {

		// handle Ctrl-C with a deleted handler
		setDeletedHandler(handleSigint,SIGINT);
		createReadyFile();
		waitForSigint();
		return (gotsigint)?0:NOSIGNAL;

	} else if (!charstring::compare(mode,"crash-handler")) {

		// the handler should end this process with exit code 5
		signalhandler	crashhandler;
		crashhandler.setHandler(handleCrash);
		crashhandler.handleSignal(SIGSEGV);
		process::raiseSignal(SIGSEGV);

	} else if (!charstring::compare(mode,"crash-deleted")) {

		// the deleted handler should end this process with exit code 5
		setDeletedHandler(handleCrash,SIGSEGV);
		process::raiseSignal(SIGSEGV);

	} else if (!charstring::compare(mode,"crash-ignoresignals")) {

		// the handler should end this process with exit code 5
		signalhandler	crashhandler;
		crashhandler.setHandler(handleCrash);
		crashhandler.handleSignal(SIGSEGV);
		signalset	ignoreset;
		ignoreset.addSignal(SIGINT);
		signalmanager::ignoreSignals(&ignoreset);
		process::raiseSignal(SIGSEGV);

	} else if (!charstring::compare(mode,"crash-default")) {

		// the crash should end this process
		signalhandler	defaulthandler;
		defaulthandler.setHandler((void(*)(int32_t))SIG_DFL);
		defaulthandler.handleSignal(SIGSEGV);
		process::raiseSignal(SIGSEGV);

	} else if (!charstring::compare(mode,"crash-ignore")) {

		// the crash should end this process
		signalhandler	ignorehandler;
		ignorehandler.setHandler((void(*)(int32_t))SIG_IGN);
		ignorehandler.handleSignal(SIGSEGV);
		process::raiseSignal(SIGSEGV);
	}

	return NOSIGNAL;
}
