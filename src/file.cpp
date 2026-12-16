// Copyright (c) David Muse
// See the COPYING file for more information


#include <rudiments/file.h>
#include <rudiments/userentry.h>
#include <rudiments/groupentry.h>
#include <rudiments/charstring.h>
#include <rudiments/bytestring.h>
#include <rudiments/process.h>
#include <rudiments/error.h>
#include <rudiments/stringbuffer.h>
#include <rudiments/permissions.h>
#include <rudiments/directory.h>
#include <rudiments/stdio.h>
#ifndef RUDIMENTS_HAVE_ST_BLKSIZE
	#include <rudiments/filesystem.h>
#endif

#ifdef RUDIMENTS_HAVE_WINDOWS_H
	#include <windows.h>
#endif

// for struct stat
#ifdef RUDIMENTS_HAVE_SYS_STAT_H
	#include <sys/stat.h>
#endif

#if !defined(RUDIMENTS_HAVE_UTIMES_CONST_CHAR) && \
		!defined(RUDIMENTS_HAVE_UTIMES_CHAR)
	#include <rudiments/datetime.h>
#endif
#ifndef RUDIMENTS_HAVE_MKSTEMP
	#include <rudiments/datetime.h>
	#include <rudiments/prng.h>
	#include <rudiments/permissions.h>
#endif

#if !defined(RUDIMENTS_HAVE_GLOB) && !defined(RUDIMENTS_HAVE_FINDFIRSTFILE)
	#include <rudiments/sys.h>
#endif

#include <stdio.h>
#ifdef RUDIMENTS_HAVE_STDLIB_H
	#include <stdlib.h>
#endif
#ifdef RUDIMENTS_HAVE_UNISTD_H
	#include <unistd.h>
#endif
#ifdef RUDIMENTS_HAVE_SYS_TIME_H
	#include <sys/time.h>
#endif
#ifdef RUDIMENTS_HAVE_UTIME_H
	#include <utime.h>
#endif
#ifdef RUDIMENTS_HAVE_IO_H
	#undef _POSIX_
	#include <io.h>
#endif
#ifdef RUDIMENTS_HAVE_ACLAPI_H
	#include <aclapi.h>
#endif
#ifdef RUDIMENTS_HAVE_ACCCTRL_H
	#include <accctrl.h>
#endif
#ifdef RUDIMENTS_HAVE_GLOB_H
	#include <glob.h>
#endif
#ifdef RUDIMENTS_HAVE_LIMITS_H
	#include <limits.h>
#endif

// if SSIZE_MAX is undefined, choose the largest value a size_t can hold
// that is also positive when stored in an ssize_t
#ifndef SSIZE_MAX
	#define SSIZE_MAX ((size_t)-1>>1)
#endif

// the largest buffer getContents allocates, the largest value read() returns
#define CONTENTS_LIMIT ((uint64_t)SSIZE_MAX)

// windows doesn't define these, but we need them
// internally to this file
#ifndef F_GETLK	
	#define F_GETLK		0
#endif
#ifndef F_SETLK	
	#define F_SETLK		1
#endif
#ifndef F_SETLKW	
	#define F_SETLKW	2
#endif
#ifndef _PC_LINK_MAX
	#define _PC_LINK_MAX		0
#endif
#ifndef _PC_CHOWN_RESTRICTED
	#define _PC_CHOWN_RESTRICTED	1
#endif
#ifndef F_OK
	#define F_OK	0
#endif
#ifndef W_OK
	#define W_OK	2
#endif
#ifndef R_OK
	#define R_OK	4
#endif
#ifndef X_OK
	// no such thing on windows, so we'll
	// just set this to be the same as F_OK
	#define X_OK	0
#endif

#ifdef RUDIMENTS_HAVE_UNDEFINED_FSYNC
extern "C" int fsync(int);
#endif

// without a prototype, the large file macro cannot redirect ftruncate(), so
// it takes the platform's native offset, which is long
#ifdef RUDIMENTS_HAVE_UNDEFINED_FTRUNCATE
typedef long ftruncatesize_t;
extern "C" int ftruncate(int,ftruncatesize_t);
#else
typedef off_t ftruncatesize_t;
#endif

// A system call that takes an off_t or a long cuts an off64_t to fit it, which
// moves a position or a size, unless the value is refused here.
template <class type>
static bool offsetFits(off64_t value) {
	if ((off64_t)(type)value==value) {
		return true;
	}
	#ifdef EOVERFLOW
		error::setErrorNumber(EOVERFLOW);
	#else
		error::setErrorNumber(EINVAL);
	#endif
	return false;
}

// stat with a 64-bit size, where the platform has one
#if defined(RUDIMENTS_HAVE__STATI64) && defined(RUDIMENTS_HAVE__FSTATI64)
	typedef struct _stati64	filestat;
	#define RUDIMENTS_FILE_STAT	_stati64
	#define RUDIMENTS_FILE_FSTAT	_fstati64
#else
	typedef struct stat	filestat;
	#define RUDIMENTS_FILE_STAT	stat
	#define RUDIMENTS_FILE_FSTAT	fstat
#endif

#ifdef RUDIMENTS_HAVE_LOCKFILEEX
// A length of 0 means to the end of the file, however large the file is.
// The range may not wrap past 2^64-1, so take the length from start.
static LONGLONG lockLength(LONGLONG start, off64_t len) {
	if (len) {
		return len;
	}
	return (LONGLONG)(~(ULONGLONG)0-(ULONGLONG)start);
}

// a lock that the file object holds, from start up to but not including end
struct fileownlock {
	ULONGLONG	start;
	ULONGLONG	end;
	bool		exclusive;
};

// The locks that the file object holds on "handle".  They never overlap.
// Windows stacks a lock on a range that the same handle already locks, and
// takes one unlock for each lock, so lock() releases the overlapped parts
// before it takes the new lock.
struct fileownlocks {
	HANDLE		handle;
	fileownlock	*locks;
	uint32_t	count;
	uint32_t	size;
};

static void ownLocksInit(fileownlocks *ol) {
	ol->handle=NULL;
	ol->locks=NULL;
	ol->count=0;
	ol->size=0;
}

// forget the locks if they were taken on another handle
static void ownLocksCheckHandle(fileownlocks *ol, HANDLE handle) {
	if (ol->handle!=handle) {
		ol->handle=handle;
		ol->count=0;
	}
}

static void ownLocksAdd(fileownlocks *ol,
			ULONGLONG start,
			ULONGLONG end,
			bool exclusive) {
	if (ol->count==ol->size) {
		uint32_t	newsize=(ol->size)?ol->size*2:4;
		fileownlock	*newlocks=new fileownlock[newsize];
		for (uint32_t i=0; i<ol->count; i++) {
			newlocks[i]=ol->locks[i];
		}
		delete[] ol->locks;
		ol->locks=newlocks;
		ol->size=newsize;
	}
	ol->locks[ol->count].start=start;
	ol->locks[ol->count].end=end;
	ol->locks[ol->count].exclusive=exclusive;
	ol->count++;
}

static void ownLocksRemove(fileownlocks *ol, uint32_t index) {
	ol->count--;
	ol->locks[index]=ol->locks[ol->count];
}

static bool lockPart(HANDLE handle,
			ULONGLONG start,
			ULONGLONG end,
			bool exclusive,
			bool wait) {
	OVERLAPPED	ov;
	bytestring::zero((void *)&ov,sizeof(ov));
	ov.Offset=(DWORD)start;
	ov.OffsetHigh=(DWORD)(start>>32);
	ULONGLONG	len=end-start;
	DWORD		flags=((exclusive)?LOCKFILE_EXCLUSIVE_LOCK:0)|
				((wait)?0:LOCKFILE_FAIL_IMMEDIATELY);
	return LockFileEx(handle,flags,0,
				(DWORD)len,(DWORD)(len>>32),&ov)!=FALSE;
}

static bool unlockPart(HANDLE handle, ULONGLONG start, ULONGLONG end) {
	ULONGLONG	len=end-start;
	return UnlockFile(handle,(DWORD)start,(DWORD)(start>>32),
				(DWORD)len,(DWORD)(len>>32))!=FALSE;
}

// Releases the parts of the object's own locks that overlap start to end and
// sets the parts outside of it again, without a wait.  Adds the released
// parts to "released", if it is not NULL.  A part that cannot be set again is
// lost.  On a failure, the list still holds what is really locked, and the
// error of the first failure is kept.
static bool releaseOwnLocks(fileownlocks *ol,
				ULONGLONG start,
				ULONGLONG end,
				fileownlocks *released) {
	DWORD		err=0;
	uint32_t	i=0;
	while (i<ol->count) {

		fileownlock	l=ol->locks[i];
		if (l.end<=start || l.start>=end) {
			i++;
			continue;
		}

		// release the lock, or forget it if it is not held
		if (!unlockPart(ol->handle,l.start,l.end)) {
			if (GetLastError()!=ERROR_NOT_LOCKED) {
				if (!err) {
					err=GetLastError();
				}
				i++;
				continue;
			}
			ownLocksRemove(ol,i);
			continue;
		}
		ownLocksRemove(ol,i);
		if (released) {
			ownLocksAdd(released,(l.start>start)?l.start:start,
						(l.end<end)?l.end:end,
						l.exclusive);
		}

		// set the parts outside the range again
		if (l.start<start) {
			if (lockPart(ol->handle,l.start,start,
						l.exclusive,false)) {
				ownLocksAdd(ol,l.start,start,l.exclusive);
			} else if (!err) {
				err=GetLastError();
			}
		}
		if (l.end>end) {
			if (lockPart(ol->handle,end,l.end,
						l.exclusive,false)) {
				ownLocksAdd(ol,end,l.end,l.exclusive);
			} else if (!err) {
				err=GetLastError();
			}
		}
	}
	if (err) {
		SetLastError(err);
		return false;
	}
	return true;
}

// Finds the next part of "pos" to "end" that no own lock covers.  Moves "pos"
// to its start and sets "partend" to its end.  Returns false if there is none.
static bool uncoveredPart(fileownlocks *ol,
				ULONGLONG *pos,
				ULONGLONG end,
				ULONGLONG *partend) {

	// skip the own locks at pos
	bool	moved=true;
	while (moved) {
		moved=false;
		for (uint32_t i=0; i<ol->count; i++) {
			if (ol->locks[i].start<=*pos &&
					ol->locks[i].end>*pos) {
				*pos=ol->locks[i].end;
				moved=true;
			}
		}
	}
	if (*pos>=end) {
		return false;
	}

	// end the part at the next own lock
	*partend=end;
	for (uint32_t i=0; i<ol->count; i++) {
		if (ol->locks[i].start>*pos && ol->locks[i].start<*partend) {
			*partend=ol->locks[i].start;
		}
	}
	return true;
}
#endif

