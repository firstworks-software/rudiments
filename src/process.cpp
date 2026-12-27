// Copyright (c) David Muse
// See the COPYING file for more information

#include <rudiments/process.h>
#include <rudiments/error.h>
#include <rudiments/snooze.h>
#include <rudiments/directory.h>
#include <rudiments/userentry.h>
#include <rudiments/groupentry.h>
#include <rudiments/file.h>
#include <rudiments/permissions.h>
#include <rudiments/charstring.h>
#include <rudiments/error.h>
#include <rudiments/stdio.h>
#ifdef RUDIMENTS_HAVE_CREATE_PROCESS
	#include <rudiments/stringbuffer.h>
	#include <rudiments/environment.h>
	#include <rudiments/bytestring.h>
#endif
#if defined(RUDIMENTS_HAVE_CREATE_PROCESS) && defined(_WIN32)
	#include <rudiments/threadmutex.h>
	#include <rudiments/dictionary.h>
#endif
#ifdef RUDIMENTS_HAVE_EXECINFO_H
	#include <execinfo.h>
#endif


#ifndef __USE_XOPEN_EXTENDED
	// for getsid()
	#define __USE_XOPEN_EXTENDED
#endif
#ifdef RUDIMENTS_HAVE_GRP_H
	#include <grp.h>
#endif
#ifdef RUDIMENTS_HAVE_UNISTD_H
	#include <unistd.h>
#endif

// for exit()
#ifdef RUDIMENTS_HAVE_STDLIB_H
	#include <stdlib.h>
#endif

#ifdef RUDIMENTS_HAVE_WINDOWS_H
	#include <windows.h>
#endif
#ifdef RUDIMENTS_HAVE_TLHELP32_H
	#include <tlhelp32.h>
#endif
#ifdef RUDIMENTS_HAVE_DBGHELP_H
	#include <dbghelp.h>
#endif

// for umask
#ifdef RUDIMENTS_HAVE_SYS_STAT_H
	#include <sys/stat.h>
#endif

// for GetCurrentProcessId on windows
#ifdef RUDIMENTS_HAVE_PROCESS_H
	#include <process.h>
#endif

// for waitpid...
#if defined(RUDIMENTS_HAVE_SYS_WAIT_H)
	#include <sys/wait.h>
#endif

signalhandler	process::_deadchildhandler;
signalhandler	process::_shutdownhandler;
signalhandler	process::_crashhandler;

void		(*process::_shutdownfunc)(int32_t);
void		(*process::_crashfunc)(int32_t);

bool		process::_retry=true;

volatile sig_atomic_t	process::_shutdownflag=0;
int32_t			process::_shutdownsignal=-1;

bool process::createPidFile(const char *filename, mode_t permissions) {
	char	*pid=charstring::parseNumber((uint64_t)process::getProcessId());
	file	pidfile;
	bool	retval=(pidfile.create(filename,permissions) &&
			pidfile.write(pid)==(ssize_t)charstring::getLength(pid));
	delete[] pid;
	return retval;
}

int64_t process::checkForPidFile(const char *filename) {
	char	*pidstring=file::getContents(filename);
	int64_t	retval=(pidstring && pidstring[0])?
				charstring::convertToInteger(pidstring):-1;
	delete[] pidstring;
	return retval;
}

pid_t process::getProcessId() {
	#if defined(RUDIMENTS_HAVE_GETCURRENTPROCESSID)
		return GetCurrentProcessId();
	#elif defined(RUDIMENTS_HAVE_GETPID)
		return getpid();
	#else
		#error no getpid or anything like it
	#endif
}

pid_t process::getParentProcessId() {
	#if defined(RUDIMENTS_HAVE_GETPPID)
		return getppid();
	#elif defined(RUDIMENTS_HAVE_PROCESS32FIRST) && _WIN32_WINNT>=0x0500
		HANDLE	snap=CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS,0);
		if (snap==INVALID_HANDLE_VALUE) {
			return -1;
		}
		PROCESSENTRY32	pe;
		pe.dwSize=sizeof(pe);
		pid_t	mypid=getProcessId();
		pid_t	ppid=-1;
		if (Process32First(snap,&pe)) {
			do {
				if (pe.th32ProcessID==mypid) {
					ppid=pe.th32ParentProcessID;
					break;
				}
			} while (Process32Next(snap,&pe));
		}
		CloseHandle(snap);
		return ppid;
	#else
		RUDIMENTS_SET_ENOSYS
		return 0;
	#endif
}

pid_t process::getProcessGroupId() {
	return getProcessGroupId(0);
}

pid_t process::getProcessGroupId(pid_t pid) {
	#if defined(RUDIMENTS_HAVE_GETPGID)
		return getpgid(pid);
	#else
		// minix doesn't have the notion of process groups
		// windows does, but they don't appear to have ID's
		RUDIMENTS_SET_ENOSYS
		return -1;
	#endif
}

bool process::setProcessGroupId() {
	return setProcessGroupId(0);
}

bool process::setProcessGroupId(pid_t pgid) {
	return setProcessGroupId(0,pgid);
}

bool process::setProcessGroupId(pid_t pid, pid_t pgid) {
	#if defined(RUDIMENTS_HAVE_SETPGID)
		return !setpgid(pid,pgid);
	#else
		// minix doesn't have the notion of process groups
		// windows does, but they don't appear to have ID's
		RUDIMENTS_SET_ENOSYS
		return false;
	#endif
}

pid_t process::getSessionId() {
	return getSessionId(0);
}

pid_t process::getSessionId(pid_t pid) {
	#if defined(RUDIMENTS_HAVE_GETSID)
		return getsid(pid);
	#else
		// windows doesn't have the notion of sessions
		RUDIMENTS_SET_ENOSYS
		return -1;
	#endif
}

pid_t process::createNewSession() {
	#ifdef RUDIMENTS_HAVE_SETSID
		return setsid();
	#else
		// windows doesn't have the notion of sessions
		RUDIMENTS_SET_ENOSYS
		return -1;
	#endif
}

uid_t process::getUserId() {
	#if defined(RUDIMENTS_HAVE_GETUID)
		return getuid();
	#elif defined(RUDIMENTS_HAVE_GETUSERNAME)
		DWORD	size=0;
		GetUserName(NULL,&size);
		if (size<1) {
			return (uid_t)-1;
		}
		CHAR	*buffer=new CHAR[size];
		if (GetUserName(buffer,&size)==FALSE) {
			delete[] buffer;
			return (uid_t)-1;
		}
		uid_t	uid=userentry::getUserId(buffer);
		delete[] buffer;
		return uid;
	#else
		#error no getuid or anything like it
	#endif
}

