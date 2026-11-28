// Copyright (c) David Muse
// See the file COPYING for more information

#include <rudiments/signalclasses.h>
#include <rudiments/process.h>
#include <rudiments/stringbuffer.h>
#include <rudiments/charstring.h>
#include <rudiments/directory.h>
#include <rudiments/permissions.h>
#include <rudiments/file.h>
#include <rudiments/snooze.h>
#include <rudiments/stdio.h>
#include "test.cpp"

// the blocked child creates this file while its alarm is held
#define HELDFILE	"alarmheld"

bool	gotalarm=false;
void handleAlarm(int32_t sig) {
	gotalarm=true;
}

pid_t	childpid=-1;
bool	timedout=false;
void handleTimeout(int32_t sig) {
	timedout=true;
	if (childpid>0) {
		process::sendSignal(childpid,SIGKILL);
	}
}

bool runChild(const char *cmd, const char *mode, bool expectalarm) {

	// spawn this program as a child
	const char	*args[]={"alarm",mode,NULL};
	childpid=process::spawn(cmd,args,false);
	if (childpid==-1) {
		return false;
	}

	// The parent's own alarm kills a child that outlives it, so a broken
	// alarm in the child fails the test rather than hanging it.
	signalmanager::alarm(60);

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
	if (!waited || timedout) {
		return false;
	}

	// An alarm with no handler ends a Windows process with exit code
	// 142, and a Unix process with SIGALRM.
	#ifdef _WIN32
		return (expectalarm)?(status==128+SIGALRM):(status==0);
	#else
		return (expectalarm)?
			(state==TERMINATED_CHILDSTATECHANGE &&
						signum==SIGALRM):
			(state==EXIT_CHILDSTATECHANGE && !status);
	#endif
}

int main(int argc, const char **argv) {

	if (argc==1) {

		header("alarm");

		// build the path to this program
		stringbuffer	cmd;
		char	*pwd=directory::getCurrentWorkingDirectory();
		cmd.append(pwd)->append("/alarm");
		#ifdef _WIN32
			cmd.append(".exe");
		#endif
		delete[] pwd;

		// bound each child
		signalhandler	timeouthandler;
		timeouthandler.setHandler(handleTimeout);
		timeouthandler.handleSignal(SIGALRM);

		test("no handler",
			runChild(cmd.getString(),"nohandler",true));
		test("SIG_IGN handler",
			runChild(cmd.getString(),"ignore",false));
		test("handler",
			runChild(cmd.getString(),"handler",false));

		// the child must live until it unblocks SIGALRM, then die
		file::remove(HELDFILE);
		bool	died=runChild(cmd.getString(),"blocked",true);
		bool	held=file::exists(HELDFILE);
		file::remove(HELDFILE);
		test("ignoreSignals",held && died);

		stdoutput.printf("\n");
		return 0;
	}

	const char	*mode=argv[1];

	if (!charstring::compare(mode,"nohandler")) {

		// the alarm should end this process
		signalmanager::alarm(1);
		snooze::macrosnooze(20);

	} else if (!charstring::compare(mode,"ignore")) {

		// ignore the alarm
		signalhandler	ignorehandler;
		ignorehandler.setHandler((void(*)(int32_t))SIG_IGN);
		ignorehandler.handleSignal(SIGALRM);
		signalmanager::alarm(1);
		snooze::macrosnooze(3);

	} else if (!charstring::compare(mode,"handler")) {

		// handle the alarm
		signalhandler	alarmhandler;
		alarmhandler.setHandler(handleAlarm);
		alarmhandler.handleSignal(SIGALRM);
		signalmanager::alarm(1);
		for (uint16_t i=0; i<10 && !gotalarm; i++) {
			snooze::macrosnooze(1);
		}
		return (gotalarm)?0:1;

	} else if (!charstring::compare(mode,"blocked")) {

		// block SIGALRM and let the alarm come while it is blocked
		signalset	alarmset;
		alarmset.addSignal(SIGALRM);
		signalmanager::ignoreSignals(&alarmset);
		signalmanager::alarm(1);
		snooze::macrosnooze(3);

		// tell the parent that this process outlived the alarm
		file	heldfile;
		heldfile.create(HELDFILE,
				permissions::parsePermString("rw-------"));
		heldfile.close();

		// unblock SIGALRM, which should end this process
		signalset	noset;
		signalmanager::ignoreSignals(&noset);
		snooze::macrosnooze(20);
	}

	return 0;
}