// get the allocation size, where the sdk has the call
#if defined(RUDIMENTS_HAVE_WINDOWS_H) && \
	defined(_MSC_VER) && _MSC_VER>=1500 && \
	defined(_WIN32_WINNT) && _WIN32_WINNT>=0x0600
	#define RUDIMENTS_FILE_ALLOCATION_SIZE
#endif

class fileprivate {
	friend class file;
	private:
		filestat	_st;
		#if defined(RUDIMENTS_HAVE_GETFILETYPE)
			DWORD		_filetype;
		#endif
		#if defined(RUDIMENTS_HAVE_GETFILEINFORMATIONBYHANDLE)
			uint64_t	_inode;
		#endif
		#ifndef RUDIMENTS_HAVE_ST_BLKSIZE
			char		*_name;
			blksize_t	_blocksize;
		#endif
		#if defined(RUDIMENTS_FILE_ALLOCATION_SIZE)
			int64_t		_allocationsize;
		#endif
		#ifdef RUDIMENTS_HAVE_LOCKFILEEX
			fileownlocks	_ownlocks;
		#endif
		bool	_getcurrentpropertiesonopen;
};

file::file() : filedescriptor() {
	pvt=new fileprivate;
	bytestring::zero(&pvt->_st,sizeof(pvt->_st));
	#if defined(RUDIMENTS_HAVE_GETFILETYPE)
		pvt->_filetype=0;
	#endif
	#if defined(RUDIMENTS_HAVE_GETFILEINFORMATIONBYHANDLE)
		pvt->_inode=0;
	#endif
	#ifndef RUDIMENTS_HAVE_ST_BLKSIZE
		pvt->_name=NULL;
		pvt->_blocksize=0;
	#endif
	#if defined(RUDIMENTS_FILE_ALLOCATION_SIZE)
		pvt->_allocationsize=-1;
	#endif
	#ifdef RUDIMENTS_HAVE_LOCKFILEEX
		ownLocksInit(&pvt->_ownlocks);
	#endif
	pvt->_getcurrentpropertiesonopen=true;
	setIsStream(false);
	type("file");
}

file::~file() {

	// set NOTE in ~threadmutex()

	if (!pvt) {
		return;
	}

	#ifndef RUDIMENTS_HAVE_ST_BLKSIZE
		if (pvt->_name) {
			char	*tmpname=pvt->_name;
			pvt->_name=NULL;
			delete[] tmpname;
		}
	#endif

	#ifdef RUDIMENTS_HAVE_LOCKFILEEX
		delete[] pvt->_ownlocks.locks;
	#endif

	fileprivate	*tmppvt=pvt;
	pvt=NULL;
	delete tmppvt;
}

bool file::close() {
	bool	result=filedescriptor::close();
	#ifdef RUDIMENTS_HAVE_LOCKFILEEX
		// the closed handle's locks are gone
		if (getFileDescriptor()==-1) {
			pvt->_ownlocks.handle=NULL;
			pvt->_ownlocks.count=0;
		}
	#endif
	return result;
}

bool file::create(const char *name, mode_t perms) {
	return open(name,O_CREAT|O_TRUNC|O_RDWR|O_BINARY,perms);
}

bool file::createFile(const char *name, mode_t perms) {
	file	fl;
	return fl.create(name,perms);
}

bool file::lowLevelOpen(const char *name, int32_t flags,
				mode_t perms, bool useperms) {

	#ifdef RUDIMENTS_HAVE_LOCKFILEEX
		// the old handle's locks are gone
		pvt->_ownlocks.handle=NULL;
		pvt->_ownlocks.count=0;
	#endif

	// don't allow create without perms
	if (flags&O_CREAT && (!perms || !useperms)) {
		error::setErrorNumber(EINVAL);
		return false;
	}

	#ifndef RUDIMENTS_HAVE_ST_BLKSIZE
		delete[] pvt->_name;
		pvt->_name=charstring::duplicate(name);
	#endif

	#ifdef RUDIMENTS_HAVE_CREATEFILE

		// On Windows, when creating a file, in order to set permissions
		// other than just owner read/write, the CreateFile method must
		// be used rather than just plain _open.
		// Also, on Windows, if you want to be able to set file
		// ownership and permissions, you have to use CreateFile just to
		// open the file so that the access mode can include WRITE_DAC
		// and WRITE_OWNER, which are not set when using _open.

		PSECURITY_DESCRIPTOR	psd=NULL;
		void			*dacl=NULL;
		PSECURITY_ATTRIBUTES	psatt=NULL;

		if (flags&O_CREAT) {

			// create security descriptor
			psd=(PSECURITY_DESCRIPTOR)LocalAlloc(LPTR,
					SECURITY_DESCRIPTOR_MIN_LENGTH);
			if (!InitializeSecurityDescriptor(psd,
					SECURITY_DESCRIPTOR_REVISION)) {
				fd(-1);
				LocalFree(psd);
				return false;
			}
			dacl=permissions::permOctalToDacl(perms,true);
			if (!SetSecurityDescriptorDacl(psd,TRUE,
						(PACL)dacl,FALSE)
				#if _WIN32_WINNT>=0x0500
				|| !SetSecurityDescriptorControl(psd,
						SE_DACL_PROTECTED,
						SE_DACL_PROTECTED)
				#endif
				) {
				fd(-1);
				LocalFree(dacl);
				LocalFree(psd);
				return false;
			}

			// create security attributes
			SECURITY_ATTRIBUTES	satt;
			satt.nLength=sizeof(SECURITY_ATTRIBUTES);
			satt.lpSecurityDescriptor=psd;
			satt.bInheritHandle=TRUE;
			psatt=&satt;
		}

		// Determine the access and share modes.
		// O_RDONLY, O_WRONLY and O_RDWR are usually 0, 1 and 2.
		// We can use & to test for O_WRONLY and O_RDWR but we can't
		// effectively test for O_RDONLY at all, except by testing for
		// the lack of the other two.  It's easier to default to
		// read-only and just update the access/share modes if we
		// detect O_WRONLY/O_RDWR.
		DWORD	accessmode=GENERIC_READ|READ_CONTROL;
		if (flags&O_WRONLY) {
			accessmode=GENERIC_WRITE|DELETE|WRITE_DAC|WRITE_OWNER;
		}
		if (flags&O_RDWR) {
			accessmode=GENERIC_WRITE|DELETE|WRITE_DAC|WRITE_OWNER|
						GENERIC_READ|READ_CONTROL;
		}

		// determine the creation disposition
		DWORD	cdisp=0;
		if (flags&O_CREAT) {
			if (flags&O_EXCL) {
				cdisp=CREATE_NEW;
			} else {
				// O_CREAT without O_EXCL should create the
				// file if it doesn't exist but otherwise just
				// open it normally.
				// CREATE_ALWAYS creates the file if it doesn't
				// exist, but otherwise "replaces" it - ie. it
				// opens and truncates it.
				// We need to open the file normally if it
				// exists (OPEN_EXISTING) and otherwise create
				// it (CREATE_ALWAYS).
				// Unfortunately we can't do all of that
				// atomically.
				cdisp=(exists(name))?
					OPEN_EXISTING:CREATE_ALWAYS;
			}
		} else {
			cdisp=OPEN_EXISTING;
		}

		// determine the attrs
		// FILE_FLAG_BACKUP_SEMANTICS must be used when opening a
		// directory, for some reason
		DWORD	attrs=FILE_ATTRIBUTE_NORMAL;
		DWORD	fileattr=GetFileAttributes(name);
		if (fileattr&FILE_ATTRIBUTE_DIRECTORY) {
			attrs=FILE_FLAG_BACKUP_SEMANTICS;
		}

		// create/open the file
		HANDLE	fh=CreateFile(name,accessmode,
					FILE_SHARE_DELETE|
					FILE_SHARE_READ|
					FILE_SHARE_WRITE,
					#if _WIN32_WINNT>=0x0500
					psatt,
					#else
					NULL,
					#endif
					cdisp,attrs,NULL);
		LocalFree(psd);
		LocalFree(dacl);

		if (fh==INVALID_HANDLE_VALUE) {
			fd(-1);

			// handle file/directory not found
			// FIXME: really there ought to be a generic
			// Windows-Posix error mapping function call here
			int32_t	err=error::getNativeErrorNumber();
			if (err==2 || err==3) {
				error::setErrorNumber(ENOENT);
			}

			return false;
		}

		// get the file descriptor from the handle
		fd(_open_osfhandle((long)fh,flags&~(O_CREAT|O_TRUNC)));

		// truncate if necessary
		if (flags&O_TRUNC) {
			truncate();
		}
	#else

		int32_t	result;
		error::clearError();
		do {
			if (useperms) {
				#if defined(RUDIMENTS_HAVE__OPEN)
					result=_open(name,flags,perms);
				#elif defined(RUDIMENTS_HAVE_OPEN)
					result=::open(name,flags,perms);
				#else
					#error no open or anything like it
				#endif
			} else {
				#if defined(RUDIMENTS_HAVE__OPEN)
					result=_open(name,flags);
				#elif defined(RUDIMENTS_HAVE_OPEN)
					result=::open(name,flags);
				#else
					#error no open or anything like it
				#endif
			}
		} while (result==-1 && error::getErrorNumber()==EINTR &&
						!process::getShutDownFlag());
		fd(result);
	#endif

	return (fd()!=-1);
}

bool file::open(const char *name, int32_t flags) {
	if (!close()) {
		return false;
	}
	return (lowLevelOpen(name,flags,0,false) &&
		((pvt->_getcurrentpropertiesonopen)?
				getCurrentProperties():true));
}

bool file::open(const char *name, int32_t flags, mode_t perms) {
	if (!close()) {
		return false;
	}
	return (lowLevelOpen(name,flags,perms,true) &&
		((pvt->_getcurrentpropertiesonopen)?
				getCurrentProperties():true));
}

char *file::getContents() {
	byte_t	*buffer;
	size_t	buffersize;
	getContents(&buffer,&buffersize,true);
	return (char *)buffer;
}