uid_t process::getEffectiveUserId() {
	#if defined(RUDIMENTS_HAVE_GETEUID)
		return geteuid();
	#else
		// windows doesn't have the notion of effective vs. actual
		// user id's, so we'll return the actual user id
		return getUserId();
	#endif
}

bool process::setUserId(uid_t uid) {
	#if defined(RUDIMENTS_HAVE_SETUID)
		#if defined(RUDIMENTS_HAVE_SETGROUPS)
			// If we're changing from root to another user, be sure
			// to drop all group permissions first.  This will fail
			// if we're not root, so there's no need to check the
			// result.
			setgroups(0,NULL);
		#endif
		return !setuid(uid);
	#else
		RUDIMENTS_SET_ENOSYS
		return false;
	#endif
}

bool process::setUser(const char *username) {
	uid_t	userid=userentry::getUserId(username);
	return (userid!=(uid_t)-1)?setUserId(userid):true;
}

#ifdef RUDIMENTS_HAVE_SETEUID_BUT_NOT_DEFINED
extern "C" int seteuid(uid_t euid);
#endif

bool process::setEffectiveUserId(uid_t uid) {
	#if defined(RUDIMENTS_HAVE_SETEUID)
		return !seteuid(uid);
	#elif defined(RUDIMENTS_HAVE_SYSCALL_SETEUID)
		return !syscall(SYS_seteuid,uid);
	#else
		// windows doesn't have the notion of effective user id's
		RUDIMENTS_SET_ENOSYS
		return false;
	#endif
}

bool process::setEffectiveUser(const char *username) {
	uid_t	userid=userentry::getUserId(username);
	return (userid!=(uid_t)-1)?setEffectiveUserId(userid):true;
}

bool process::setRealAndEffectiveUserId(uid_t uid, uid_t euid) {
	#if defined(RUDIMENTS_HAVE_SETREUID)
		return !setreuid(uid,euid);
	#else
		return setUserId(uid) && setEffectiveUserId(euid);
	#endif
}

gid_t process::getGroupId() {
	#if defined(RUDIMENTS_HAVE_GETUID)
		return getgid();
	#elif defined(RUDIMENTS_HAVE_GETUSERNAME)
		// windows doesn't have the notion of group-thread association
		// but we can return the primary group of the user associated
		// with the thread
		userentry	uent;
		uent.open(getUserId());
		return uent.getPrimaryGroupId();
	#else
		#error no getgid or anything like it
	#endif
}

gid_t process::getEffectiveGroupId() {
	#if defined(RUDIMENTS_HAVE_GETEGID)
		return getegid();
	#else
		// windows doesn't have the notion of effective vs. actual
		// group id's, so we'll return the actual group id
		return getGroupId();
	#endif
}

bool process::setGroupId(gid_t gid) {
	#if defined(RUDIMENTS_HAVE_SETUID)
		return !setgid(gid);
	#else
		RUDIMENTS_SET_ENOSYS
		return false;
	#endif
}

bool process::setGroup(const char *groupname) {
	gid_t	groupid=groupentry::getGroupId(groupname);
	return (groupid!=(gid_t)-1)?setGroupId(groupid):true;
}

#ifdef RUDIMENTS_HAVE_SETEGID_BUT_NOT_DEFINED
extern "C" int setegid(gid_t egid);
#endif

bool process::setEffectiveGroupId(gid_t gid) {
	#if defined(RUDIMENTS_HAVE_SETEGID)
		return !setegid(gid);
	#else
		// windows doesn't have the notion of effective group id's
		RUDIMENTS_SET_ENOSYS
		return false;
	#endif
}

bool process::setEffectiveGroup(const char *groupname) {
	gid_t	groupid=groupentry::getGroupId(groupname);
	return (groupid!=(gid_t)-1)?setEffectiveGroupId(groupid):true;
}

bool process::setRealAndEffectiveGroupId(gid_t gid, gid_t egid) {
	#if defined(RUDIMENTS_HAVE_SETREUID)
		return !setregid(gid,egid);
	#else
		return setGroupId(gid) && setEffectiveGroupId(egid);
	#endif
}

mode_t process::setFileCreationMask(mode_t mask) {
	#if defined(RUDIMENTS_HAVE_UMASK)
		return ::umask(mask);
	#else
		RUDIMENTS_SET_ENOSYS
		return 0;
	#endif
}

pid_t process::fork() {
	#if defined(RUDIMENTS_HAVE_FORK)
		pid_t	result;
		error::clearError();
		do {
			result=::fork();
			if (result==-1 &&
				error::getErrorNumber()==EAGAIN && _retry) {
				snooze::macrosnooze(1);
				continue;
			}
		} while (result==-1 && error::getErrorNumber()==EINTR &&
							!getShutDownFlag());
		return result;
	#else
		RUDIMENTS_SET_ENOSYS
		return -1;
	#endif
}

bool process::supportsFork() {
	#if defined(RUDIMENTS_HAVE_FORK)
		return true;
	#else
		return false;
	#endif
}

bool process::exec(const char *command, const char * const *args) {
	#if defined(RUDIMENTS_HAVE_EXECVP)
		return execvp(command,(char * const *)args)!=-1;
	#elif defined(RUDIMENTS_HAVE_CREATE_PROCESS)
		if (spawn(command,args,false)) {
			exit(0);
		}
		return false;
	#else
		RUDIMENTS_SET_ENOSYS
		return false;
	#endif
}

#if defined(RUDIMENTS_HAVE_CREATE_PROCESS)
static char *quoteArg(const char *arg) {

	// put quotes around args that contain spaces...
	if (!charstring::contains(arg," ")) {
		return charstring::duplicate(arg);
	}

	size_t	quotedarglen=charstring::getLength(arg);
	char	*quotedarg=new char[charstring::getLength(arg)+4];

	charstring::copy(quotedarg,"\"");
	charstring::append(quotedarg,arg);

	// if the last character is a backslash, then escape it using another
	// backslash, otherwise windows will think that the trailing \"
	// means "include a literal quote"
	if (arg[quotedarglen-1]=='\\') {
		charstring::append(quotedarg,"\\");
	}

	charstring::append(quotedarg,"\"");

	return quotedarg;
}
#endif

