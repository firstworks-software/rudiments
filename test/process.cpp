// Copyright (c) David Muse
// See the file COPYING for more information

#include <rudiments/process.h>
#include <rudiments/permissions.h>
#include <rudiments/stringbuffer.h>
#include <rudiments/directory.h>
#include <rudiments/file.h>
#include <rudiments/stdio.h>
#include <rudiments/snooze.h>
#include <rudiments/charstring.h>
#include <rudiments/signalclasses.h>
#ifdef _WIN32
	#include <windows.h>
#endif
#include "test.cpp"

int main(int argc, const char **argv) {

#ifdef _WIN32
	// as a child, just exit with the code that was passed in
	if (argc==3 && !charstring::compare(argv[1],"child")) {
		return (int)charstring::convertToInteger(argv[2]);
	}
#endif

	header("process");

	pid_t	pid=process::getProcessId();
	pid_t	ppid=process::getParentProcessId();
	pid_t	pgid=process::getProcessGroupId();
	uid_t	uid=process::getUserId();
	uid_t	euid=process::getEffectiveUserId();
	gid_t	gid=process::getGroupId();
	gid_t	egid=process::getEffectiveGroupId();

	/*pid_t	sid=process::getSessionId();
	stdoutput.printf("pid: %d\n",pid);
	stdoutput.printf("ppid: %d\n",ppid);
	stdoutput.printf("pgid: %d\n",pgid);
	stdoutput.printf("sid: %d\n",sid);
	stdoutput.printf("uid: %d\n",uid);
	stdoutput.printf("euid: %d\n",euid);
	stdoutput.printf("gid: %d\n",gid);
	stdoutput.printf("egid: %d\n",egid);*/

	test("pid",pid>1);
	test("ppid",ppid>1);
#ifndef _WIN32
	#ifdef RUDIMENTS_HAVE_GETPGID
	test("pgid",pgid>1);
	#else
	test("pgid",pgid==-1);
	#endif
	test("uid/euid",uid==euid);
	test("gid/egid",gid==egid);
#endif


	stringbuffer	cmd;
#ifdef _WIN32
	cmd.append(directory::getCurrentWorkingDirectory())->
					append("\\")->append("ls.bat");
	const char	*args[]={"ls","..\\",NULL};
#else
	cmd.append("/bin/ls");
	const char	*args[]={"ls","../",NULL};
#endif


	test("create pidfile",process::createPidFile("pidfile",
				permissions::parsePermString("rw-r--r--")));
	test("check pidfile",process::checkForPidFile("pidfile"));
	file::remove("pidfile");
	stdoutput.printf("\n");

	test("spawn",process::spawn(cmd.getString(),args,false)>1);
	snooze::macrosnooze(1);
	stdoutput.printf("\n");

#if defined(_WIN32) && _WIN32_WINNT>=0x0501
	// run this program as a child that exits with a given code
	stringbuffer	childcmd;
	char		*pwd=directory::getCurrentWorkingDirectory();
	childcmd.append(pwd)->append("\\process.exe");
	delete[] pwd;
	const char	*childargs0[]={"process","child","0",NULL};
	const char	*childargs3[]={"process","child","3",NULL};
	const char	*childargs4[]={"process","child","4",NULL};
	const char	*childargs5[]={"process","child","5",NULL};

	// a hung child ends this test rather than hanging it
	signalmanager::alarm(60);

	// spawn and wait must not leak handles
	DWORD	before=0;
	DWORD	after=0;
	bool	spawned=true;
	pid_t	childpid=process::spawn(childcmd.getString(),childargs0,false);
	spawned=(childpid>1 && process::wait(childpid));
	GetProcessHandleCount(GetCurrentProcess(),&before);
	for (uint16_t i=0; i<20; i++) {
		childpid=process::spawn(childcmd.getString(),childargs0,false);
		spawned=(spawned && childpid>1 && process::wait(childpid));
	}
	GetProcessHandleCount(GetCurrentProcess(),&after);
	test("spawn/wait handle count",spawned && after<=before+5);

	// wait on a child that exited already
	int32_t	status=-1;
	childpid=process::spawn(childcmd.getString(),childargs3,false);
	snooze::macrosnooze(2);
	test("wait after exit",
		process::wait(childpid,&status) && status==3);

	// wait on two children in reverse order
	int32_t	status1=-1;
	int32_t	status2=-1;
	pid_t	childpid1=process::spawn(childcmd.getString(),
						childargs4,false);
	pid_t	childpid2=process::spawn(childcmd.getString(),
						childargs5,false);
	test("wait in reverse order",
		process::wait(childpid2,&status2) && status2==5 &&
		process::wait(childpid1,&status1) && status1==4);

	// a pid that was never spawned
	status=-1;
	test("wait on unknown pid",!process::wait(0,&status));

	// a pid that was already waited on
	childpid=process::spawn(childcmd.getString(),childargs0,false);
	test("wait twice on one pid",
		process::wait(childpid) && !process::wait(childpid));

	// spawn a bare name with a longer short name
	status=-1;
	const char	*barechildargs[]={"p.p","child","6",NULL};
	bool		copied=CopyFile("process.exe","p.p.exe",FALSE);
	childpid=-1;
	if (copied) {
		childpid=process::spawn("p.p.exe",barechildargs,false);
	}
	test("spawn bare name with a longer short name",
		copied && childpid>1 &&
		process::wait(childpid,&status) && status==6);
	file::remove("p.p.exe");

	// spawn must not keep handles when waiting for children
	process::setWaitForChildren(true);
	spawned=true;
	GetProcessHandleCount(GetCurrentProcess(),&before);
	for (uint16_t i=0; i<20; i++) {
		childpid=process::spawn(childcmd.getString(),childargs0,false);
		spawned=(spawned && childpid>1);
	}
	GetProcessHandleCount(GetCurrentProcess(),&after);
	test("setWaitForChildren spawn handle count",
		spawned && after<=before+5);

	// wait fails on a child spawned while waiting for children
	childpid=process::spawn(childcmd.getString(),childargs0,false);
	test("setWaitForChildren wait",childpid>1 && !process::wait(childpid));

	// wait works again once waiting for children is off
	process::setWaitForChildren(false);
	status=-1;
	childpid=process::spawn(childcmd.getString(),childargs3,false);
	test("setWaitForChildren off",
		childpid>1 && process::wait(childpid,&status) && status==3);

	signalmanager::alarm(0);
	stdoutput.printf("\n");
#endif

	process::exec(cmd.getString(),args);
}