char *file::getContents(const char *name) {
	file	fl;
	fl.open(name,O_RDONLY|O_BINARY);
	char	*contents=fl.getContents();
	fl.close();
	return contents;
}

ssize_t file::getContents(byte_t *buffer, size_t buffersize) {
	return read(buffer,buffersize);
}

ssize_t file::getContents(const char *name, byte_t *buffer,
						size_t buffersize) {
	file	fl;
	fl.open(name,O_RDONLY|O_BINARY);
	ssize_t	bytes=fl.getContents(buffer,buffersize);
	fl.close();
	return bytes;
}

ssize_t file::getContents(byte_t **buffer, size_t *buffersize) {
	return getContents(buffer,buffersize,false);
}

ssize_t file::getContents(byte_t **buffer, size_t *buffersize,
							bool terminate) {
	byte_t	*intbuffer=NULL;
	size_t	intbuffersize=0;
	bool	failed=false;
	if (fd()!=-1) {
		getCurrentProperties();
		off64_t	curpos=getPosition();
		setPositionRelativeToBeginning(0);
		if (pvt->_st.st_size) {
			// refuse a size that cannot be addressed
			uint64_t	extra=(terminate)?1:0;
			uint64_t	filesize=(uint64_t)pvt->_st.st_size;
			if (filesize>CONTENTS_LIMIT-extra) {
				failed=true;
			} else {
				intbuffersize=filesize;
				intbuffer=new byte_t[intbuffersize+extra];
				error::clearError();
				ssize_t	bytes=read(intbuffer,intbuffersize);
				if (bytes<0 ||
					((size_t)bytes<intbuffersize &&
					error::getErrorNumber() &&
					error::getErrorNumber()!=EAGAIN)) {
					delete[] intbuffer;
					intbuffer=NULL;
					intbuffersize=0;
					failed=true;
				} else {
					// st_size may be more than the data
					intbuffersize=bytes;
					if (terminate) {
						intbuffer[intbuffersize]='\0';
					}
				}
			}
		} else {
			bytebuffer	cts;
			// FIXME: this is fine for url's but for actual files
			// that we don't know the size of, we ought to use a
			// more intelligent size.
			byte_t	buf[16*1024];
			for (;;) {
				error::clearError();
				ssize_t	s=read(buf,sizeof(buf));
				if (s<0 ||
					(s<(ssize_t)sizeof(buf) &&
					error::getErrorNumber() &&
					error::getErrorNumber()!=EAGAIN)) {
					// cts frees what it accumulated
					failed=true;
					break;
				}
				cts.append(buf,s);
				if (s<(ssize_t)sizeof(buf)) {
					intbuffersize=cts.getSize();
					if (terminate) {
						cts.append('\0');
					}
					intbuffer=cts.detachBuffer();
					break;
				}
			}
		}
		setPositionRelativeToBeginning(curpos);
	} else {
		failed=true;
	}
	if (buffer) {
		*buffer=intbuffer;
	}
	if (buffersize) {
		*buffersize=intbuffersize;
	}
	return (failed)?(ssize_t)-1:(ssize_t)intbuffersize;
}

ssize_t file::getContents(const char *name, byte_t **buffer,
						size_t *buffersize) {
	file	fl;
	fl.open(name,O_RDONLY|O_BINARY);
	ssize_t	bytes=fl.getContents(buffer,buffersize);
	fl.close();
	return bytes;
}

bool file::tryLockFile(int16_t type) {
	return tryLockRegion(type,0,0);
}

bool file::lockFile(int16_t type) {
	return lockRegion(type,0,0);
}

bool file::checkLockFile(int16_t type,
			int16_t *conftype, int16_t *confwhence,
			off64_t *confstart, off64_t *conflen) {
	return checkLockRegion(type,0,0,conftype,confwhence,confstart,conflen);
}

bool file::unlockFile() {
	return unlockRegion(0,0);
}

bool file::tryLockRegion(int16_t type, off64_t start, off64_t len) {
	return lock(F_SETLK,type,SEEK_SET,start,len);
}

bool file::lockRegion(int16_t type, off64_t start, off64_t len) {
	return lock(F_SETLKW,type,SEEK_SET,start,len);
}

bool file::checkLockRegion(int16_t type, off64_t start, off64_t len,
				int16_t *conftype, int16_t *confwhence,
				off64_t *confstart, off64_t *conflen) {
	return checkLock(type,SEEK_SET,start,len,
				conftype,confwhence,confstart,conflen);
}

bool file::unlockRegion(off64_t start, off64_t len) {
	return unlock(SEEK_SET,start,len);
}

bool file::tryLockFromCurrent(int16_t type, off64_t len) {
	return tryLockFromCurrent(type,0,len);
}

bool file::tryLockFromCurrent(int16_t type, off64_t start, off64_t len) {
	return lock(F_SETLK,type,SEEK_CUR,start,len);
}

bool file::lockFromCurrent(int16_t type, off64_t len) {
	return lockFromCurrent(type,0,len);
}

bool file::lockFromCurrent(int16_t type, off64_t start, off64_t len) {
	return lock(F_SETLKW,type,SEEK_CUR,start,len);
}

bool file::checkLockFromCurrent(int16_t type, off64_t len,
				int16_t *conftype, int16_t *confwhence,
				off64_t *confstart, off64_t *conflen) {
	return checkLockFromCurrent(type,0,len,
				conftype,confwhence,confstart,conflen);
}

bool file::checkLockFromCurrent(int16_t type, off64_t start, off64_t len,
				int16_t *conftype, int16_t *confwhence,
				off64_t *confstart, off64_t *conflen) {
	return checkLock(type,SEEK_CUR,start,len,
				conftype,confwhence,confstart,conflen);
}

bool file::unlockFromCurrent(off64_t len) {
	return unlockFromCurrent(0,len);
}

bool file::unlockFromCurrent(off64_t start, off64_t len) {
	return unlock(SEEK_CUR,start,len);
}

bool file::tryLockFromEnd(int16_t type, off64_t len) {
	return tryLockFromEnd(type,0,len);
}

bool file::tryLockFromEnd(int16_t type, off64_t start, off64_t len) {
	return lock(F_SETLK,type,SEEK_END,start,len);
}

bool file::lockFromEnd(int16_t type, off64_t len) {
	return lockFromEnd(type,0,len);
}

bool file::lockFromEnd(int16_t type, off64_t start, off64_t len) {
	return lock(F_SETLKW,type,SEEK_END,start,len);
}

bool file::checkLockFromEnd(int16_t type, off64_t len,
				int16_t *conftype, int16_t *confwhence,
				off64_t *confstart, off64_t *conflen) {
	return checkLockFromEnd(type,0,len,
				conftype,confwhence,confstart,conflen);
}

bool file::checkLockFromEnd(int16_t type, off64_t start, off64_t len,
				int16_t *conftype, int16_t *confwhence,
				off64_t *confstart, off64_t *conflen) {
	return checkLock(type,SEEK_END,start,len,
				conftype,confwhence,confstart,conflen);
}

bool file::unlockFromEnd(off64_t len) {
	return unlockFromEnd(0,len);
}

bool file::unlockFromEnd(off64_t start, off64_t len) {
	return unlock(SEEK_END,start,len);
}

bool file::tryLockRemainder(int16_t type, off64_t start) {
	return lock(F_SETLK,type,SEEK_SET,start,0);
}

bool file::lockRemainder(int16_t type, off64_t start) {
	return lock(F_SETLKW,type,SEEK_SET,start,0);
}

bool file::checkLockRemainder(int16_t type, off64_t start,
				int16_t *conftype, int16_t *confwhence,
				off64_t *confstart, off64_t *conflen) {
	return checkLock(type,SEEK_SET,start,0,
				conftype,confwhence,confstart,conflen);
}

bool file::unlockRemainder(off64_t start) {
	return unlock(SEEK_SET,start,0);
}

bool file::tryLockRemainderFromCurrent(int16_t type) {
	return tryLockRemainderFromCurrent(type,0);
}

bool file::tryLockRemainderFromCurrent(int16_t type, off64_t start) {
	return lock(F_SETLK,type,SEEK_CUR,start,0);
}

bool file::lockRemainderFromCurrent(int16_t type) {
	return lockRemainderFromCurrent(type,0);
}

bool file::lockRemainderFromCurrent(int16_t type, off64_t start) {
	return lock(F_SETLKW,type,SEEK_CUR,start,0);
}

bool file::checkLockRemainderFromCurrent(int16_t type,
				int16_t *conftype, int16_t *confwhence,
				off64_t *confstart, off64_t *conflen) {
	return checkLockRemainderFromCurrent(type,0,
				conftype,confwhence,confstart,conflen);
}

bool file::checkLockRemainderFromCurrent(int16_t type, off64_t start,
				int16_t *conftype, int16_t *confwhence,
				off64_t *confstart, off64_t *conflen) {
	return checkLock(type,SEEK_CUR,start,0,
				conftype,confwhence,confstart,conflen);
}

bool file::unlockRemainderFromCurrent() {
	return unlockRemainderFromCurrent(0);
}

bool file::unlockRemainderFromCurrent(off64_t start) {
	return unlock(SEEK_CUR,start,0);
}

bool file::tryLockRemainderFromEnd(int16_t type) {
	return tryLockRemainderFromEnd(type,0);
}

bool file::tryLockRemainderFromEnd(int16_t type, off64_t start) {
	return lock(F_SETLK,type,SEEK_END,start,0);
}

bool file::lockRemainderFromEnd(int16_t type) {
	return lockRemainderFromEnd(type,0);
}

bool file::lockRemainderFromEnd(int16_t type, off64_t start) {
	return lock(F_SETLKW,type,SEEK_END,start,0);
}

bool file::checkLockRemainderFromEnd(int16_t type,
				int16_t *conftype, int16_t *confwhence,
				off64_t *confstart, off64_t *conflen) {
	return checkLockRemainderFromEnd(type,0,
				conftype,confwhence,confstart,conflen);
}

bool file::checkLockRemainderFromEnd(int16_t type, off64_t start,
				int16_t *conftype, int16_t *confwhence,
				off64_t *confstart, off64_t *conflen) {
	return checkLock(type,SEEK_END,start,0,
				conftype,confwhence,confstart,conflen);
}

bool file::adviseSequentialAccess(off64_t start, off64_t len) {
	#if defined(RUDIMENTS_HAVE_POSIX_FADVISE) && \
			defined(POSIX_FADV_SEQUENTIAL)
		return posixFadvise(start,len,POSIX_FADV_SEQUENTIAL);
	#else
		return true;
	#endif
}