#if defined(RUDIMENTS_HAVE_CREATE_PROCESS) && defined(_WIN32)
// process handles of spawned children, by pid; a NULL handle means the pid
// was spawned here, but its handle has already been released
static dictionary< pid_t, HANDLE >	_spawnedhandles;
static threadmutex			_spawnedhandlesmutex;
static bool				_closespawnedhandles=false;
#endif

#if defined(_WIN32)
static bool isWow64(HANDLE process, BOOL *wow64) {

	// without IsWow64Process, there is no WOW64
	*wow64=FALSE;
	HMODULE	kernel32=GetModuleHandle("kernel32");
	if (!kernel32) {
		return true;
	}
	BOOL	(WINAPI *iswow64process)(HANDLE,BOOL *)=
			(BOOL (WINAPI *)(HANDLE,BOOL *))
			GetProcAddress(kernel32,"IsWow64Process");
	if (!iswow64process) {
		return true;
	}
	return (iswow64process(process,wow64)!=FALSE);
}

static void enableCtrlC(HANDLE child) {

	// Windows sets bit 0x1 of the undocumented ConsoleFlags member of the
	// child's RTL_USER_PROCESS_PARAMETERS to disable Ctrl-C.
	// SetConsoleCtrlHandler(NULL,TRUE) sets it, and so do
	// CREATE_NEW_PROCESS_GROUP and an ssh session.  The child is created
	// suspended, so that the bit is cleared before it runs.
	//
	// The PEB holds a pointer to the parameters at 0x20 (x64) or 0x10
	// (x86), and ConsoleFlags is at 0x18 (x64) or 0x14 (x86) in them.
	// These offsets were checked on Windows 7 SP1, x64, WOW64 and native
	// x86.  Each check that fails leaves the child as it is.

	// get the functions
	HMODULE	ntdll=GetModuleHandle("ntdll");
	if (!ntdll) {
		return;
	}
	LONG	(NTAPI *ntqueryinformationprocess)
			(HANDLE,ULONG,void *,ULONG,ULONG *)=
		(LONG (NTAPI *)(HANDLE,ULONG,void *,ULONG,ULONG *))
			GetProcAddress(ntdll,"NtQueryInformationProcess");
	if (!ntqueryinformationprocess) {
		return;
	}

	// the parent and child must have the same bitness
	BOOL	parentwow64;
	BOOL	childwow64;
	if (!isWow64(GetCurrentProcess(),&parentwow64) ||
		!isWow64(child,&childwow64) ||
		parentwow64!=childwow64) {
		return;
	}

	// get the address of the PEB from ProcessBasicInformation
	void	*basicinfo[6];
	if (ntqueryinformationprocess(child,0,basicinfo,
					sizeof(basicinfo),NULL)!=0) {
		return;
	}
	char	*peb=(char *)basicinfo[1];

	// get the address of the parameters
	#ifdef _WIN64
		char	*paramsaddr=peb+0x20;
	#else
		char	*paramsaddr=peb+0x10;
	#endif
	char	*params=NULL;
	if (!ReadProcessMemory(child,paramsaddr,
				&params,sizeof(params),NULL) || !params) {
		return;
	}

	// read the start of the parameters
	struct {
		ULONG	maximumlength;
		ULONG	length;
		ULONG	flags;
		ULONG	debugflags;
		HANDLE	consolehandle;
		ULONG	consoleflags;
	} header;
	if (!ReadProcessMemory(child,params,
				&header,sizeof(header),NULL)) {
		return;
	}

	// check the layout
	if (!(header.flags&1) ||
		header.length>header.maximumlength ||
		header.length<sizeof(header) ||
		(header.consoleflags&~1)) {
		return;
	}

	// clear the bit
	if (header.consoleflags&1) {
		ULONG	consoleflags=header.consoleflags&~1;
		WriteProcessMemory(child,
			params+((char *)&header.consoleflags-(char *)&header),
			&consoleflags,sizeof(consoleflags),NULL);
	}
}

static HANDLE openTargetProcess(pid_t processid) {

	// open the target process
	HANDLE	targetprocess=OpenProcess(PROCESS_CREATE_THREAD|
						PROCESS_QUERY_INFORMATION|
						PROCESS_VM_OPERATION|
						PROCESS_VM_WRITE|
						PROCESS_VM_READ,
						FALSE,processid);
	if (!targetprocess) {
		error::setErrorNumber(
			(GetLastError()==ERROR_ACCESS_DENIED)?EPERM:ESRCH);
		return NULL;
	}

	// the sender and target must have the same bitness
	BOOL	senderwow64;
	BOOL	targetwow64;
	if (!isWow64(GetCurrentProcess(),&senderwow64) ||
		!isWow64(targetprocess,&targetwow64) ||
		senderwow64!=targetwow64) {
		CloseHandle(targetprocess);
		RUDIMENTS_SET_ENOSYS
		return NULL;
	}
	return targetprocess;
}

static bool sendCtrlEvent(pid_t processid, DWORD event) {

	// open the target process
	HANDLE	targetprocess=openTargetProcess(processid);
	if (!targetprocess) {
		return false;
	}

	// find CtrlRoutine
	FARPROC	ctrlroutine=NULL;
	HMODULE	lib=GetModuleHandle("kernel32");
	if (lib) {
		ctrlroutine=GetProcAddress(lib,"CtrlRoutine");
	}
	if (!ctrlroutine) {
		lib=GetModuleHandle("kernelbase");
		if (lib) {
			ctrlroutine=GetProcAddress(lib,"CtrlRoutine");
		}
	}
	// 32-bit Windows before Windows 7 does not export CtrlRoutine, so
	// ENOSYS is the documented result there.
	if (!ctrlroutine) {
		CloseHandle(targetprocess);
		RUDIMENTS_SET_ENOSYS
		return false;
	}

	// CtrlRoutine runs the console control handlers of the process it
	// runs in, for the event that it is passed.  kernel32 loads at the
	// same address in every process of one bitness, so the address is
	// valid in the target too.  The thread is never waited on, because
	// it runs the target's handlers, which can block or exit.
	HANDLE	otherthread=CreateRemoteThread(targetprocess,NULL,0,
					(LPTHREAD_START_ROUTINE)ctrlroutine,
					(void *)(size_t)event,0,NULL);
	if (otherthread) {
		CloseHandle(otherthread);
	}
	CloseHandle(targetprocess);
	return (otherthread!=NULL);
}