bool file::adviseRandomAccess(off64_t start, off64_t len) {
	#if defined(RUDIMENTS_HAVE_POSIX_FADVISE) && \
			defined(POSIX_FADV_RANDOM)
		return posixFadvise(start,len,POSIX_FADV_RANDOM);
	#else
		return true;
	#endif
}

bool file::adviseOnlyOnce(off64_t start, off64_t len) {
	#if defined(RUDIMENTS_HAVE_POSIX_FADVISE) && \
			defined(POSIX_FADV_NOREUSE)
		return posixFadvise(start,len,POSIX_FADV_NOREUSE);
	#else
		return true;
	#endif
}

bool file::adviseWillNeed(off64_t start, off64_t len) {
	#if defined(RUDIMENTS_HAVE_POSIX_FADVISE) && \
			defined(POSIX_FADV_WILLNEED)
		return posixFadvise(start,len,POSIX_FADV_WILLNEED);
	#else
		return true;
	#endif
}

bool file::adviseWontNeed(off64_t start, off64_t len) {
	#if defined(RUDIMENTS_HAVE_POSIX_FADVISE) && \
			defined(POSIX_FADV_DONTNEED)
		return posixFadvise(start,len,POSIX_FADV_DONTNEED);
	#else
		return true;
	#endif
}

bool file::adviseNormalAccess(off64_t start, off64_t len) {
	#if defined(RUDIMENTS_HAVE_POSIX_FADVISE) && \
			defined(POSIX_FADV_NORMAL)
		return posixFadvise(start,len,POSIX_FADV_NORMAL);
	#else
		return true;
	#endif
}

bool file::reserve(off64_t start, off64_t len) {
	#ifdef RUDIMENTS_HAVE_POSIX_FALLOCATE
		if (!offsetFits<off_t>(start) || !offsetFits<off_t>(len)) {
			return false;
		}
		int32_t	result;
		error::clearError();
		do {
			result=posix_fallocate(fd(),start,len);
		} while (result==-1 && error::getErrorNumber()==EINTR &&
						!process::getShutDownFlag());
		return !result;
	#else
		return false;
	#endif
}

bool file::truncate(const char *filename) {
	return truncate(filename,0);
}

bool file::truncate(const char *filename, off64_t size) {
	#ifdef RUDIMENTS_HAVE_TRUNCATE
		if (!offsetFits<off_t>(size)) {
			return false;
		}
		int32_t	result;
		do {
			result=::truncate(filename,size);
		} while (result==-1 && error::getErrorNumber()==EINTR &&
						!process::getShutDownFlag());
		return !result;
	#else
		file	f;
		return f.open(filename,O_WRONLY) && f.truncate(size);
	#endif
}

bool file::truncate() {
	return truncate((off64_t)0);
}

bool file::truncate(off64_t size) {

	// refuse a size that ftruncate() would cut
	#if defined(RUDIMENTS_HAVE_FTRUNCATE) || \
		defined(RUDIMENTS_HAVE_UNDEFINED_FTRUNCATE)
		if (!offsetFits<ftruncatesize_t>(size)) {
			return false;
		}
	#endif

	// flush the buffered block
	if (!flushWriteBuffer(-1,-1)) {
		return false;
	}

	// drop the buffered block
	dropWriteBuffer();

	int32_t	result;
	do {
		#if defined(RUDIMENTS_HAVE_FTRUNCATE) || \
			defined(RUDIMENTS_HAVE_UNDEFINED_FTRUNCATE)
			result=::ftruncate(fd(),size);
		#elif defined(RUDIMENTS_HAVE_SETENDOFFILE)
			// Move the end of the file to size, keep the position.
			// This does not write the zeros of a grow, which takes
			// seconds on a network drive.  lseek() fails with
			// EBADF on a closed descriptor.
			off64_t	saved=lseek(0,SEEK_CUR);
			result=-1;
			if (saved!=-1 && lseek(size,SEEK_SET)!=-1) {
				bool	ended=(SetEndOfFile((HANDLE)
					getHandleFromFileDescriptor(fd()))==
					TRUE);
				DWORD	err=GetLastError();
				if (lseek(saved,SEEK_SET)!=-1) {
					if (ended) {
						result=0;
					} else if (err==ERROR_DISK_FULL ||
							err==ERROR_HANDLE_DISK_FULL) {
						error::setErrorNumber(ENOSPC);
				#ifdef ERROR_FILE_TOO_LARGE
					} else if (err==ERROR_FILE_TOO_LARGE) {
						error::setErrorNumber(EFBIG);
				#endif
					} else if (err==ERROR_ACCESS_DENIED ||
							err==ERROR_USER_MAPPED_FILE) {
						error::setErrorNumber(EACCES);
					} else {
						error::setErrorNumber(EINVAL);
					}
				}
			}
		#elif defined(RUDIMENTS_HAVE__CHSIZE_S)
			// the C runtime ends the program on a closed descriptor
			if (fd()==-1) {
				error::setErrorNumber(EBADF);
				return false;
			}
			result=_chsize_s(fd(),size);
		#else
			#error no ftruncate or anything like it
		#endif
	} while (result==-1 && error::getErrorNumber()==EINTR &&
					!process::getShutDownFlag());
	return !result;
}

bool file::unlockRemainderFromEnd() {
	return unlockRemainderFromEnd(0);
}

bool file::unlockRemainderFromEnd(off64_t start) {
	return unlock(SEEK_END,start,0);
}

bool file::exists(const char *filename) {
	return isAccessible(filename,F_OK);
}

bool file::isReadable(const char *filename) {
	return isAccessible(filename,R_OK);
}

bool file::isWriteable(const char *filename) {
	return isAccessible(filename,W_OK);
}

bool file::isExecutable(const char *filename) {
	return isAccessible(filename,X_OK);
}

bool file::isAccessible(const char *filename, int32_t mode) {
	int32_t	result;
	error::clearError();
	do {
		#if defined(RUDIMENTS_HAVE__ACCESS_S)
			result=(!charstring::isNullOrEmpty(filename))?
						_access_s(filename,mode):-1;
		#elif defined(RUDIMENTS_HAVE_ACCESS)
			result=access(filename,mode);
		#else
			#error no access or anything like it
		#endif
	} while (result==-1 && error::getErrorNumber()==EINTR &&
					!process::getShutDownFlag());
	return !result;
}

bool file::getCurrentProperties() {
	int32_t	result;
	error::clearError();
	do {
		result=RUDIMENTS_FILE_FSTAT(fd(),&pvt->_st);
	} while (result==-1 && error::getErrorNumber()==EINTR &&
					!process::getShutDownFlag());
	if (result) {
		return false;
	}
	#if defined(RUDIMENTS_HAVE_GETFILETYPE)
		pvt->_filetype=GetFileType(
				(HANDLE)getHandleFromFileDescriptor(fd()));
	#endif
	#ifndef RUDIMENTS_HAVE_ST_BLKSIZE
		filesystem	fs;
		pvt->_blocksize=0;
		if (fs.open(pvt->_name)) {
			pvt->_blocksize=fs.getBlockSize();
		}
	#endif
	#if defined(RUDIMENTS_HAVE_GETFILEINFORMATIONBYHANDLE)
		// On Windows, the st_ino and st_dev members aren't set.
		// Get the file index and volume serial numbers for these.

		BY_HANDLE_FILE_INFORMATION	bhfi;
		if (GetFileInformationByHandle(
				(HANDLE)getHandleFromFileDescriptor(fd()),
				&bhfi)==TRUE) {

			pvt->_inode=(((uint64_t)bhfi.nFileIndexHigh)<<32)|
							bhfi.nFileIndexLow;
			pvt->_st.st_dev=bhfi.dwVolumeSerialNumber;
		}
	#endif
	#if defined(RUDIMENTS_FILE_ALLOCATION_SIZE)
		// Windows has no st_blocks.  Get the allocation size for the
		// block count.
		FILE_STANDARD_INFO	fsi;
		pvt->_allocationsize=-1;
		if (GetFileInformationByHandleEx(
				(HANDLE)getHandleFromFileDescriptor(fd()),
				FileStandardInfo,&fsi,sizeof(fsi))==TRUE) {
			pvt->_allocationsize=fsi.AllocationSize.QuadPart;
		}
	#endif
	#if defined(RUDIMENTS_HAVE_GETSECURITYINFO)

		// On Windows, the st_mode isn't set correctly.  Get the DACL
		// of the file and convert it to a mode_t...

		// get the security information
		PACL			dacl=NULL;
		PSECURITY_DESCRIPTOR	ppsd=NULL;
		if (GetSecurityInfo((HANDLE)getHandleFromFileDescriptor(fd()),
					SE_FILE_OBJECT,
					DACL_SECURITY_INFORMATION,
					NULL,NULL,&dacl,NULL,&ppsd)!=
							ERROR_SUCCESS) {
			return false;
		}

		// convert the dacl to perms
		pvt->_st.st_mode=permissions::daclToPermOctal((void *)dacl);

		// clean up
		LocalFree(ppsd);
	#endif
	return true;
}

bool file::stat(const char *filename, void *st) {
	int32_t	result;
	error::clearError();
	do {
		result=::RUDIMENTS_FILE_STAT(filename,(filestat *)st);
	} while (result==-1 && error::getErrorNumber()==EINTR &&
					!process::getShutDownFlag());
	return (result!=-1);
}

mode_t file::getPermissions() {
	return pvt->_st.st_mode;
}

uid_t file::getOwnerUserId() {
	return pvt->_st.st_uid;
}

gid_t file::getOwnerGroupId() {
	return pvt->_st.st_gid;
}

off64_t file::getSize() {
	return pvt->_st.st_size;
}

blksize_t file::getBlockSize() {
	#ifdef RUDIMENTS_HAVE_ST_BLKSIZE
		return pvt->_st.st_blksize;
	#else
		return pvt->_blocksize;
	#endif
}

int64_t file::getBlockCount() {
	#ifdef RUDIMENTS_HAVE_ST_BLOCKS
		return pvt->_st.st_blocks;
	#else
		// count 512-byte units, as st_blocks does
		#if defined(RUDIMENTS_FILE_ALLOCATION_SIZE)
			if (pvt->_allocationsize>=0) {
				return (pvt->_allocationsize+511)/512;
			}
		#endif
		return ((int64_t)getSize()+511)/512;
	#endif
}

#ifndef RUDIMENTS_HAVE_S_ISSOCK
	#define S_ISSOCK(m) (((m&0140000)==0140000)?1:0)
#endif

int32_t file::isSocket() {
	#if defined(_S_IFSOCK)
		return ((pvt->_st.st_mode&_S_IFSOCK)==_S_IFSOCK);
	#elif defined(S_IFSOCK)
		return ((pvt->_st.st_mode&S_IFSOCK)==S_IFSOCK);
	#else
		return S_ISSOCK(pvt->_st.st_mode);
	#endif
}

#ifndef RUDIMENTS_HAVE_S_ISLNK
	#define S_ISLNK(m) (((m&0120000)==0120000)?1:0)
#endif

int32_t file::isSymbolicLink() {
	#if defined(_S_IFLNK)
		return ((pvt->_st.st_mode&_S_IFLNK)==_S_IFLNK);
	#elif defined(S_IFLNK)
		return ((pvt->_st.st_mode&S_IFLNK)==S_IFLNK);
	#else
		return S_ISLNK(pvt->_st.st_mode);
	#endif
}

int32_t file::isRegularFile() {
	#if defined(RUDIMENTS_HAVE_GETFILETYPE)
		return (pvt->_filetype==FILE_TYPE_DISK);
	#elif defined(_S_IFREG)
		return ((pvt->_st.st_mode&_S_IFREG)==_S_IFREG);
	#elif defined(S_IFREG)
		return ((pvt->_st.st_mode&S_IFREG)==S_IFREG);
	#else
		return S_ISREG(pvt->_st.st_mode);
	#endif
}

#ifndef RUDIMENTS_HAVE_S_ISBLK
	#define S_ISBLK(m) (((m&0060000)==0060000)?1:0)
#endif

int32_t file::isBlockDevice() {
	#if defined(_S_IFBLK)
		return ((pvt->_st.st_mode&_S_IFBLK)==_S_IFBLK);
	#elif defined(S_IFBLK)
		return ((pvt->_st.st_mode&S_IFBLK)==S_IFBLK);
	#else
		return S_ISBLK(pvt->_st.st_mode);
	#endif
}

int32_t file::isDirectory() {
	#if defined(_S_IFDIR)
		return ((pvt->_st.st_mode&_S_IFDIR)==_S_IFDIR);
	#elif defined(S_IFDIR)
		return ((pvt->_st.st_mode&S_IFDIR)==S_IFDIR);
	#else
		return S_ISDIR(pvt->_st.st_mode);
	#endif
}

int32_t file::isCharacterDevice() {
	#if defined(RUDIMENTS_HAVE_GETFILETYPE)
		return (pvt->_filetype==FILE_TYPE_CHAR);
	#elif defined(_S_IFCHR)
		return ((pvt->_st.st_mode&_S_IFCHR)==_S_IFCHR);
	#elif defined(S_IFCHR)
		return ((pvt->_st.st_mode&S_IFCHR)==S_IFCHR);
	#else
		return S_ISCHR(pvt->_st.st_mode);
	#endif
}

int32_t file::isFifo() {
	#if defined(RUDIMENTS_HAVE_GETFILETYPE)
		return (pvt->_filetype==FILE_TYPE_PIPE);
	#elif defined(_S_IFIFO)
		return ((pvt->_st.st_mode&_S_IFIFO)==_S_IFIFO);
	#elif defined(S_IFIFO)
		return ((pvt->_st.st_mode&S_IFIFO)==S_IFIFO);
	#else
		return S_ISFIFO(pvt->_st.st_mode);
	#endif
}

time_t file::getLastAccessTime() {
	return pvt->_st.st_atime;
}

time_t file::getLastModificationTime() {
	return pvt->_st.st_mtime;
}

time_t file::getLastChangeTime() {
	return pvt->_st.st_ctime;
}


dev_t file::getDevice() {
	return pvt->_st.st_dev;
}

dev_t file::getDeviceType() {
	return pvt->_st.st_rdev;
}

uint64_t file::getInode() {
	#if defined(RUDIMENTS_HAVE_GETFILEINFORMATIONBYHANDLE)
		return pvt->_inode;
	#else
		// some platforms (OpenVMS) require this cast
		return (uint64_t)pvt->_st.st_ino;
	#endif
}

nlink_t file::getNumberOfHardLinks() {
	return pvt->_st.st_nlink;
}

void file::setGetCurrentPropertiesOnOpen(bool getcurrentpropertiesonopen) {
	pvt->_getcurrentpropertiesonopen=getcurrentpropertiesonopen;
}

bool file::lock(int32_t method, int16_t type,
			int16_t whence, off64_t start, off64_t len) {
	#if defined(RUDIMENTS_HAVE_FCNTL)
		if (!offsetFits<off_t>(start) || !offsetFits<off_t>(len)) {
			return false;
		}
		struct flock	lck;
		lck.l_type=type;
		lck.l_whence=whence;
		lck.l_start=start;
		lck.l_len=len;
		return !fCntl(method,reinterpret_cast<long>(&lck));
	#elif defined(RUDIMENTS_HAVE_LOCKFILEEX)
		if (type==F_UNLCK) {
			return unlock(whence,start,len);
		}
		if ((type!=F_RDLCK && type!=F_WRLCK) || len<0) {
			error::setErrorNumber(EINVAL);
			return false;
		}
		off64_t	cur=getPosition();
		if (cur==-1) {
			return false;
		}
		LARGE_INTEGER	lockstart;
		lockstart.QuadPart=lseek(start,whence);
		if (lockstart.QuadPart==-1) {
			return false;
		}
		if (setPositionRelativeToBeginning(cur)==-1) {
			return false;
		}
		HANDLE		h=(HANDLE)getHandleFromFileDescriptor(fd());
		fileownlocks	*ol=&pvt->_ownlocks;
		ownLocksCheckHandle(ol,h);
		ULONGLONG	s=(ULONGLONG)lockstart.QuadPart;
		ULONGLONG	e=s+lockLength(lockstart.QuadPart,len);

		// release the own locks in the range, then take the new lock
		fileownlocks	released;
		ownLocksInit(&released);
		bool	result=(releaseOwnLocks(ol,s,e,&released) &&
				lockPart(h,s,e,type==F_WRLCK,method!=F_SETLK));
		if (result) {
			ownLocksAdd(ol,s,e,type==F_WRLCK);
		} else {

			// set the released own locks again
			DWORD	err=GetLastError();
			for (uint32_t i=0; i<released.count; i++) {
				fileownlock	*l=&released.locks[i];
				if (lockPart(h,l->start,l->end,
						l->exclusive,false)) {
					ownLocksAdd(ol,l->start,l->end,
							l->exclusive);
				}
			}
			SetLastError(err);
		}
		delete[] released.locks;
		return result;
	#else
		#error no fcntl, LockFile or anything like it
	#endif
}

bool file::checkLock(int16_t type, int16_t whence,
			off64_t start, off64_t len,
			int16_t *conftype, int16_t *confwhence,
			off64_t *confstart, off64_t *conflen) {
	#if defined(RUDIMENTS_HAVE_FCNTL)
		if (!offsetFits<off_t>(start) || !offsetFits<off_t>(len)) {
			return false;
		}
		struct flock	lck;
		lck.l_type=type;
		lck.l_whence=whence;
		lck.l_start=start;
		lck.l_len=len;
		int32_t	result=fCntl(F_GETLK,reinterpret_cast<long>(&lck));
		*conftype=lck.l_type;
		*confwhence=lck.l_whence;
		*confstart=lck.l_start;
		*conflen=lck.l_len;
		return (!result && lck.l_type==F_UNLCK);
	#elif defined(RUDIMENTS_HAVE_LOCKFILEEX)

		// return the request, with F_UNLCK, unless a lock is in the way
		*conftype=F_UNLCK;
		*confwhence=whence;
		*confstart=start;
		*conflen=len;

		if ((type!=F_RDLCK && type!=F_WRLCK) || len<0) {
			error::setErrorNumber(EINVAL);
			return false;
		}
		off64_t	cur=getPosition();
		if (cur==-1) {
			return false;
		}
		LARGE_INTEGER	lockstart;
		lockstart.QuadPart=lseek(start,whence);
		if (lockstart.QuadPart==-1) {
			return false;
		}
		if (setPositionRelativeToBeginning(cur)==-1) {
			return false;
		}
		HANDLE		h=(HANDLE)getHandleFromFileDescriptor(fd());
		fileownlocks	*ol=&pvt->_ownlocks;
		ownLocksCheckHandle(ol,h);
		ULONGLONG	pos=(ULONGLONG)lockstart.QuadPart;
		ULONGLONG	e=pos+lockLength(lockstart.QuadPart,len);
		bool		exclusive=(type==F_WRLCK);

		// Windows can't report a lock without taking it, so take each
		// part that no own lock covers, and release it at once.
		ULONGLONG	partend;
		while (uncoveredPart(ol,&pos,e,&partend)) {

			if (lockPart(h,pos,partend,exclusive,false)) {
				if (!unlockPart(h,pos,partend)) {
					return false;
				}
				pos=partend;
				continue;
			}
			DWORD	err=GetLastError();
			if (err!=ERROR_LOCK_VIOLATION) {
				return false;
			}

			// a shared lock fits where a read lock is in the way
			*conftype=F_WRLCK;
			if (exclusive && lockPart(h,pos,partend,false,false)) {
				unlockPart(h,pos,partend);
				*conftype=F_RDLCK;
			}
			*confwhence=SEEK_SET;
			*confstart=(off64_t)pos;
			*conflen=(!len && partend==e)?0:(off64_t)(partend-pos);
			SetLastError(err);
			return false;
		}
		return true;
	#else
		#error no fcntl(F_GETLK), LockFile or anything like it
	#endif
}