static bool raiseCtrlEvent(DWORD event) {

	// find CtrlRoutine
	FARPROC	ctrlroutine=NULL;
	HMODULE	lib=GetModuleHandle("kernel32");
	if (lib) {
		ctrlroutine=GetProcAddress(lib,"CtrlRoutine");
	}
	if (!ctrlroutine) {
		lib=GetModuleHandle("kernelbase");
		if (lib) {
			ctrlroutine=GetProcAddress(lib,"CtrlRoutine");
		}
	}
	// 32-bit Windows before Windows 7 does not export CtrlRoutine, so
	// ENOSYS is the documented result there.
	if (!ctrlroutine) {
		RUDIMENTS_SET_ENOSYS
		return false;
	}

	// Ctrl-C reaches no handler while it is disabled, so enable it first.
	if (event==CTRL_C_EVENT) {
		SetConsoleCtrlHandler((PHANDLER_ROUTINE)NULL,FALSE);
	}
	LPTHREAD_START_ROUTINE	routine=(LPTHREAD_START_ROUTINE)ctrlroutine;

	// get the start address of this thread from
	// ThreadQuerySetWin32StartAddress
	void	*startaddress=NULL;
	HMODULE	ntdll=GetModuleHandle("ntdll");
	if (ntdll) {
		LONG	(NTAPI *ntqueryinformationthread)
				(HANDLE,ULONG,void *,ULONG,ULONG *)=
			(LONG (NTAPI *)(HANDLE,ULONG,void *,ULONG,ULONG *))
				GetProcAddress(ntdll,
						"NtQueryInformationThread");
		if (ntqueryinformationthread &&
			ntqueryinformationthread(GetCurrentThread(),9,
						&startaddress,
						sizeof(startaddress),
						NULL)!=0) {
			startaddress=NULL;
		}
	}

	// Windows runs one console control handler at a time, so a raise from
	// inside a handler would wait forever on a new thread.  Run CtrlRoutine
	// on this thread instead.
	if (startaddress==(void *)ctrlroutine) {
		routine((void *)(size_t)event);
		return true;
	}

	// Otherwise, run CtrlRoutine on a new thread, as Windows does for a
	// real Ctrl-C or Ctrl-Break, and wait for the handlers to finish.
	HANDLE	thread=CreateThread(NULL,0,routine,
					(void *)(size_t)event,0,NULL);
	if (!thread) {
		error::setErrorNumber(EAGAIN);
		return false;
	}
	WaitForSingleObject(thread,INFINITE);
	CloseHandle(thread);
	return true;
}

// The crash filter in signalclasses.cpp tells a raise from a real fault by
// this value on the exception.  It must match the one there.
#define CRASHRAISEDMARKER	0x72756469

static DWORD crashException(int32_t signum) {

	// The crash filter in signalclasses.cpp must map each of these codes
	// back to the same signal.
	switch (signum) {
		case SIGSEGV:
			return EXCEPTION_ACCESS_VIOLATION;
		case SIGFPE:
			return EXCEPTION_INT_DIVIDE_BY_ZERO;
		case SIGILL:
			return EXCEPTION_ILLEGAL_INSTRUCTION;
		case SIGABRT:
			// c++ throw
			return 0xE06D7363;
	}
	return 0;
}

static bool sendCrashException(pid_t processid, DWORD code) {

	// open the target process
	HANDLE	targetprocess=openTargetProcess(processid);
	if (!targetprocess) {
		return false;
	}

	// find RtlRaiseException
	FARPROC	rtlraiseexception=NULL;
	HMODULE	ntdll=GetModuleHandle("ntdll");
	if (ntdll) {
		rtlraiseexception=GetProcAddress(ntdll,"RtlRaiseException");
	}
	if (!rtlraiseexception) {
		CloseHandle(targetprocess);
		RUDIMENTS_SET_ENOSYS
		return false;
	}

	// build a continuable exception record, marked as a raise
	EXCEPTION_RECORD	record;
	bytestring::zero(&record,sizeof(record));
	record.ExceptionCode=code;
	record.NumberParameters=1;
	record.ExceptionInformation[0]=CRASHRAISEDMARKER;

	// RtlRaiseException writes the exception address into the record, so
	// the copy in the target must be writable.
	void	*remoterecord=VirtualAllocEx(targetprocess,NULL,
						sizeof(record),
						MEM_COMMIT|MEM_RESERVE,
						PAGE_READWRITE);
	if (!remoterecord) {
		CloseHandle(targetprocess);
		error::setErrorNumber(EAGAIN);
		return false;
	}
	if (!WriteProcessMemory(targetprocess,remoterecord,
					&record,sizeof(record),NULL)) {
		VirtualFreeEx(targetprocess,remoterecord,0,MEM_RELEASE);
		CloseHandle(targetprocess);
		error::setErrorNumber(EAGAIN);
		return false;
	}

	// RtlRaiseException takes one pointer, as a thread start routine
	// does.  The exception is continuable, so the thread ends when the
	// target's handler returns.  ntdll loads at the same address in every
	// process of one bitness, so the address is valid in the target too.
	HANDLE	thread=CreateRemoteThread(targetprocess,NULL,0,
				(LPTHREAD_START_ROUTINE)rtlraiseexception,
				remoterecord,0,NULL);
	if (!thread) {
		VirtualFreeEx(targetprocess,remoterecord,0,MEM_RELEASE);
		CloseHandle(targetprocess);
		error::setErrorNumber(EAGAIN);
		return false;
	}

	// Free the record only after the thread ends.  A handler that blocks
	// can outlast the wait, and then the record stays in the target.  If
	// the handler ended the target, then the free fails, which is harmless.
	if (WaitForSingleObject(thread,1000)==WAIT_OBJECT_0) {
		VirtualFreeEx(targetprocess,remoterecord,0,MEM_RELEASE);
	}
	CloseHandle(thread);
	CloseHandle(targetprocess);
	return true;
}
#endif

pid_t process::spawn(const char *command,
				const char * const *args,
				bool detached) {
	#if defined(RUDIMENTS_HAVE_FORK) && defined(RUDIMENTS_HAVE_EXECVP)
		pid_t	child=fork();
		if (child==-1 || child>0) {
			return child;
		}
		exec(command,args);
		::exit(1);
		return -1;
	#elif defined(RUDIMENTS_HAVE_CREATE_PROCESS)

		// get the fully qualified (and then shortened)
		// version of the command
		char	*shortcommand=fullyQualifiedCommand(command);

		// are we trying to run a batch file?
		size_t	shortcommandlen=charstring::getLength(shortcommand);
		bool	batchfile=
			(shortcommandlen>=4 &&
				!charstring::compareIgnoringCase(
					shortcommand+shortcommandlen-4,".bat"));

		// Create the command line from the args...
		// CreateProcess must be able to modify the command line (for
		// some reason, and there's no indication as to whether it could
		// try to use more bytes than originally passed in) and will
		// only accept a command line of 32768 chars or less.
		stringbuffer	cmdl;
		size_t		spaceleft=32768;

		// If we're trying to run a batch file then we need to use
		// cmd.exe as our command and use /c batchfilename [args]
		// as the args, so append /c and the batch file name first.
		if (batchfile) {
			cmdl.append("/c ");
			spaceleft-=3;
			if (spaceleft>shortcommandlen) {
				cmdl.append(shortcommand);
				spaceleft-=shortcommandlen;
			}
		}

		// append the args
		if (args) {
			bool	first=true;
			for (const char * const *arg=args; *arg; arg++) {
				if (!first || batchfile) {
					if (spaceleft>1) {
						cmdl.append(" ");
						spaceleft--;
					} else {
						break;
					}
				}
				if (first) {
					first=false;
				}
				char	*qarg=quoteArg(*arg);
				size_t	size=charstring::getLength(qarg);
				if (spaceleft>size) {
					cmdl.append(qarg);
					delete[] qarg;
					spaceleft-=size;
				} else {
					delete[] qarg;
					break;
				}
			}
		}
		char	*commandline=cmdl.detachString();

		// replace the command with (fully qualified and shortened)
		// cmd.exe if we're trying to run a batch file
		if (batchfile) {
			char	*shortcmd=fullyQualifiedCommand("cmd.exe");
			delete[] shortcommand;
			shortcommand=shortcmd;
		}

		// create the new process and return it's pid on success
		STARTUPINFO		si;
		PROCESS_INFORMATION	pi;
		bytestring::zero(&si,sizeof(si));
		bytestring::zero(&pi,sizeof(pi));
		bool	success=(CreateProcess(shortcommand,commandline,
					NULL,NULL,TRUE,
					((detached)?CREATE_NEW_PROCESS_GROUP:0)|
					CREATE_SUSPENDED,
					NULL,NULL,&si,&pi)==TRUE);
		delete[] shortcommand;
		delete[] commandline;
		if (!success) {
			return -1;
		}

		// enable Ctrl-C in the child and start it
		#if defined(_WIN32)
			enableCtrlC(pi.hProcess);
		#endif
		if (ResumeThread(pi.hThread)==(DWORD)-1) {
			TerminateProcess(pi.hProcess,1);
			CloseHandle(pi.hThread);
			CloseHandle(pi.hProcess);
			return -1;
		}

		// close the thread handle
		CloseHandle(pi.hThread);
		#if defined(_WIN32)
			// Keep the process handle for wait, unless
			// setWaitForChildren(true) was called.  Then release it
			// now, as the automatic wait does on unix, and a later
			// wait on the child fails.
			HANDLE	h=pi.hProcess;
			if (_closespawnedhandles) {
				CloseHandle(h);
				h=NULL;
			}
			_spawnedhandlesmutex.lock();
			_spawnedhandles.setValue(pi.dwProcessId,h);
			_spawnedhandlesmutex.unlock();
		#else
			CloseHandle(pi.hProcess);
		#endif
		return pi.dwProcessId;
	#else
		RUDIMENTS_SET_ENOSYS
		return false;
	#endif
}

char *process::fullyQualifiedCommand(const char *command) {

	#if defined(RUDIMENTS_HAVE_CREATE_PROCESS)
		// if the command doesn't include a backslash then search
		// the path for it
		char	*fqcommand=NULL;
		if (charstring::contains(command,"\\")) {
			fqcommand=charstring::duplicate(command);
		} else {

			// split the PATH on ;'s
			const char	*path=environment::getValue("PATH");
			char		**dirs=NULL;
			uint64_t	dircount=0;
			charstring::split(path,";",true,&dirs,&dircount);

			// search each directory in the PATH
			// (actually, try the current directory first, it's not
			// in the PATH, but should be searched first)
			size_t	cmdlen=charstring::getLength(command);
			for (uint64_t i=0; i<=dircount; i++) {

				char	*dir=NULL;
				if (!i) {
					dir=directory::
						getCurrentWorkingDirectory();
				} else {
					dir=dirs[i-1];
				}

				fqcommand=new char[
						charstring::getLength(dir)+1+
						cmdlen+1];

				charstring::copy(fqcommand,dir);
				charstring::append(fqcommand,"\\");
				charstring::append(fqcommand,command);

				delete[] dir;

				if (file::exists(fqcommand)) {
					// if we found the command in the
					// current directory, then don't
					// prepend the directory to it,
					// just use it as-is
					if (!i) {
						delete[] fqcommand;
						fqcommand=charstring::
							duplicate(command);
					}
					break;
				}

				delete[] fqcommand;
				fqcommand=NULL;
			}

			// clean up
			delete[] dirs;
		}
		if (!fqcommand) {
			return NULL;
		}

		// get the short form of the fully qualified command
		// (this will work on older versions of windows)
		size_t	shortcommandsize=charstring::getLength(fqcommand)+1;
		char	*shortcommand=new char[shortcommandsize];
		DWORD	ret=GetShortPathName(fqcommand,
						shortcommand,shortcommandsize);

		// the short name can be longer than the long name, in which
		// case ret is the size needed, including the null
		if (ret>=shortcommandsize) {
			delete[] shortcommand;
			shortcommandsize=ret+1;
			shortcommand=new char[shortcommandsize];
			ret=GetShortPathName(fqcommand,
						shortcommand,shortcommandsize);
		}

		// if it still failed, use the long name, which CreateProcess
		// accepts (shortcommand is at least as long as fqcommand)
		if (!ret || ret>=shortcommandsize) {
			charstring::copy(shortcommand,fqcommand);
		}
		delete[] fqcommand;

		return shortcommand;
	#else
		return NULL;
	#endif
}