bool file::unlock(int16_t whence, off64_t start, off64_t len) {
	#if defined(RUDIMENTS_HAVE_FCNTL)
		if (!offsetFits<off_t>(start) || !offsetFits<off_t>(len)) {
			return false;
		}
		struct flock	lck;
		lck.l_type=F_UNLCK;
		lck.l_whence=whence;
		lck.l_start=start;
		lck.l_len=len;
		return !fCntl(F_SETLK,reinterpret_cast<long>(&lck));
	#elif defined(RUDIMENTS_HAVE_LOCKFILEEX)
		if (len<0) {
			error::setErrorNumber(EINVAL);
			return false;
		}
		off64_t	cur=getPosition();
		if (cur==-1) {
			return false;
		}
		LARGE_INTEGER	lockstart;
		lockstart.QuadPart=lseek(start,whence);
		if (lockstart.QuadPart==-1) {
			return false;
		}
		if (setPositionRelativeToBeginning(cur)==-1) {
			return false;
		}
		HANDLE		h=(HANDLE)getHandleFromFileDescriptor(fd());
		fileownlocks	*ol=&pvt->_ownlocks;
		ownLocksCheckHandle(ol,h);
		ULONGLONG	s=(ULONGLONG)lockstart.QuadPart;
		ULONGLONG	e=s+lockLength(lockstart.QuadPart,len);
		return releaseOwnLocks(ol,s,e,NULL);
	#else
		#error no fcntl, UnlockFile or anything like it
	#endif
}

bool file::setPermissions(mode_t perms) {
	return permissions::setFilePermissions(fd(),perms);
}

bool file::changeOwner(const char *newuser, const char *newgroup) {
	return changeOwner(userentry::getUserId(newuser),
				groupentry::getGroupId(newgroup));
}

bool file::changeOwner(uid_t uid, gid_t gid) {
	#if defined(RUDIMENTS_HAVE_FCHOWN)

		int32_t	result;
		error::clearError();
		do {
			result=fchown(fd(),uid,gid);
		} while (result==-1 && error::getErrorNumber()==EINTR &&
						!process::getShutDownFlag());
		return !result;

	#elif defined(RUDIMENTS_HAVE_SETSECURITYINFO)

		// get the file handle
		HANDLE	fh=(HANDLE)getHandleFromFileDescriptor(fd());
		if (fh==INVALID_HANDLE_VALUE) {
			return false;
		}

		// get the user and group sid's
		userentry	ue;
		groupentry	ge;
		if (!ue.open(uid) || !ge.open(gid)) {
			return false;
		}

		// adjust my privileges so I can set the owner
		HANDLE	th=NULL;
		if (!OpenProcessToken(GetCurrentProcess(),
					TOKEN_ADJUST_PRIVILEGES,&th)) {
			return false;
		}
		TOKEN_PRIVILEGES	priv;
		priv.PrivilegeCount=1;
		priv.Privileges[0].Attributes=SE_PRIVILEGE_ENABLED;
		const char *privs[5]={
			SE_BACKUP_NAME,
			SE_RESTORE_NAME,
			SE_SECURITY_NAME,
			SE_TAKE_OWNERSHIP_NAME,
			NULL
		};
		for (const char * const *p=privs; *p; p++) {
			LUID	luid;
			if (!LookupPrivilegeValue(NULL,*p,&luid)) {
				CloseHandle(th);
				return false;
			}
			priv.Privileges[0].Luid=luid;
			if (!AdjustTokenPrivileges(th,FALSE,&priv,
					sizeof(TOKEN_PRIVILEGES),NULL,NULL)) {
				CloseHandle(th);
				return false;
			}
		}

		// set the owner/group
		if (SetSecurityInfo(fh,
				SE_FILE_OBJECT,
				OWNER_SECURITY_INFORMATION|
				GROUP_SECURITY_INFORMATION,
				(PSID)ue.getSid(),
				(PSID)ge.getSid(),
				NULL,NULL)!=ERROR_SUCCESS) {
			CloseHandle(th);
			return false;
		}

		// Below is the original way I implemented this.
		// BuildSecurityDescriptor crashes on Windows 8 though.
		// There are other issues too.  Files are kernel objects, so I
		// should probably use Get/SetKernelObjectSecurity instead of
		// Get/SetUserObjectSecurity.  Though the docs also say to use
		// SetSecurityInfo instead of SetKernelObjectSecurity for
		// filesystem objects, which is what I changed it to.
#if 0
		// FIXME: do these need to be freed?
		PSID	usid=(PSID)bytestring::duplicate(ue.getSid(),
							ue.getSidSize());
		PSID	gsid=(PSID)bytestring::duplicate(ge.getSid(),
							ge.getSidSize());

		// build trustees
		TRUSTEE ut;
		bytestring::zero(&ut,sizeof(ut));
		BuildTrusteeWithSid(&ut,usid);
		TRUSTEE gt;
		bytestring::zero(&gt,sizeof(gt));
		BuildTrusteeWithSid(&gt,gsid);

		// get the existing owner/group security info for the file
		// into a security descriptor
		DWORD	sdsize=0;
		SECURITY_INFORMATION	sinfo=
				OWNER_SECURITY_INFORMATION|
				GROUP_SECURITY_INFORMATION;
		GetUserObjectSecurity(fh,&sinfo,NULL,0,&sdsize);
		PSECURITY_DESCRIPTOR	sdesc=
			(PSECURITY_DESCRIPTOR)LocalAlloc(LPTR,sdsize);
		if (!sdesc) {
			CloseHandle(th);
			return false;
		}
		bytestring::zero(sdesc,sdsize);
		if (!GetUserObjectSecurity(fh,&sinfo,sdesc,sdsize,&sdsize)) {
			LocalFree(sdesc);
			CloseHandle(th);
			return false;
		}

		// build a new security descriptor, starting with the existing
		// security descriptor, but updating the user/group info
		PSECURITY_DESCRIPTOR	newsdesc=NULL;
		DWORD	result=BuildSecurityDescriptor(
						&ut,&gt,
						0,NULL,0,NULL,
						sdesc,&sdsize,&newsdesc);
		if (result!=ERROR_SUCCESS) {
			LocalFree(sdesc);
			LocalFree(newsdesc);
			CloseHandle(th);
			return false;
		}

		// apply the new security descriptor to the file
		if (!SetUserObjectSecurity(fh,&sinfo,newsdesc)) {
			LocalFree(sdesc);
			LocalFree(newsdesc);
			CloseHandle(th);
			return false;
		}
		
		// clean up
		LocalFree(sdesc);
		LocalFree(newsdesc);
#endif
		CloseHandle(th);
		return true;
	#else
		RUDIMENTS_SET_ENOSYS
		return false;
	#endif
}

bool file::setPermissions(const char *filename, mode_t perms) {
	return permissions::setFilePermissions(filename,perms);
}

bool file::changeOwner(const char *filename, const char *newuser,
						const char *newgroup) {
	file	fl;
	return (fl.open(filename,O_RDWR) && fl.changeOwner(newuser,newgroup));
}

bool file::changeOwner(const char *filename, uid_t uid, gid_t gid) {
	file	fl;
	return (fl.open(filename,O_RDWR) && fl.changeOwner(uid,gid));
}

bool file::getCanChangeOwner(const char *filename) {
	return !pathConf(filename,_PC_CHOWN_RESTRICTED);
}

bool file::getCanChangeOwner() {
	return !fpathConf(_PC_CHOWN_RESTRICTED);
}

bool file::rename(const char *oldpath, const char *newpath) {
	int32_t	result;
	error::clearError();
	do {
		result=::rename(oldpath,newpath);
	} while (result==-1 && error::getErrorNumber()==EINTR &&
					!process::getShutDownFlag());
	return !result;
}

bool file::remove(const char *filename) {
	int32_t	result;
	error::clearError();
	do {
		#if defined(RUDIMENTS_HAVE__UNLINK)
			result=_unlink(filename);
		#elif defined(RUDIMENTS_HAVE_UNLINK)
			result=unlink(filename);
		#else
			#error no unlink or anything like it
		#endif
	} while (result==-1 && error::getErrorNumber()==EINTR &&
					!process::getShutDownFlag());
	return !result;
}

bool file::createHardLink(const char *oldpath, const char *newpath) {
	#if defined(RUDIMENTS_HAVE_LINK)
		int32_t	result;
		error::clearError();
		do {
			result=link(oldpath,newpath);
		} while (result==-1 && error::getErrorNumber()==EINTR &&
						!process::getShutDownFlag());
		return !result;
	#elif defined(RUDIMENTS_HAVE_LOADLIBRARY)
		bool	retval=false;
		HMODULE	lib=LoadLibrary("KERNEL32");
		if (lib) {
			bool	(*proc)(LPCSTR,LPCSTR,
					LPSECURITY_ATTRIBUTES)=
				(bool (*)(LPCSTR,LPCSTR,
					LPSECURITY_ATTRIBUTES))
					GetProcAddress(lib,"CreateHardLinkA");
			if (proc) {
				retval=proc(newpath,oldpath,NULL);
			}
			FreeLibrary(lib);
		}
		return retval;
	#else
		RUDIMENTS_SET_ENOSYS
		return false;
	#endif
}

bool file::createSymbolicLink(const char *oldpath, const char *newpath) {
	#if defined(RUDIMENTS_HAVE_SYMLINK)
		int32_t	result;
		error::clearError();
		do {
			result=symlink(oldpath,newpath);
		} while (result==-1 && error::getErrorNumber()==EINTR &&
						!process::getShutDownFlag());
		return !result;
	#else
		RUDIMENTS_SET_ENOSYS
		return false;
	#endif
}

char *file::resolveSymbolicLink(const char *filename) {

	#if defined(RUDIMENTS_HAVE_READLINK)
		size_t	inc=directory::getMaxPathLength(filename);
		size_t	max=inc*10;
		for (size_t size=inc; size<max; size=size+inc) {

			// create a buffer to store the path
			char	*buffer=new char[size];

			// read the path into the buffer
			int32_t	len;
			error::clearError();
			do {
				len=::readlink(filename,buffer,size);
			} while (len==-1 && error::getErrorNumber()==EINTR &&
						!process::getShutDownFlag());

			if (len==-1) {

				// if the call to readlink failed, delete the
				// buffer and return NULL
				delete[] buffer;
				return NULL;

			} else if ((size_t)len==size) {

				// if the length of the path was the same as
				// the buffer size the we didn't get the entire
				// path, loop back, increase the size of the
				// buffer and try again
				delete[] buffer;

			} else {
				// NULL-terminate the buffer,
				// readlink() doesn't do this for us
				buffer[len]='\0';
				return buffer;
			}
		}
		return NULL;
	#else
		RUDIMENTS_SET_ENOSYS
		return NULL;
	#endif
}

bool file::sync() {
	#if defined(RUDIMENTS_HAVE_FSYNC) || \
		defined(RUDIMENTS_HAVE_UNDEFINED_FSYNC)
		int32_t	result;
		error::clearError();
		do {
			result=fsync(fd());
		} while (result==-1 && error::getErrorNumber()==EINTR &&
						!process::getShutDownFlag());
		return !result;
	#elif defined(RUDIMENTS_HAVE_FLUSHFILEBUFFERS)
		return (FlushFileBuffers(
			(HANDLE)getHandleFromFileDescriptor(fd()))!=0);
	#elif defined(RUDIMENTS_HAVE_COMMIT)
		// the C runtime ends the program on a closed descriptor
		if (fd()==-1) {
			error::setErrorNumber(EBADF);
			return false;
		}
		return _commit(fd())==0;
	#else
		#error no fsync or anything like it
	#endif
}

bool file::syncData() {
	#ifdef RUDIMENTS_HAVE_FDATASYNC
		int32_t	result;
		error::clearError();
		do {
			result=fdatasync(fd());
		} while (result==-1 && error::getErrorNumber()==EINTR &&
						!process::getShutDownFlag());
		return !result;
	#else
		return sync();
	#endif
}

bool file::setLastAccessTime(const char *filename,
					time_t lastaccesstime) {
	filestat	st;
	if (!stat(filename,&st)) {
		return false;
	}
	return setLastAccessAndModificationTimes(filename,
						lastaccesstime,
						st.st_mtime);
}

bool file::setLastModificationTime(const char *filename,
					time_t lastmodtime) {
	filestat	st;
	if (!stat(filename,&st)) {
		return false;
	}
	return setLastAccessAndModificationTimes(filename,
						st.st_atime,
						lastmodtime);
}

bool file::setLastAccessAndModificationTimes(const char *filename,
						time_t lastaccesstime,
						time_t lastmodtime) {
	#if defined(RUDIMENTS_HAVE_UTIMES_CONST_CHAR) || \
			defined(RUDIMENTS_HAVE_UTIMES_CHAR)
		timeval	tv[2];
		tv[0].tv_sec=static_cast<long>(lastaccesstime);
		tv[0].tv_usec=0;
		tv[1].tv_sec=static_cast<long>(lastmodtime);
		tv[1].tv_usec=0;
		int32_t	result;
		error::clearError();
		do {
			#if defined(RUDIMENTS_HAVE_UTIMES_CONST_CHAR)
				result=utimes(filename,tv);
			#elif defined(RUDIMENTS_HAVE_UTIMES_CHAR)
				result=utimes((char *)filename,tv);
			#endif
		} while (result==-1 && error::getErrorNumber()==EINTR &&
						!process::getShutDownFlag());
		return !result;
	#elif defined(RUDIMENTS_HAVE_UTIME)
		utimbuf	tb;
		tb.actime=static_cast<time_t>(lastaccesstime);
		tb.modtime=static_cast<time_t>(lastmodtime);
		int32_t	result;
		error::clearError();
		do {
			result=utime(filename,&tb);
		} while (result==-1 && error::getErrorNumber()==EINTR &&
						!process::getShutDownFlag());
		return !result;
	#elif defined(RUDIMENTS_HAVE_SETFILETIME)

		// open the file
		HANDLE	handle=CreateFile(filename,
						FILE_WRITE_ATTRIBUTES,
						FILE_SHARE_DELETE|
						FILE_SHARE_READ|
						FILE_SHARE_WRITE,
						NULL,
						OPEN_EXISTING,
						FILE_ATTRIBUTE_NORMAL|
						FILE_FLAG_BACKUP_SEMANTICS,
						NULL);
		if (handle==INVALID_HANDLE_VALUE) {
			return false;
		}

		// windows time starts at 1/1/1601
		// unix time starts at 1/1/1970
		// this is the number of seconds between those dates
		#define	timediff	11644473600

		// convert the times from unix to windows format
		ULARGE_INTEGER	lastaccessfiletime;
		lastaccessfiletime.QuadPart=(lastaccesstime+timediff)*10000000;
		ULARGE_INTEGER	lastmodfiletime;
		lastmodfiletime.QuadPart=(lastmodtime+timediff)*10000000;

		// set the file times
		bool	retval=SetFileTime(handle,NULL,
						(FILETIME *)&lastaccesstime,
						(FILETIME *)&lastmodtime)!=0;

		// close the file
		CloseHandle(handle);

		// return the result
		return retval;
	#else
		RUDIMENTS_SET_ENOSYS
		return false;
	#endif
}

bool file::setLastAccessAndModificationTimes(const char *filename) {
	#if defined(RUDIMENTS_HAVE_UTIMES_CONST_CHAR) || \
			defined(RUDIMENTS_HAVE_UTIMES_CHAR)
		int32_t	result;
		error::clearError();
		do {
			#if defined(RUDIMENTS_HAVE_UTIMES_CONST_CHAR)
				result=utimes(filename,NULL);
			#elif defined(RUDIMENTS_HAVE_UTIMES_CHAR)
				result=utimes((char *)filename,NULL);
			#endif
		} while (result==-1 && error::getErrorNumber()==EINTR &&
						!process::getShutDownFlag());
		return !result;
	#else
		datetime	dt;
		dt.initFromSystemDateTime();
		return setLastAccessAndModificationTimes(filename,
							dt.getEpoch(),
							dt.getEpoch());
	#endif
}

bool file::createFifo(const char *filename, mode_t perms) {
	#if defined(RUDIMENTS_HAVE_MKFIFO)
		int32_t	result;
		error::clearError();
		do {
			result=mkfifo(filename,perms);
		} while (result==-1 && error::getErrorNumber()==EINTR &&
						!process::getShutDownFlag());
		return !result;
	#else
		RUDIMENTS_SET_ENOSYS
		return false;
	#endif
}

int32_t file::createTemporaryFile(char *templatefilename) {
	#if defined(RUDIMENTS_HAVE_MKSTEMP)
		int32_t	result;
		error::clearError();
		do {
			result=mkstemp(templatefilename);
		} while (result==-1 && error::getErrorNumber()==EINTR &&
						!process::getShutDownFlag());
		return result;
	#else
		// sanity check on templatefilename
		char	*lastsix=templatefilename+
				charstring::getLength(templatefilename)-6;
		if (charstring::compare(lastsix,"XXXXXX")) {
			error::setErrorNumber(EINVAL);
			return -1;
		}

		// replace X's with random characters...

		// seed the random number
		uint32_t	seed=prng::getSeed();

		// for each of the 6 characters...
		for (uint8_t i=0; i<6; i++) {

			// get a random number, scale it to 0-60
			seed=prng::generate(seed);
			char	ch=(char)prng::scale(seed,0,59);

			// translate...
			//  0-9  -> '0' - '9'
			// 10-34 -> 'A' - 'Z'
			// 35-59 -> 'a' - 'z'
			if (ch<10) {
				ch=ch+'0';
			} else if (ch<35) {
				ch=ch-10+'A';
			} else {
				ch=ch-35+'a';
			}

			// set character
			lastsix[i]=ch;
		}

		// create the file
		file	f;
		if (!f.create(templatefilename,
				permissions::parsePermString("rw-r--r--"))) {
			return -1;
		}

		// fake it out so the file won't get
		// closed when f is deallocated
		int32_t	fdesc=f.getFileDescriptor();
		f.setFileDescriptor(-1);

		// return the file descriptor
		return fdesc;
	#endif
}

int32_t file::createTemporaryFile(char *templatefilename, mode_t perms) {
	int32_t	result=createTemporaryFile(templatefilename);
	if (result!=1) {
		if (!permissions::setFilePermissions(result,perms)) {
			remove(templatefilename);
			return -1;
		}
	}
	return result;
}

void *file::getInternalFileStatisticsStructure() {
	return (void *)&(pvt->_st);
}

char *file::getDirName(const char *filename) {

	if (!filename) {
		return NULL;
	} else if (!charstring::contains(filename,'/') ||
			!charstring::compare(filename,".")) {
		return charstring::duplicate(".");
	} else if (!charstring::compare(filename,"..")) {
		return charstring::duplicate("..");
	} else if (!charstring::compare(filename,"/")) {
		return charstring::duplicate("/");
	}

	char	*retval=charstring::duplicate(filename);
	charstring::rightTrim(retval,'/');
	char	*lastslash=charstring::findLast(retval,'/');
	if (lastslash==retval) {
		(*(lastslash+1))='\0';
	} else {
		(*lastslash)='\0';
	}
	return retval;
}

char *file::getBaseName(const char *filename) {

	if (!filename) {
		return NULL;
	}

	char	*copy=charstring::duplicate(filename);
	charstring::rightTrim(copy,'/');

	char	*retval;
	char	*ptr=charstring::findLast(copy,'/');
	if (!ptr) {
		retval=charstring::duplicate(copy);
	} else {
		retval=charstring::duplicate(ptr+1);
	}
	delete[] copy;
	return retval;
}

char *file::getBaseName(const char *filename, const char *ext) {

	char	*retval=getBaseName(filename);
	if (!retval) {
		return NULL;
	}

	// truncate the extension, but only if the base name ends with it
	size_t	retvallen=charstring::getLength(retval);
	size_t	extlen=charstring::getLength(ext);
	if (extlen && extlen<=retvallen &&
		!charstring::compare(retval+retvallen-extlen,ext)) {
		retval[retvallen-extlen]='\0';
	}
	return retval;
}

char *file::getExtension(const char *filename) {
	const char	*ext="";
	const char	*dot=charstring::findLast(filename,'.');
	if (dot) {
		ext=dot;
	}
	return charstring::duplicate(ext);
}