bool process::detach() {

	// fork off a child process
	pid_t	result=fork();
	if (result==-1) {
		return false;
	}

	// let the parent process exit
	if (result) {
		// cygwin needs a sleep or both processes will exit
		#ifdef __CYGWIN__
			snooze::macrosnooze(1);
		#endif
		exitImmediately(0);
	}

	// create a new session with no controlling terminal
	createNewSession();

	// change directory to root to avoid keeping any directories in use
	directory::changeDirectory("/");

	// Set umask such that files are created 666 and directories 777.  This
	// way we can change them to whatever we like using chmod().  We want to
	// avoid inheriting a umask which wouldn't give us write permissions to
	// files we create.
	setFileCreationMask(0);

	return true;
}

void process::exit(int32_t status) {
	::exit(status);
}

void process::exitImmediately(int32_t status) {
	_exit(status);
}

bool process::registerExitHandler(void (*handler)(void)) {
	#ifdef RUDIMENTS_HAVE_ATEXIT
		return !atexit(handler);
	#else
		return false;
	#endif
}

bool process::sendSignal(pid_t processid, int32_t signum) {
	#ifdef RUDIMENTS_HAVE_KILL
		int32_t	result;
		error::clearError();
		do {
			result=kill(processid,signum);
		} while (result==-1 && error::getErrorNumber()==EINTR &&
							!getShutDownFlag());
		return !result;
	#elif defined(RUDIMENTS_HAVE_GENERATECONSOLECTRLEVENT)

		switch (signum) {
			case 0:
				{
					// check that the process is running
					HANDLE	targetprocess=
						OpenProcess(SYNCHRONIZE,
								FALSE,
								processid);
					if (!targetprocess) {
						error::setErrorNumber(
							(GetLastError()==
							ERROR_ACCESS_DENIED)?
							EPERM:ESRCH);
						return false;
					}
					bool	running=
						(WaitForSingleObject(
							targetprocess,0)==
							WAIT_TIMEOUT);
					CloseHandle(targetprocess);
					if (!running) {
						error::setErrorNumber(ESRCH);
					}
					return running;
				}
			case SIGINT:
				return sendCtrlEvent(processid,CTRL_C_EVENT);
			case SIGTERM:
				return sendCtrlEvent(processid,
							CTRL_BREAK_EVENT);
			case SIGKILL:
				break;
			case SIGABRT:
			case SIGFPE:
			case SIGILL:
			case SIGSEGV:
				// A send to this process raises the signal on
				// this thread, as on Unix, so no thread is
				// made and no wait can run out.
				if (processid==getProcessId()) {
					return raiseSignal(signum);
				}
				return sendCrashException(processid,
							crashException(signum));
			default:
				// other signals have no windows equivalent
				// and act like SIGTERM
				return sendCtrlEvent(processid,
							CTRL_BREAK_EVENT);
		}

		// open the target process
		HANDLE	targetprocess=OpenProcess(PROCESS_TERMINATE,
							FALSE,processid);
		if (!targetprocess) {
			return false;
		}

		// for SIGKILL we just need to call TerminateProcess
		bool	result=(TerminateProcess(targetprocess,1)!=0);
		CloseHandle(targetprocess);
		return result;
	#else
		RUDIMENTS_SET_ENOSYS
		return false;
	#endif
}

bool process::raiseSignal(int32_t signum) {
	#if defined(RUDIMENTS_HAVE_GENERATECONSOLECTRLEVENT)
		switch (signum) {
			case SIGINT:
			case SIGTERM:
				// SIGINT is Ctrl-C and SIGTERM is Ctrl-Break.
				return raiseCtrlEvent((signum==SIGINT)?
							CTRL_C_EVENT:
							CTRL_BREAK_EVENT);
			case SIGKILL:
				if (TerminateProcess(
						INVALID_HANDLE_VALUE,1)) {
					return true;
				}
				return false;
			case SIGABRT:
			case SIGFPE:
			case SIGILL:
			case SIGSEGV:
				{
				// The exception is continuable, so this call
				// returns when the handler returns.  While
				// signalmanager::ignoreSignals() or
				// waitForSignals() blocks the signal, it
				// returns at once, and the call that unblocks
				// the signal runs the handler.  In a
				// build with the Microsoft compiler, if the
				// signal's handler already runs on this
				// thread, then it returns at once, and the
				// handler runs again after it returns.  But if
				// no install of the crash filter got a
				// per-thread slot, then a raise inside any
				// crash handler ends the process.  The record's
				// own array has the argument type that
				// RaiseException takes in old and new headers
				// alike.
				EXCEPTION_RECORD	record;
				record.ExceptionInformation[0]=
							CRASHRAISEDMARKER;
				RaiseException(crashException(signum),0,1,
						record.ExceptionInformation);
				return true;
				}
		}
		return false;
	#elif defined(RUDIMENTS_HAVE_RAISE)
		int32_t	result;
		error::clearError();
		do {
			result=raise(signum);
		} while (result==-1 && error::getErrorNumber()==EINTR &&
							!getShutDownFlag());
		return !result;
	#else
		RUDIMENTS_SET_ENOSYS
		return false;
	#endif
}

void process::exitOnCrashOrShutDown() {
	exitOnShutDown();
	exitOnCrash();
}

void process::exitOnShutDown() {
	_shutdownhandler.setHandler(exitHandler);
	_shutdownhandler.handleSignal(SIGINT);
	_shutdownhandler.handleSignal(SIGTERM);
	#ifdef SIGQUIT
	_shutdownhandler.handleSignal(SIGQUIT);
	#endif
	#ifdef SIGHUP
	_shutdownhandler.handleSignal(SIGHUP);
	#endif
	#ifdef SIGXCPU
	_shutdownhandler.handleSignal(SIGXCPU);
	#endif
	#ifdef SIGXFSZ
	_shutdownhandler.handleSignal(SIGXFSZ);
	#endif
	#ifdef SIGPWR
	_shutdownhandler.handleSignal(SIGPWR);
	#endif
}