char *file::getEightDotThree(const char *filename) {

	// FIXME: I'm sure there's an infinitely more efficient way of
	// doing this using a static buffer...

	// get the base name
	char	*base=getBaseName(filename);

	// get the directory name unless no directory was specified
	char	*dir=NULL;
	if (charstring::compare(base,filename)) {
		dir=getDirName(filename);
	}

	// get the suffix and terminate the base at the final dot
	char	*suffix=NULL;
	char	*finaldot=charstring::findLast(base,'.');
	if (finaldot) {
		suffix=charstring::duplicate(finaldot+1);
		*finaldot='\0';
	}

	// Strip illegal characters from the base.  If we had to strip any
	// characters from the base then we need to force the loop below to
	// put a ~# at the end.
	bool	tryunique=charstring::stripSet(base," .\"/\\[]:;=,");

	// strip illegal characters from the suffix
	charstring::stripSet(suffix," .\"/\\[]:;=,");

	// truncate the base at 8 characters if necessary
	if (charstring::getLength(base)>8) {
		*(base+8)='\0';
	}

	// truncate the suffix at 3 characters if necessary
	if (charstring::getLength(suffix)>3) {
		*(suffix+3)='\0';
	}

	// convert the base and suffix to upper case
	charstring::upper(base);
	charstring::upper(suffix);

	// verify that the filename is unique
	uint8_t		counter=1;
	stringbuffer	fullname;
	char		newbase[9];
	charstring::copy(newbase,base);
	for (;;) {

		// try to come up with a unique name
		if (tryunique) {
			size_t	baselen=charstring::getLength(base);
			if (baselen>6) {
				baselen=6;
			}
			charstring::copy(newbase,base,baselen);
			newbase[baselen]='~';
			newbase[baselen+1]='0'+counter;
			fullname.clear();
			counter++;
		}

		// build the test file name
		if (dir) {
			fullname.append(dir)->append('/');
		}
		fullname.append(newbase);
		if (suffix) {
			fullname.append('.')->append(suffix);
		}

		// if the name we've come up with is the same as the original
		// filename or if a file with the name we've come up with
		// doesn't exist, then go ahead and use the name
		if (!charstring::compare(fullname.getString(),filename) ||
					!exists(fullname.getString())) {
			break;
		}

		// if the counter hits 10 digits then it must not be possible
		// to uniquely name this file
		if (counter==10) {
			delete[] base;
			delete[] dir;
			delete[] suffix;
			return NULL;
		}

		// try for a unique name the next round
		tryunique=true;
	}

	// get the final name
	char	*retval=fullname.detachString();

	// clean up
	delete[] dir;
	delete[] base;
	delete[] suffix;

	// return the name
	return retval;
}

key_t file::generateKey(const char *filename, int32_t id) {
#if defined(RUDIMENTS_HAVE_FTOK)
	#ifdef RUDIMENTS_HAVE_CONST_CHAR_FTOK
		return ::ftok(filename,id);
	#else
		return ::ftok(const_cast<char *>(filename),id);
	#endif
#elif !defined( __VMS)
	file	f;
	if (!f.open(filename,O_RDONLY)) {
		return -1;
	}
	return (key_t)((f.getInode() & 0xffff) |
			((f.getDevice() & 0xff) << 16) |
			((id & 0xff)  << 24));
#else
	RUDIMENTS_SET_ENOSYS
	return -1;
#endif
}

int64_t file::getMaxLinks(const char *filename) {
	return pathConf(filename,_PC_LINK_MAX);
}

int64_t file::getMaxLinks() {
	return fpathConf(_PC_LINK_MAX);
}

bool file::posixFadvise(off64_t offset, off64_t len, int32_t advice) {
	#ifdef RUDIMENTS_HAVE_POSIX_FADVISE
		if (!offsetFits<off_t>(offset) || !offsetFits<off_t>(len)) {
			return false;
		}
		int32_t	result;
		error::clearError();
		do {
			result=posix_fadvise(fd(),offset,len,advice);
		} while (result==-1 && error::getErrorNumber()==EINTR &&
						!process::getShutDownFlag());
		return !result;
	#else
		// on platforms that don't support this, it's ok to just return
		// success since really it only gives the filesystem hints
		return true;
	#endif
}

int64_t file::pathConf(const char *path, int32_t name) {
	#if defined(RUDIMENTS_HAVE_PATHCONF)
		int64_t	result;
		error::clearError();
		do {
			result=pathconf(path,name);
		} while (result==-1 && error::getErrorNumber()==EINTR &&
						!process::getShutDownFlag());
		return result;
	#else
		RUDIMENTS_SET_ENOSYS
		return -1;
	#endif
}

int64_t file::fpathConf(int32_t name) {
	#if defined(RUDIMENTS_HAVE_FPATHCONF)
		int64_t	result;
		error::clearError();
		do {
			result=fpathconf(fd(),name);
		} while (result==-1 && error::getErrorNumber()==EINTR &&
						!process::getShutDownFlag());
		return result;
	#else
		RUDIMENTS_SET_ENOSYS
		return -1;
	#endif
}

#if !defined(RUDIMENTS_HAVE_GLOB) && !defined(RUDIMENTS_HAVE_FINDFIRSTFILE)
static void getMatchingFileNames(const char *root,
					const char * const *patternparts,
					uint64_t patternpartindex,
					uint64_t patternpartcount,
					linkedlist<char *> *matches) {

	// get the current part of the pattern that we're working with
	const char	*pattern=patternparts[patternpartindex];

	// open the root directory that was passed in
	directory	d;
	if (!d.open(root)) {
		// we're emulating glob() without GLOB_ERR, so there's
		// no need to set an error if this fails, just return
		return;
	}
	d.rewind();

	// run through the directory...
	for (;;) {

		// get the file name
		char	*f=d.read();

		// bail if we hit the end of the directory
		if (!f) {
			return;
		}

		// skip . and ..
		if (!charstring::compare(f,".") ||
			!charstring::compare(f,"..")) {
			delete[] f;
			continue;
		}

		// if the file name matches the pattern...
		if (charstring::compareWithWildcards(f,pattern,'?','*')) {

			// build the full path name of the file
			// (root is presumed to already have a
			// trailing directory separator)
			stringbuffer	fpn;
			fpn.append(root)->append(f);

			// is this a directory?
			filestat	st;
			int32_t		result;
			error::clearError();
			do {
				result=::RUDIMENTS_FILE_STAT(
							fpn.getString(),&st);
			} while (result==-1 &&
					error::getErrorNumber()==EINTR &&
					!process::getShutDownFlag());
			if (result==-1) {
				// we're emulating glob() without GLOB_ERR, so
				// there's no need to set an error if this
				// fails, just return
				return;
			}
			bool	isdir=false;
			#if defined(_S_IFDIR)
				isdir=((st.st_mode&_S_IFDIR)==_S_IFDIR);
			#elif defined(S_IFDIR)
				isdir=((st.st_mode&S_IFDIR)==S_IFDIR);
			#else
				isdir=S_ISDIR(pvt->_st.st_mode);
			#endif

			// appenda directory separator (if necessary)
			if (isdir) {
				fpn.append(sys::getDirectorySeparator());
			}

			// if we're at the end of the set
			// of patterns to match...
			if (patternpartindex==patternpartcount-1) {

				// append full pathname to "matches"
				matches->append(fpn.detachString());

			} else

			// otherwise, if this is a directory, recurse...
			if (isdir) {
				getMatchingFileNames(
						fpn.getString(),
						patternparts,
						patternpartindex+1,
						patternpartcount,
						matches);
			}
		}
	}
}
#endif

bool file::getMatchingFileNames(const char *pattern,
					linkedlist<char *> *matches) {

	// handle degenerate case
	if (charstring::isNullOrEmpty(pattern)) {
		return true;
	}

	#if defined(RUDIMENTS_HAVE_GLOB)

		// match, also append a slash to matching directories
		// and don't sort the returned pathnames
		glob_t	g;
		bytestring::zero(&g,sizeof(g));
		int	result=glob(pattern,GLOB_MARK|GLOB_NOSORT,NULL,&g);
		if (result==GLOB_NOSPACE
				#ifdef GLOB_ABEND
				|| result==GLOB_ABEND
				#endif
				#ifdef GLOB_ABORTED
				|| result==GLOB_ABORTED
				#endif
				) {
			globfree(&g);
			return false;
		#ifdef GLOB_NOMATCH
		} else if (result==GLOB_NOMATCH) {
			// actually not an error, per-se
			globfree(&g);
			return true;
		#endif
		#ifdef GLOB_NOSYS
		} else if (result==GLOB_NOSYS) {
			RUDIMENTS_SET_ENOSYS
			globfree(&g);
			return false;
		#endif
		}

		// populate "matches"
		for (const char * const *p=
			(const char * const *)g.gl_pathv; *p; p++) {
			matches->append(charstring::duplicate(*p));
		}

		// clean up
		globfree(&g);

	#elif defined(RUDIMENTS_HAVE_FINDFIRSTFILE)

		// initiate a find
		WIN32_FIND_DATA	fd;
		HANDLE		fh=FindFirstFile(pattern,&fd);

		// bail if nothing was found
		if (fh==INVALID_HANDLE_VALUE) {
			return true;
		}

		// iterate over all subsequent matches
		do {
			matches->append(charstring::duplicate(fd.cFileName));
		} while (FindNextFile(fh,&fd));

		// clean up
		FindClose(fh);

	#else

		// get whether to start at root or current directory
		// FIXME: implement this for windows...
		stringbuffer	root;
		if (pattern[0]!=sys::getDirectorySeparator()) {
			char	*c=directory::getCurrentWorkingDirectory();
			root.append(c);
			delete[] c;
		}
		root.append(sys::getDirectorySeparator());

		// split pattern on directory separator
		char		delim[2];
		delim[0]=sys::getDirectorySeparator();
		delim[1]='\0';
		char		**parts;
		uint64_t	partcount;
		charstring::split(pattern,delim,true,&parts,&partcount);

		// get matching file names
		::getMatchingFileNames(root.getString(),
					parts,0,partcount,matches);

		// clear any errors that may have been set by the above
		error::clearError();

		// clean up
		for (uint64_t i=0; i<partcount; i++) {
			delete[] parts[i];
		}
		delete[] parts;

	#endif
	return true;
}

bool file::getMatchingFileNames(const char * const *patterns,
					linkedlist<char *> *matches) {
	for (const char * const *pattern=patterns; *pattern; pattern++) {
		if (!getMatchingFileNames(*pattern,matches)) {
			return false;
		}
	}
	return true;
}

bool file::getMatchingFileNames(linkedlist<const char *> *pattern,
					linkedlist<char *> *matches) {
	for (listnode<const char *> *patternnode=pattern->getFirst();
			patternnode; patternnode=patternnode->getNext()) {
		if (!getMatchingFileNames(patternnode->getValue(),matches)) {
			return false;
		}
	}
	return true;
}

bool file::getMatchingFileNames(linkedlist<char *> *pattern,
					linkedlist<char *> *matches) {
	for (listnode<char *> *patternnode=pattern->getFirst();
			patternnode; patternnode=patternnode->getNext()) {
		if (!getMatchingFileNames(patternnode->getValue(),matches)) {
			return false;
		}
	}
	return true;
}