void process::exitOnCrash() {
	_crashhandler.setHandler(exitHandler);
	_crashhandler.handleSignal(SIGABRT);
	_crashhandler.handleSignal(SIGFPE);
	_crashhandler.handleSignal(SIGILL);
	_crashhandler.handleSignal(SIGSEGV);
	#ifdef SIGBUS
	_crashhandler.handleSignal(SIGBUS);
	#endif
	#ifdef SIGIOT
	_crashhandler.handleSignal(SIGIOT);
	#endif
	#ifdef SIGEMT
	_crashhandler.handleSignal(SIGEMT);
	#endif
	#ifdef SIGSYS
	_crashhandler.handleSignal(SIGSYS);
	#endif
}

void process::exitHandler(int32_t signum) {
	setShutDownFlagHandler(signum);
	process::exitImmediately(0);
}

void process::setShutDownFlagOnCrashOrShutDown() {
	setShutDownFlagOnShutDown();
	setShutDownFlagOnCrash();
}

void process::setShutDownFlagOnShutDown() {
	_shutdownhandler.setHandler(setShutDownFlagHandler);
	_shutdownhandler.handleSignal(SIGINT);
	_shutdownhandler.handleSignal(SIGTERM);
	#ifdef SIGQUIT
	_shutdownhandler.handleSignal(SIGQUIT);
	#endif
	#ifdef SIGHUP
	_shutdownhandler.handleSignal(SIGHUP);
	#endif
	#ifdef SIGXCPU
	_shutdownhandler.handleSignal(SIGXCPU);
	#endif
	#ifdef SIGXFSZ
	_shutdownhandler.handleSignal(SIGXFSZ);
	#endif
	#ifdef SIGPWR
	_shutdownhandler.handleSignal(SIGPWR);
	#endif
}

void process::setShutDownFlagOnCrash() {
	_crashhandler.setHandler(setShutDownFlagHandler);
	_crashhandler.handleSignal(SIGABRT);
	_crashhandler.handleSignal(SIGFPE);
	_crashhandler.handleSignal(SIGILL);
	_crashhandler.handleSignal(SIGSEGV);
	#ifdef SIGBUS
	_crashhandler.handleSignal(SIGBUS);
	#endif
	#ifdef SIGIOT
	_crashhandler.handleSignal(SIGIOT);
	#endif
	#ifdef SIGEMT
	_crashhandler.handleSignal(SIGEMT);
	#endif
	#ifdef SIGSYS
	_crashhandler.handleSignal(SIGSYS);
	#endif
}

void process::setShutDownFlagHandler(int32_t signum) {
	_shutdownflag=1;
	_shutdownsignal=
		(signalhandler::supportsSignalHandlerParameter())?signum:-1;
}

void process::setShutDownHandler(void (*shutdownhandler)(int32_t)) {
	_shutdownfunc=shutdownhandler;
	_shutdownhandler.setHandler(shutDown);
	_shutdownhandler.handleSignal(SIGINT);
	_shutdownhandler.handleSignal(SIGTERM);
	#ifdef SIGQUIT
	_shutdownhandler.handleSignal(SIGQUIT);
	#endif
	#ifdef SIGHUP
	_shutdownhandler.handleSignal(SIGHUP);
	#endif
	#ifdef SIGXCPU
	_shutdownhandler.handleSignal(SIGXCPU);
	#endif
	#ifdef SIGXFSZ
	_shutdownhandler.handleSignal(SIGXFSZ);
	#endif
	#ifdef SIGPWR
	_shutdownhandler.handleSignal(SIGPWR);
	#endif
}

void process::setCrashHandler(void (*crashhandler)(int32_t)) {
	_crashfunc=crashhandler;
	_crashhandler.setHandler(crash);
	_crashhandler.handleSignal(SIGABRT);
	_crashhandler.handleSignal(SIGFPE);
	_crashhandler.handleSignal(SIGILL);
	_crashhandler.handleSignal(SIGSEGV);
	#ifdef SIGBUS
	_crashhandler.handleSignal(SIGBUS);
	#endif
	#ifdef SIGIOT
	_crashhandler.handleSignal(SIGIOT);
	#endif
	#ifdef SIGEMT
	_crashhandler.handleSignal(SIGEMT);
	#endif
	#ifdef SIGSYS
	_crashhandler.handleSignal(SIGSYS);
	#endif
}

void process::setShutDownFlag(bool shutdownflag) {
	_shutdownflag=shutdownflag;
}

bool process::getShutDownFlag() {
	return _shutdownflag;
}

void process::setShutDownSignal(int32_t signum) {
	_shutdownsignal=signum;
}

int32_t process::getShutDownSignal() {
	return _shutdownsignal;
}

signalhandler *process::getCrashSignalHandler() {
	return &_crashhandler;
}

signalhandler *process::getShutDownSignalHandler() {
	return &_shutdownhandler;
}

void process::setWaitForChildren(bool wait) {
	#ifdef SIGCHLD
	if (wait) {
		_deadchildhandler.setHandler(waitForChildrenToExit);
		_deadchildhandler.addFlag(SA_NOCLDSTOP);
		_deadchildhandler.handleSignal(SIGCHLD);
	} else {
		_deadchildhandler.setHandler((void (*)(int32_t))SIG_DFL);
		_deadchildhandler.removeAllFlags();
		_deadchildhandler.handleSignal(SIGCHLD);
	}
	#endif
	#if defined(RUDIMENTS_HAVE_CREATE_PROCESS) && defined(_WIN32)
	_closespawnedhandles=wait;
	#endif
}

void process::shutDown(int32_t signum) {
	(*_shutdownfunc)(signum);
}

void process::crash(int32_t signum) {
	(*_crashfunc)(signum);
}

void process::waitForChildrenToExit(int32_t signum) {

	// Some systems generate a single SIGCHLD even if more than 1 child
	// has entered it's exit state, so we need to loop here and catch
	// all of them.

	// If getChildStateChange returns 0 then there were no more
	// processes in their exit state, the loop should exit.
	// If it returns > 0 then it successfully waited on a process and it
	// should loop back to wait on another one.
	// If it returns -1 then there was some error and the loop should exit.
	do {} while (getChildStateChange(-1,false,true,true,
						NULL,NULL,NULL,NULL)>0);

	// FIXME: What if a SIGCHLD gets generated after waitpid() has returned
	// but before the signal handler exits?   Will that SIGCHLD be lost?

	// Since we didn't use the SA_ONESHOT flag when we set up this signal
	// handler, we don't need to reinstall the signal handler here, it will
	// be done automatically.
}

bool process::wait(pid_t pid) {
	return wait(pid,NULL);
}

bool process::wait(pid_t pid, int32_t *exitstatus) {
#ifdef _WIN32
	HANDLE	h=NULL;
	#if defined(RUDIMENTS_HAVE_CREATE_PROCESS)
		// take the handle that spawn() kept, if any
		_spawnedhandlesmutex.lock();
		bool	spawned=_spawnedhandles.getValue(pid,&h);
		if (spawned) {
			_spawnedhandles.setValue(pid,NULL);
		}
		_spawnedhandlesmutex.unlock();

		// If an earlier wait released the handle, then the pid may
		// belong to an unrelated process now.
		if (spawned && !h) {
			return false;
		}
	#else
		bool	spawned=false;
	#endif
	if (!spawned) {
		h=OpenProcess(SYNCHRONIZE|PROCESS_QUERY_INFORMATION,FALSE,pid);
	}
	if (!h) {
		return false;
	}

	bool	retval=(WaitForSingleObject(h,INFINITE)==WAIT_OBJECT_0);

	if (retval && exitstatus) {
		DWORD	status;
		if (GetExitCodeProcess(h,&status)) {
			*exitstatus=status;
		} else {
			retval=false;
		}
	}

	CloseHandle(h);

	return retval;
#else
	childstatechange	state=EXIT_CHILDSTATECHANGE;
	int32_t			status=0;
	int32_t			signum=0;
	bool	retval=(getChildStateChange(pid,true,true,true,
					&state,&status,&signum,NULL)==pid);

	// set exit status, 128+signal if a signal ended the child
	if (retval && exitstatus) {
		*exitstatus=(state==TERMINATED_CHILDSTATECHANGE)?
							128+signum:status;
	}
	return retval;
#endif
}

pid_t process::getChildStateChange(pid_t pid,
					bool wait,
					bool ignorestop,
					bool ignorecontinue,
					childstatechange *newstate,
					int32_t	*exitstatus,
					int32_t *signum,
					bool *coredump) {
#ifdef _WIN32
	RUDIMENTS_SET_ENOSYS
	return -1;
#else

	// build options
	int32_t	options=0;
	if (!wait) {
		options|=WNOHANG;
	}
	if (!ignorestop) {
		options|=WUNTRACED;
	}
	if (!ignorecontinue) {
		#ifdef WCONTINUED
		options|=WCONTINUED;
		#endif
	}

	// init status
	int32_t	status=0;

	// wait
	int32_t	childpid=-1;
	error::clearError();
	do {
		// Minix 3.1.8 needs the int * cast
		childpid=waitpid(pid,(int *)&status,options);
	} while (childpid==-1 && error::getErrorNumber()==EINTR &&
						!getShutDownFlag());

	// set return values
	if (childpid>0 && newstate) {
		if (WIFEXITED(status)) {
			*newstate=EXIT_CHILDSTATECHANGE;
			if (exitstatus) {
				*exitstatus=WEXITSTATUS(status);
			}
		} else if (WIFSIGNALED(status)) {
			*newstate=TERMINATED_CHILDSTATECHANGE;
			if (signum) {
				*signum=WTERMSIG(status);
			}
			#ifdef WCOREDUMP
			if (coredump) {
				*coredump=WCOREDUMP(status);
			}
			#endif
		} else if (WIFSTOPPED(status)) {
			*newstate=STOPPED_CHILDSTATECHANGE;
			if (signum) {
				*signum=WSTOPSIG(status);
			}
		#ifdef WIFCONTINUED
		} else if (WIFCONTINUED(status)) {
			*newstate=CONTINUED_CHILDSTATECHANGE;
		#endif
		}
	}

	return childpid;
#endif
}

bool process::supportsGetChildStateChange() {
	#ifdef _WIN32
		return false;
	#else
		return true;
	#endif
}

void process::setRetryFailedFork(bool retry) {
	_retry=retry;
}

bool process::getRetryFailedFork() {
	return _retry;
}

void process::writeBacktrace(output *out, uint32_t maxframes) {
	#if defined(RUDIMENTS_HAVE_BACKTRACE)
		byte_t	**btarray=new byte_t *[maxframes];
		size_t	btsize=backtrace((void **)btarray,(int)maxframes);
		char	**btstrings=backtrace_symbols((void **)btarray,btsize);
		for (size_t i=0; i<btsize; i++) {
			out->write(btstrings[i]);
			out->write('\n');
		}
		delete[] btstrings;
		delete[] btarray;
	#elif defined(RUDIMENTS_HAVE_CAPTURESTACKBACKTRACE) && \
						_WIN32_WINVER >= 0x0600
		// CaptureStackBackTrace not supported prior to Vista
		HANDLE	process=GetCurrentProcess();
		if (!SymInitialize(process,NULL,TRUE)) {
			return;
		}
		void	**btarray=(void **)malloc(maxframes*sizeof(void *));
		WORD btsize=CaptureStackBackTrace(0,128,btarray,NULL);
		SYMBOL_INFO	*symbolinfo=(SYMBOL_INFO *)
					malloc(sizeof(SYMBOL_INFO)+
						(1024*sizeof(TCHAR)));
		symbolinfo->MaxNameLen=1023;
		symbolinfo->SizeOfStruct=sizeof(SYMBOL_INFO);
		IMAGEHLP_LINE64	*line=(IMAGEHLP_LINE64 *)
					malloc(sizeof(IMAGEHLP_LINE64));
		line->SizeOfStruct=sizeof(IMAGEHLP_LINE64);
		DWORD	displacement;
		for (WORD i=0; i<btsize; i++) {
			if (SymFromAddr(process,(DWORD64)btarray[i],
							NULL,symbolinfo)) {
				output->write("\?\?\?(");
				output->write(symbolinfo->Name);
				output->write(")[0x");
				output->write(symbolinfo->Address);
				output->write("]\n");
			}
		}
		free(line);
		free(symbolinfo);
		free(btarray);
	#endif
}

void process::writeBacktrace(output *out) {
	writeBacktrace(out,128);
}

void process::writeBacktrace(const char *filename) {
	writeBacktrace(filename,permissions::parsePermString("rw-------"),128);
}

void process::writeBacktrace(const char *filename,
				mode_t perms,
				uint32_t maxframes) {
	file	f;
	if (f.open(filename,O_WRONLY|O_APPEND|O_CREAT,perms)) {
		writeBacktrace(&f,maxframes);
	}
}
