// Copyright (c) David Muse
// See the COPYING file for more information

//#define DEBUG_PASSFD 1
//#define DEBUG_WRITE 1
//#define DEBUG_READ 1
//#define DEBUG_BUFFERING 1

#if defined(DEBUG_PASSFD) || defined(DEBUG_WRITE) || \
	defined(DEBUG_READ) || defined(DEBUG_BUFFERING)
#ifdef _MSC_VER
	#define debugPrintf(ARGS,...) if (this!=&stdoutput) { stdoutput.printf(ARGS,__VA_ARGS__); }
#else
	#define debugPrintf(ARGS...) if (this!=&stdoutput) { stdoutput.printf(ARGS); }
#endif
#define debugSafePrint(string) if (this!=&stdoutput) { stdoutput.safePrint(string); }
#endif

#include <rudiments/filedescriptor.h>
#include <rudiments/listener.h>
#include <rudiments/charstring.h>
#include <rudiments/character.h>
#include <rudiments/bytestring.h>
#include <rudiments/stringbuffer.h>
#include <rudiments/thread.h>
#include <rudiments/semaphoreset.h>
#include <rudiments/file.h>
#include <rudiments/memorymap.h>
#include <rudiments/permissions.h>
#include <rudiments/sys.h>
#include <rudiments/process.h>
#include <rudiments/error.h>
#include <rudiments/stdio.h>

#include <rudiments/private/winsock.h>

#ifdef RUDIMENTS_HAVE_IO_H
	#include <io.h>
#endif
#ifdef RUDIMENTS_HAVE_SYS_TIME_H
	#include <sys/time.h>
#endif
#ifdef RUDIMENTS_HAVE_UNISTD_H
	#include <unistd.h>
#endif
#ifdef RUDIMENTS_HAVE_FCNTL_H
	#include <fcntl.h>
#endif
#ifdef RUDIMENTS_HAVE_SYS_FCNTL_H
	#include <sys/fcntl.h>
#endif
#ifdef RUDIMENTS_HAVE_SYS_IOCTL_H
	#include <sys/ioctl.h>
#endif
#ifdef RUDIMENTS_HAVE_BLKGETSIZE64
	#include <linux/fs.h>
#endif

#include <stdio.h>
#if defined(RUDIMENTS_HAVE_VASPRINTF) && defined(RUDIMENTS_HAVE_STDLIB_H)
	#include <stdlib.h>
#endif
#ifdef RUDIMENTS_HAVE_WCHAR_H
	#ifdef RUDIMENTS_HAVE_VARCHAR_H
		#include <varchar.h>
	#endif
	// Solaris 2.5.1 <widec.h> (pulled in by <wctype.h>) defines getwc/
	// putwc/getwchar/putwchar as macros that clash with the <wchar.h>
	// prototypes; drop them first.
	#undef getwc
	#undef putwc
	#undef getwchar
	#undef putwchar
	#include <wchar.h>
#endif

// NOTE: These next two headers must be included in this order or LITTLE_ENDIAN
// will be multiply-defined on linux libc4 systems.  Other systems are
// unaffected.
#ifdef RUDIMENTS_HAVE_NETINET_TCP_H
	// some libc5 systems need this extern "C" wrapper
	extern "C" {
	#include <netinet/tcp.h>
	}
#endif
#ifdef RUDIMENTS_HAVE_NETINET_IN_H
	#include <netinet/in.h>
#endif


#ifdef RUDIMENTS_HAVE_SYS_UIO_H
	#include <sys/uio.h>
#endif
#ifdef RUDIMENTS_HAVE_LIMITS_H
	#include <limits.h>
#endif
#ifdef RUDIMENTS_HAVE_ARPA_INET_H
	#include <arpa/inet.h>
#endif
#ifdef RUDIMENTS_HAVE_BYTESWAP_H
	#ifdef RUDIMENTS_HAVE_SAFE_BYTESWAP_H_AFTER_NETINET_IN_H
		#include <byteswap.h>
	#endif
#endif
#ifdef RUDIMENTS_HAVE_MACHINE_ENDIAN_H
	#include <machine/endian.h>
#endif
#ifdef RUDIMENTS_HAVE_OSSWAPHOSTTOLITTLEINT64
	#include <libkern/OSByteOrder.h>
#endif
#ifdef RUDIMENTS_HAVE_SYS_BYTEORDER_H
	#include <sys/byteorder.h>
#endif
#ifdef RUDIMENTS_HAVE_OS_SUPPORT_BYTEORDER_H
	#include <os/support/ByteOrder.h>
#endif

// apparently on windows, there are no byte-order macros of any kind
#ifdef _WIN32
	#define __LITTLE_ENDIAN	1234
	#define __BIG_ENDIAN	4321
	#define __BYTE_ORDER	__LITTLE_ENDIAN
#endif

// On solaris (and probably others), BYTE_ORDER is undefined (even with
// underscore prefixes.  Either _BIG_ENDIAN or _LITTLE_ENDIAN is
// defined, but it's just "defined", not set to any value.
#if !defined(__BYTE_ORDER) && \
	!defined(_BYTE_ORDER) && \
	!defined(BYTE_ORDER) && \
	(defined(_BIG_ENDIAN) || defined(_LITTLE_ENDIAN))

	#define __LITTLE_ENDIAN 1234
	#define __BIG_ENDIAN	4321

	#ifdef _LITTLE_ENDIAN
		#define __BYTE_ORDER	__LITTLE_ENDIAN
	#else
		#define __BYTE_ORDER	__BIG_ENDIAN
	#endif
#endif

#ifndef __BYTE_ORDER
	#if defined(BYTE_ORDER)
		#define __BYTE_ORDER BYTE_ORDER
	#elif defined (_BYTE_ORDER)
		#define __BYTE_ORDER _BYTE_ORDER
	#endif
#endif

#ifndef __BIG_ENDIAN
	#if defined(BIG_ENDIAN)
		#define __BIG_ENDIAN BIG_ENDIAN
	#elif defined(_BIG_ENDIAN)
		#define __BIG_ENDIAN _BIG_ENDIAN
	#endif
#endif

#ifndef __LITTLE_ENDIAN
	#if defined(LITTLE_ENDIAN)
		#define __LITTLE_ENDIAN LITTLE_ENDIAN
	#elif defined(_LITTLE_ENDIAN)
		#define __LITTLE_ENDIAN _LITTLE_ENDIAN
	#endif
#endif

// for FD_SET (macro that uses memset) on solaris
#ifdef RUDIMENTS_HAVE_STRING_H
	#include <string.h>
#endif

#ifdef RUDIMENTS_NEED_XNET_PROTOTYPES
extern ssize_t __xnet_recvmsg (int, struct msghdr *, int);
extern ssize_t __xnet_sendmsg (int, const struct msghdr *, int);
#endif

// some platforms (solaris <= 9) don't have these macros
#ifndef CMSG_LEN
	#ifndef CMSG_ALIGN
		#define CMSG_ALIGN(len)	\
				(((len) + sizeof(size_t)-1) & \
				(size_t)~(sizeof(size_t)-1))
	#endif
	#define CMSG_LEN(len)	(CMSG_ALIGN(sizeof(struct cmsghdr))+(len))
#endif

// SCO OpenServer < 5.0.7 has an error in the sys/socket.h header.
// Internally, libc supports accrights/accrightslen but the header defines
// the struct as having control/controllen components.  This hack works
// around the problem.
// http://www.linuxmisc.com/9-unix-programmer/af8e2f1e03a2b913.htm
#ifdef RUDIMENTS_HAVE_BAD_SCO_MSGHDR
	#undef RUDIMENTS_HAVE_MSGHDR_MSG_CONTROLLEN
	#define RUDIMENTS_HAVE_MSGHDR_MSG_ACCRIGHTS 1
	#define msg_accrights msg_control
	#define msg_accrightslen msg_controllen
#endif

// if SSIZE_MAX is undefined...
#ifndef SSIZE_MAX
	#if defined(_WIN32)
		#define SSIZE_MAX LONG_MAX
	#else
		// a good safe value that should even work on 16-bit systems
		#define SSIZE_MAX 16383
	#endif
#endif

#ifdef RUDIMENTS_HAVE_UNDEFINED_SENDMSG
extern "C" ssize_t sendmsg(int, const struct msghdr *,int);
#endif

#ifdef RUDIMENTS_HAVE_UNDEFINED_RECVMSG
extern "C" ssize_t recvmsg(int, struct msghdr *,int);
#endif

#ifdef RUDIMENTS_HAVE_UNDEFINED_GETPEERNAME
extern "C" int getpeername(int, struct sockaddr *,socklen_t *);
#endif

#ifdef RUDIMENTS_HAVE_UNDEFINED_GETSOCKOPT
extern "C" int getsockopt(int, int, int, void *, socklen_t *);
#endif

#ifdef RUDIMENTS_HAVE_UNDEFINED_SETSOCKOPT
extern "C" int setsockopt(int, int, int, const void *, socklen_t);
#endif

class filedescriptorprivate {
	friend class filedescriptor;
	private:
		bool	_retryinterruptedreads:1;
		bool	_retryinterruptedwrites:1;
		bool	_retryinterruptedwaits:1;
		bool	_retryinterruptedfcntl:1;
		bool	_retryinterruptedioctl:1;
		bool	_allowshortreads:1;
		bool	_allowshortwrites:1;
		bool	_translatebyteorder:1;

		int32_t	_fd;

		socketlayer	*_socklr;

		const char	*_type;

		listener	*_lstnr;

		bool		_isstream;
		off64_t		_offset;
		bool		_seekpending;
		off64_t		_writeblockoffset;
		size_t		_writeblocksize;
		ssize_t 	(filedescriptor::*_readPtr)(
						byte_t *,size_t,
						int32_t,int32_t);
		ssize_t 	(filedescriptor::*_writePtr)(
						const byte_t *,size_t,
						int32_t,int32_t);

		memorymap	*_writebuffermap;
		byte_t		*_writebufferunaligned;
		byte_t		*_writebuffer;
		byte_t		*_writebufferhead;
		byte_t		*_writebuffertail;
		byte_t		*_writebufferend;
		size_t		_writebufferreadavail;
		size_t		_writebufferwriteavail;
		bool		_writebufferdirty;
		bool		_writebuffermmapenabled;

		byte_t		*_readbuffer;
		byte_t		*_readbufferhead;
		byte_t		*_readbuffertail;
		byte_t		*_readbufferend;

		int32_t		_nodelay;

		size_t		_maxssizet;

		int32_t		_writeerrno;
};

filedescriptor::filedescriptor() : input(), output() {
	pvt=new filedescriptorprivate;
	construct();
}

filedescriptor::filedescriptor(int32_t fd) : input(), output() {
	pvt=new filedescriptorprivate;
	construct();
	setFileDescriptor(fd);
}

void filedescriptor::construct() {
	setFileDescriptor(-1);
	pvt->_retryinterruptedreads=false;
	pvt->_retryinterruptedwrites=false;
	pvt->_retryinterruptedwaits=true;
	pvt->_retryinterruptedfcntl=true;
	pvt->_retryinterruptedioctl=true;
	pvt->_allowshortreads=false;
	pvt->_allowshortwrites=false;
	pvt->_translatebyteorder=false;
	pvt->_socklr=NULL;
	pvt->_type="filedescriptor";
	pvt->_lstnr=NULL;
	pvt->_isstream=true;
	pvt->_offset=0;
	pvt->_seekpending=false;
	pvt->_writeblockoffset=0;
	pvt->_writeblocksize=0;
	pvt->_readPtr=&filedescriptor::unBufferedRead;
	pvt->_writePtr=&filedescriptor::unBufferedWrite;
	pvt->_writebuffermap=NULL;
	pvt->_writebufferunaligned=NULL;
	pvt->_writebuffer=NULL;
	pvt->_writebufferhead=NULL;
	pvt->_writebuffertail=NULL;
	pvt->_writebufferend=NULL;
	pvt->_writebufferreadavail=0;
	pvt->_writebufferwriteavail=0;
	pvt->_writebufferdirty=false;
	pvt->_writebuffermmapenabled=false;
	pvt->_readbuffer=NULL;
	pvt->_readbufferhead=NULL;
	pvt->_readbuffertail=NULL;
	pvt->_readbufferend=NULL;
	pvt->_nodelay=0;
	pvt->_maxssizet=(size_t)sys::getMaxSSizeT();
	pvt->_writeerrno=0;
}

filedescriptor::~filedescriptor() {

	// see NOTE in ~threadmutex()

	if (!pvt) {
		return;
	}

	// flush the write buffer of a storage file
	if (!pvt->_isstream && pvt->_fd!=-1 && pvt->_writebuffer) {
		flushWriteBuffer(-1,-1);
	}

	// clean up read buffer
	byte_t	*tmpbuffer=pvt->_readbuffer;
	pvt->_readbuffer=NULL;
	delete[] tmpbuffer;

	// clean up write buffer
	memorymap	*tmpmap=pvt->_writebuffermap;
	pvt->_writebuffermap=NULL;
	delete tmpmap;
	tmpbuffer=pvt->_writebufferunaligned;
	pvt->_writebufferunaligned=NULL;
	delete[] tmpbuffer;

	// keep close() from flushing the freed buffer
	pvt->_writebuffer=NULL;
	pvt->_writebufferhead=NULL;
	pvt->_writebuffertail=NULL;
	pvt->_writebufferend=NULL;

	// clean up listener
	listener	*tmplstnr=pvt->_lstnr;
	pvt->_lstnr=NULL;
	delete tmplstnr;

	// close
	close();

	// clean up pvt
	filedescriptorprivate	*tmppvt=pvt;
	pvt=NULL;
	delete tmppvt;
}

bool filedescriptor::setWriteBufferSize(size_t size) {

	// finagle size
	// FIXME: I think this can be larger
	if (size>SSIZE_MAX) {
		size=SSIZE_MAX;
	}

	// set/unset stream/storage buffers, as appropriate
	return (size)?
		((pvt->_isstream)?
			setStreamWriteBufferSize(size):
			setStorageWriteBufferSize(size)):
		((pvt->_isstream)?
			unsetStreamWriteBuffer():
			unsetStorageWriteBuffer());
}

bool filedescriptor::setStreamWriteBufferSize(size_t size) {

	#if defined(DEBUG_WRITE) && defined(DEBUG_BUFFERING)
	debugPrintf("%d: setStreamWriteBufferSize(%d,attempting %d bytes",
			(int)process::getProcessId(),(int)pvt->_fd,(int)size);
	#endif

	// flush the write buffer
	if (pvt->_fd!=-1 && pvt->_writebuffer && !flushWriteBuffer(-1,-1)) {
		#if defined(DEBUG_WRITE) && defined(DEBUG_BUFFERING)
		debugPrintf(",error: flush failed)\n");
		#endif
		return false;
	}

	// invalidate stuff that's only used
	// when buffering storage
	pvt->_offset=0;
	pvt->_writeblockoffset=0;

	// update write block size
	pvt->_writeblocksize=size;

	// clean up
	delete pvt->_writebuffermap;
	pvt->_writebuffermap=NULL;
	delete[] pvt->_writebufferunaligned;

	// create a new buffer
	allocateWriteBuffer(size);

	// update the write buffer pointers and counts
	pvt->_writebufferhead=pvt->_writebuffer;
	pvt->_writebuffertail=pvt->_writebuffer;
	pvt->_writebufferend=pvt->_writebuffer+size;
	pvt->_writebufferreadavail=size;
	pvt->_writebufferwriteavail=size;

	// mark the write buffer not dirty
	pvt->_writebufferdirty=false;

	// set the write method to use
	pvt->_writePtr=&filedescriptor::streamBufferedWrite;

	#if defined(DEBUG_WRITE) && defined(DEBUG_BUFFERING)
	debugPrintf(",success)\n");
	#endif
	return true;
}

bool filedescriptor::setStorageWriteBufferSize(size_t size) {

	#if defined(DEBUG_WRITE) && defined(DEBUG_BUFFERING)
	debugPrintf("%d: setStorageWriteBufferSize(%d,attempting %d bytes",
			(int)process::getProcessId(),(int)pvt->_fd,(int)size);
	#endif

	// flush the write buffer
	if (pvt->_fd!=-1 && pvt->_writebuffer && !flushWriteBuffer(-1,-1)) {
		#if defined(DEBUG_WRITE) && defined(DEBUG_BUFFERING)
		debugPrintf(",error: flush failed)\n");
		#endif
		return false;
	}

	// figure out the current offset...
	//
	// If we haven't been buffering then we need to set pvt->_offset from
	// the current position in the file.
	//
	// If we have been buffering then pvt->_offset ought to already be
	// valid.
	if (!pvt->_writebuffer) {
		off64_t	pos=getPosition();
		if (pos==-1) {
			#if defined(DEBUG_WRITE) && defined(DEBUG_BUFFERING)
			debugPrintf(",error: lseek failed)\n");
			#endif
			return false;
		}
		pvt->_offset=pos;
	}

	// update write block offset and write block size
	pvt->_writeblockoffset=pvt->_offset/size*size;
	pvt->_writeblocksize=size;

	// clean up but don't create a new write buffer
	// the new buffer will be created during the first call to
	// realignWriteBuffer()
	delete pvt->_writebuffermap;
	pvt->_writebuffermap=NULL;
	delete[] pvt->_writebufferunaligned;
	pvt->_writebufferunaligned=NULL;

	// update the write buffer pointers and counts
	pvt->_writebuffer=NULL;
	pvt->_writebufferhead=NULL;
	pvt->_writebuffertail=NULL;
	pvt->_writebufferend=NULL;
	pvt->_writebufferreadavail=0;
	pvt->_writebufferwriteavail=0;

	// mark the write buffer not dirty
	pvt->_writebufferdirty=false;

	// set the read and write methods to use
	// (for storage, if we're buffering writes
	// then we have to buffer reads too)
	pvt->_readPtr=&filedescriptor::storageBufferedRead;
	pvt->_writePtr=&filedescriptor::storageBufferedWrite;

	#if defined(DEBUG_WRITE) && defined(DEBUG_BUFFERING)
	debugPrintf(",success)\n");
	#endif
	return true;
}

bool filedescriptor::unsetStreamWriteBuffer() {

	#if defined(DEBUG_WRITE) && defined(DEBUG_BUFFERING)
	debugPrintf("%d: unsetStreamWriteBuffer(%d,",
			(int)process::getProcessId(),(int)pvt->_fd);
	#endif

	// flush the write buffer
	if (pvt->_fd!=-1 && pvt->_writebuffer && !flushWriteBuffer(-1,-1)) {
		#if defined(DEBUG_WRITE) && defined(DEBUG_BUFFERING)
		debugPrintf("flush failed)\n");
		#endif
		return false;
	}

	// invalidate stuff that's only used
	// when buffering storage
	pvt->_offset=0;
	pvt->_writeblockoffset=0;

	// update write block size
	pvt->_writeblocksize=0;

	// clean up
	delete pvt->_writebuffermap;
	pvt->_writebuffermap=NULL;
	delete[] pvt->_writebufferunaligned;
	pvt->_writebufferunaligned=NULL;

	// update the write buffer pointers and counts
	pvt->_writebuffer=NULL;
	pvt->_writebufferhead=NULL;
	pvt->_writebuffertail=NULL;
	pvt->_writebufferend=NULL;
	pvt->_writebufferreadavail=0;
	pvt->_writebufferwriteavail=0;

	// mark the write buffer not dirty
	pvt->_writebufferdirty=false;

	// set the write method to use
	pvt->_writePtr=&filedescriptor::unBufferedWrite;

	#if defined(DEBUG_WRITE) && defined(DEBUG_BUFFERING)
	debugPrintf(",success)\n");
	#endif
	return true;
}

bool filedescriptor::unsetStorageWriteBuffer() {

	#if defined(DEBUG_WRITE) && defined(DEBUG_BUFFERING)
	debugPrintf("%d: unsetStorageWriteBuffer(%d,",
			(int)process::getProcessId(),(int)pvt->_fd);
	#endif

	// flush the write buffer
	if (pvt->_fd!=-1 && pvt->_writebuffer && !flushWriteBuffer(-1,-1)) {
		#if defined(DEBUG_BUFFERING)
		debugPrintf("flush failed)\n");
		#endif
		return false;
	}

	// If we were buffering previously then the current file position is
	// probably pvt->_writeblockoffset, or not at pvt->_offset yet if a
	// seek is pending.  Go to pvt->_offset instead.
	if (pvt->_writebuffer || pvt->_seekpending) {
		// a descriptor that can not seek has no position to restore
		if (lseek(pvt->_offset,SEEK_SET)!=pvt->_offset &&
				error::getErrorNumber()!=ESPIPE) {
			#if defined(DEBUG_BUFFERING)
			debugPrintf("lseek failed)\n");
			#endif
			return false;
		}
	}

	// update write block offset and write block size
	pvt->_seekpending=false;
	pvt->_writeblockoffset=0;
	pvt->_writeblocksize=0;

	// clean up
	delete pvt->_writebuffermap;
	pvt->_writebuffermap=NULL;
	delete[] pvt->_writebufferunaligned;
	pvt->_writebufferunaligned=NULL;

	// update the write buffer pointers and counts
	pvt->_writebuffer=NULL;
	pvt->_writebufferhead=NULL;
	pvt->_writebuffertail=NULL;
	pvt->_writebufferend=NULL;
	pvt->_writebufferreadavail=0;
	pvt->_writebufferwriteavail=0;

	// mark the write buffer not dirty
	pvt->_writebufferdirty=false;

	// set the read and write methods to use
	// (for storage, if we're not buffering writes then we
	// can't buffer reads either)
	pvt->_readPtr=&filedescriptor::unBufferedRead;
	pvt->_writePtr=&filedescriptor::unBufferedWrite;

	#if defined(DEBUG_WRITE) && defined(DEBUG_BUFFERING)
	debugPrintf(",success)\n");
	#endif
	return true;
}

void filedescriptor::allocateWriteBuffer(size_t size) {

	// If the file was opened with O_DIRECT then we can only copy data to
	// an address that is aligned to a multiple of the fllesystem's block
	// size.  We'll assume that "size" is a multiple of the filesystem's
	// block size and align to that.

	// Allocate pvt->_writebufferunaligned with enough space that a pointer
	// inside of it can be aligned to an address that is a multiple of
	// "size".
	size_t	extra=size-1;
	pvt->_writebufferunaligned=new byte_t[size+extra];

	// Set pvt->_writebuffer to the first address that is a multiple of
	// "size" within pvt->_writebufferunaligned.
	pvt->_writebuffer=(byte_t *)
		((((size_t)pvt->_writebufferunaligned)+extra)&~extra);
}

size_t filedescriptor::getWriteBufferSize() {
	return pvt->_writeblocksize;
}

bool filedescriptor::setReadBufferSize(size_t size) {

	// finagle size
	// FIXME: I think this can be larger
	if (size>SSIZE_MAX) {
		size=SSIZE_MAX;
	}

	// set/unset stream/storage buffers, as appropriate
	return (size)?
		((pvt->_isstream)?
			setStreamReadBufferSize(size):
			setStorageReadBufferSize(size)):
		((pvt->_isstream)?
			unsetStreamReadBuffer():
			unsetStorageReadBuffer());
}

bool filedescriptor::setStreamReadBufferSize(size_t size) {

	#if defined(DEBUG_READ) && defined(DEBUG_BUFFERING)
	debugPrintf("%d: setStreamReadBufferSize(%d,attempting %d bytes",
			(int)process::getProcessId(),(int)pvt->_fd,(int)size);
	#endif

	// count bytes read into the buffer but not yet returned
	size_t	unread=(pvt->_readbuffer)?
			(size_t)(pvt->_readbuffertail-pvt->_readbufferhead):0;

	// refuse a size that can't hold them
	if (unread>size) {
		#if defined(DEBUG_READ) && defined(DEBUG_BUFFERING)
		debugPrintf(",error: %d unread bytes)\n",(int)unread);
		#endif
		return false;
	}

	// create a new buffer and keep the unread bytes
	byte_t	*newbuffer=new byte_t[size];
	if (unread) {
		bytestring::copy(newbuffer,pvt->_readbufferhead,unread);
	}

	// clean up the old buffer
	delete[] pvt->_readbuffer;
	pvt->_readbuffer=newbuffer;

	// update the read buffer pointers
	pvt->_readbufferhead=pvt->_readbuffer;
	pvt->_readbuffertail=pvt->_readbuffer+unread;
	pvt->_readbufferend=pvt->_readbuffer+size;

	// set the read method to use
	pvt->_readPtr=&filedescriptor::streamBufferedRead;

	#if defined(DEBUG_READ) && defined(DEBUG_BUFFERING)
	debugPrintf(",success)\n");
	#endif
	return true;
}

bool filedescriptor::setStorageReadBufferSize(size_t size) {

	// for storage filedescriptors, we only
	// use one buffer, the write buffer

	// clean up but don't create a new read buffer
	delete[] pvt->_readbuffer;
	pvt->_readbuffer=NULL;

	// update the read buffer pointers
	pvt->_readbufferhead=NULL;
	pvt->_readbuffertail=NULL;
	pvt->_readbufferend=NULL;

	// set the write buffer size
	return setWriteBufferSize(size);
}

bool filedescriptor::unsetStreamReadBuffer() {

	#if defined(DEBUG_READ) && defined(DEBUG_BUFFERING)
	debugPrintf("%d: unsetStreamReadBufferSize(%d,",
			(int)process::getProcessId(),(int)pvt->_fd);
	#endif

	// refuse if bytes read into the buffer are not yet returned
	if (pvt->_readbuffer && pvt->_readbuffertail>pvt->_readbufferhead) {
		#if defined(DEBUG_READ) && defined(DEBUG_BUFFERING)
		debugPrintf("error: %d unread bytes)\n",
			(int)(pvt->_readbuffertail-pvt->_readbufferhead));
		#endif
		return false;
	}

	// clean up but don't create a new read buffer
	delete[] pvt->_readbuffer;
	pvt->_readbuffer=NULL;

	// update the read buffer pointers
	pvt->_readbufferhead=NULL;
	pvt->_readbuffertail=NULL;
	pvt->_readbufferend=NULL;
	
	// set the read method to use
	pvt->_readPtr=&filedescriptor::unBufferedRead;

	#if defined(DEBUG_READ) && defined(DEBUG_BUFFERING)
	debugPrintf(",success)\n");
	#endif
	return true;
}

bool filedescriptor::unsetStorageReadBuffer() {

	// for storage filedescriptors, we only
	// use one buffer, the write buffer

	// clean up but don't create a new read buffer
	delete[] pvt->_readbuffer;
	pvt->_readbuffer=NULL;

	// update the read buffer pointers
	pvt->_readbufferhead=NULL;
	pvt->_readbuffertail=NULL;
	pvt->_readbufferend=NULL;

	// unset the write buffer
	return unsetStorageWriteBuffer();
}

size_t filedescriptor::getReadBufferSize() {
	return (pvt->_isstream)?
			(pvt->_readbufferend-pvt->_readbuffer):
			pvt->_writeblocksize;
}

void filedescriptor::setMmapBufferingEnabled(bool enabled) {
	pvt->_writebuffermmapenabled=(enabled && memorymap::isSupported());
}

bool filedescriptor::getMmapBufferingEnabled() {
	return pvt->_writebuffermmapenabled;
}

bool filedescriptor::isCurrentBlockMmapBuffered() {
	return pvt->_writebuffermap;
}

off64_t filedescriptor::getCurrentBlockOffset() {
	return pvt->_writeblockoffset;
}

size_t filedescriptor::getBytesBuffered() {
	return (pvt->_writebuffertail && pvt->_writebuffer)?
			pvt->_writebuffertail-pvt->_writebuffer:0;
}

int32_t filedescriptor::getFileDescriptor() {
	return pvt->_fd;
}

void filedescriptor::setFileDescriptor(int32_t filedesc) {
	pvt->_fd=filedesc;
}

bool filedescriptor::setIsStream(bool isstream) {
	if (pvt->_readbuffer || pvt->_writebuffer) {
		return false;
	}
	pvt->_isstream=isstream;
	return true;
}

bool filedescriptor::getIsStream() {
	return pvt->_isstream;
}

int32_t filedescriptor::duplicate() {
	int32_t	result;
	error::clearError();

	// the C runtime ends the program on a closed descriptor
	#if defined(RUDIMENTS_HAVE__DUP)
		if (pvt->_fd==-1) {
			error::setErrorNumber(EBADF);
			return -1;
		}
	#endif

	do {
		#if defined(RUDIMENTS_HAVE__DUP)
			result=_dup(pvt->_fd);
		#elif defined(RUDIMENTS_HAVE_DUP)
			result=dup(pvt->_fd);
		#else
			#error no dup or anything like it
		#endif
	} while (result==-1 && error::getErrorNumber()==EINTR &&
					!process::getShutDownFlag());
	return result;
}

bool filedescriptor::duplicate(int32_t newfd) {
	int32_t	result;
	error::clearError();

	// the C runtime ends the program on a closed descriptor
	#if defined(RUDIMENTS_HAVE__DUP2)
		if (pvt->_fd==-1) {
			error::setErrorNumber(EBADF);
			return false;
		}
	#endif

	do {
		#if defined(RUDIMENTS_HAVE__DUP2)
			result=_dup2(pvt->_fd,newfd);
		#elif defined(RUDIMENTS_HAVE_DUP2)
			result=dup2(pvt->_fd,newfd);
		#else
			#error no dup2 or anything like it
		#endif
	} while (result==-1 && error::getErrorNumber()==EINTR &&
					!process::getShutDownFlag());
	return (result==newfd);
}

void filedescriptor::setSocketLayer(socketlayer *layer) {
	pvt->_socklr=layer;
}

socketlayer *filedescriptor::getSocketLayer() {
	return pvt->_socklr;
}

bool filedescriptor::supportsBlockingAndNonBlockingModes() {
	#if defined(RUDIMENTS_HAVE_FCNTL) && \
		defined(F_SETFL) && defined (F_GETFL)
		return true;
	#else
		return false;
	#endif
}

bool filedescriptor::setNonBlockingMode(bool usenonblockingmode) {
	#if defined(RUDIMENTS_HAVE_FCNTL) && \
		defined(F_SETFL) && defined (F_GETFL)
		if (usenonblockingmode) {
			return (fCntl(F_SETFL,
				fCntl(F_GETFL,0)|O_NONBLOCK)!=-1);
		} else {
			return (fCntl(F_SETFL,
				fCntl(F_GETFL,0)&(~O_NONBLOCK))!=-1);
		}
	#else
		return false;
	#endif
}

bool filedescriptor::getNonBlockingMode() {
	#if defined(RUDIMENTS_HAVE_FCNTL) && defined(F_GETFL)
		return (fCntl(F_GETFL,0)&O_NONBLOCK);
	#else
		return false;
	#endif
}

// Returns the size of the block device that "fd" refers to, or -1 on an error
// or if this platform can't tell.
static off64_t blockDeviceSize(int32_t fd) {
	#ifdef RUDIMENTS_HAVE_BLKGETSIZE64
	uint64_t	size=0;
	int		result;
	do {
		result=::ioctl(fd,BLKGETSIZE64,&size);
	} while (result==-1 && error::getErrorNumber()==EINTR);
	if (result!=-1) {
		return (off64_t)size;
	}
	// don't leak the errno into later results
	error::setErrorNumber(0);
	#endif
	return -1;
}

off64_t filedescriptor::setPositionRelativeToBeginning(off64_t offset) {
	return setPosition(offset,SEEK_SET);
}

off64_t filedescriptor::setPositionRelativeToCurrent(off64_t offset) {
	return setPosition(offset,SEEK_CUR);
}

off64_t filedescriptor::setPositionRelativeToEnd(off64_t offset) {
	return setPosition(offset,SEEK_END);
}

off64_t filedescriptor::setPosition(off64_t offset, int32_t whence) {

	// for stream filedescriptors, we can't set the position, just return
	// the current offset, which should always be 0
	if (pvt->_isstream) {
		return 0;
	}

	// for non-stream (storage) filedescriptors...

	// if we're not buffering then seek to the requested offset
	if (!pvt->_writeblocksize) {
		return lseek(offset,whence);
	}

	// if we are buffering, then just set the offset, the first call to
	// realignWriteBuffer() will actually position us in the file
	if (whence==SEEK_CUR) {
		offset=pvt->_offset+offset;
	} else if (whence==SEEK_END) {

		// get the type and size of the file
		file	f;
		f.setFileDescriptor(pvt->_fd);
		bool	success=f.getCurrentProperties();
		f.setFileDescriptor(-1);
		if (!success) {
			return -1;
		}
		off64_t	size=f.getSize();

		// A block device reports a size of 0, so ask the device.
		// Without a size, refuse the seek.
		if (f.isBlockDevice()) {
			size=blockDeviceSize(pvt->_fd);
			if (size<0) {
				error::setErrorNumber(EINVAL);
				return -1;
			}
		}
		offset=size+offset;
	}

	// refuse a position before the start of the file
	if (offset<0) {
		error::setErrorNumber(EINVAL);
		return -1;
	}

	pvt->_offset=offset;

	// the file moves there at the next read or write
	pvt->_seekpending=true;

	#if defined(DEBUG_BUFFERING)
	debugPrintf("%d: setPosition(%d,offset=%08llx,",
		(int)process::getProcessId(),(int)pvt->_fd,
		(unsigned long long)offset);
	#endif

	// If we have an existing pvt->_writebuffer (eg. we didn't just open the
	// file, enable buffering and immediately call setPosition()) then...
	if (pvt->_writebuffer) {

		// If the offset is inside of the current block, then
		// offset-blockoffset<blocksize.  Also, if the offset is way
		// past the current block, then offset-blockoffset>blocksize.
		// Those work naturally.
		//
		// We use a trick to handle cases where the offset is before
		// the current block though.  In that case, offset-blockoffset
		// ends up being a negative number, but since we convert it to
		// an unsigned integer, it becomes a large positive number, so
		// still we have a case where offset-blockoffset>blocksize.
		//
		// I belive that since all numbers involved are signed, there
		// should be no way for offset-blockoffset to result in a large
		// enough negative number that it wraps back around and ends
		// up < blocksize.
		if ((uint64_t)(offset-pvt->_writeblockoffset)<
					(uint64_t)pvt->_writeblocksize) {

			#if defined(DEBUG_BUFFERING)
			debugPrintf("inside current block");
			#endif

			// if we just moved around inside of the current block
			// then we need to adjust the head and read/write
			// avails (see note at end of realignWriteBuffer() for
			// why the read/write avails are different)
			pvt->_writebufferhead=pvt->_writebuffer+
						(offset-pvt->_writeblockoffset);
			pvt->_writebufferreadavail=
				(pvt->_writebufferhead<pvt->_writebuffertail)?
				pvt->_writebuffertail-pvt->_writebufferhead:0;
			pvt->_writebufferwriteavail=pvt->_writebufferend-
						pvt->_writebufferhead;

		} else {

			// Otherwise we'll fudge the read/write avail to 0
			// so that realignWriteBuffer() will get called during
			// the next read/write and figure everything out at that
			// time.
			pvt->_writebufferwriteavail=0;
			pvt->_writebufferreadavail=0;

			#if defined(DEBUG_BUFFERING)
			debugPrintf("outside current block");
			#endif
		}
	}
	#if defined(DEBUG_BUFFERING)
	else {

		// In this case, read/write avail will be 0, which will
		// trigger realignWriteBuffer() to be called during the next
		// read/write and to figure everything out at that time.
		debugPrintf("no existing write buffer");
	}

	debugPrintf(")\n");
	#endif
	return offset;
}

off64_t filedescriptor::getSize() {
	file	f;
	f.setFileDescriptor(pvt->_fd);
	bool	success=f.getCurrentProperties();
	f.setFileDescriptor(-1);
	if (!success) {
		return -1;
	}
	return f.getSize();
}

off64_t filedescriptor::getPosition() {

	// for stream filedescriptors, the position is always 0
	if (pvt->_isstream) {
		return 0;
	}

	// for storage filedescriptors...

	// if we're not buffering then we need to read the offset from the file
	if (!pvt->_writeblocksize) {
		return lseek(0,SEEK_CUR);
	}

	// if we are buffering then return the offset that we've been tracking
	return pvt->_offset;
}

off64_t filedescriptor::lseek(off64_t offset, int32_t whence) {
	off64_t	result;
	error::clearError();

	// the C runtime ends the program on a closed descriptor
	#if defined(RUDIMENTS_HAVE__LSEEKI64) || defined(RUDIMENTS_HAVE__LSEEK)
		if (fd()==-1) {
			error::setErrorNumber(EBADF);
			return -1;
		}
	#endif

	// refuse an offset that the seek call would cut
	#if !defined(RUDIMENTS_HAVE__LSEEKI64)
		#if defined(RUDIMENTS_HAVE__LSEEK)
			typedef long	seekoffset_t;
		#else
			typedef off_t	seekoffset_t;
		#endif
		if ((off64_t)(seekoffset_t)offset!=offset) {
			#ifdef EOVERFLOW
				error::setErrorNumber(EOVERFLOW);
			#else
				error::setErrorNumber(EINVAL);
			#endif
			return -1;
		}
	#endif

	do {
		#if defined(RUDIMENTS_HAVE__LSEEKI64)
			result=_lseeki64(fd(),offset,whence);
		#elif defined(RUDIMENTS_HAVE__LSEEK)
			result=_lseek(fd(),(long)offset,whence);
		#elif defined(RUDIMENTS_HAVE_LSEEK)
			result=::lseek(fd(),offset,whence);
		#else
			#error no lseek or anything like it
		#endif
	} while (result==-1 && error::getErrorNumber()==EINTR &&
					!process::getShutDownFlag());
	return result;
}

void filedescriptor::invalidateWriteBuffer() {
	pvt->_writebuffer=NULL;
	pvt->_writebufferhead=NULL;
	pvt->_writebuffertail=NULL;
	pvt->_writebufferend=NULL;
	pvt->_writebufferreadavail=0;
	pvt->_writebufferwriteavail=0;
	pvt->_writebufferdirty=false;
}

void filedescriptor::dropWriteBuffer() {

	// a stream buffer is not an image of a block
	if (pvt->_isstream) {
		return;
	}

	// Free a traditional buffer too.  If it was kept, then a seek inside
	// the block would make it current again, with the old bytes in it.
	delete pvt->_writebuffermap;
	pvt->_writebuffermap=NULL;
	delete[] pvt->_writebufferunaligned;
	pvt->_writebufferunaligned=NULL;
	invalidateWriteBuffer();
}

ssize_t filedescriptor::realignWriteBuffer(int32_t sec, int32_t usec) {

	// At this point...
	//
	// pvt->_writeblockoffset is set to the offset of the beginning of the
	// current block.  That block may or may not have been actually
	// buffered yet though.
	//
	// pvt->_offset is set to the offset that we want to read/write at,
	// which may or may not be in the current block.
	//
	// There's a lot to figure out...

	#if defined(DEBUG_BUFFERING)
	debugPrintf("%d: realignWriteBuffer(%d,current blockoffset=%08llx",
				(int)process::getProcessId(),
				(int)pvt->_fd,
				(unsigned long long)pvt->_writeblockoffset);
	#endif

	// the file can leave pvt->_offset
	pvt->_seekpending=true;

	// un-buffer the current block...
	if (pvt->_writebuffermap) {

		// if the current block is mmapped...

		#if defined(DEBUG_BUFFERING)
		debugPrintf(",current block mmapped");
		#endif

		// detach the map from the current block
		pvt->_writebuffermap->detach();

		// the write buffer pointers will be invalid here, so
		// formally invalidate them and mark the buffer clean
		pvt->_writebuffer=NULL;
		pvt->_writebufferhead=NULL;
		pvt->_writebuffertail=NULL;
		pvt->_writebufferend=NULL;
		pvt->_writebufferreadavail=0;
		pvt->_writebufferwriteavail=0;
		pvt->_writebufferdirty=false;

	} else if (pvt->_writebuffer) {

		// if the current block is traditionally-buffered...

		#if defined(DEBUG_BUFFERING)
		debugPrintf(",current block traditional...\n");
		#endif

		// flush the contents of the write buffer to storage
		if (!flushWriteBuffer(sec,usec)) {
			#if defined(DEBUG_BUFFERING)
			debugPrintf(",failed)\n");
			#endif
			// we haven't actually changed anything yet,
			// so it's safe to just return error here,
			// the operation will fail gracefully and is
			// retryable
			return RESULT_ERROR;
		}

		// At this point, the traditional write buffer
		// is empty but still exists and all of the pointers
		// to it are valid.
		//
		// The writebuffer and writebufferend pointers still
		// point to good locations.  The flush above will have
		// reset the writebuffertail and marked the buffer
		// clean.

		#if defined(DEBUG_BUFFERING)
		debugPrintf("...");
		#endif
	}

	// calculate the new block offset
	pvt->_writeblockoffset=
		pvt->_offset/pvt->_writeblocksize*pvt->_writeblocksize;

	#if defined(DEBUG_BUFFERING)
	debugPrintf(",new blockoffset=%08llx,blocksize=%llu",
			(unsigned long long)pvt->_writeblockoffset,
			(unsigned long long)pvt->_writeblocksize);
	#endif

	// If we're here, then any data that was previously buffered has been
	// un-buffered and pvt->_writeblockoffset is aligned to the new block.
	//
	// We're ready to buffer that new block.
	//
	// We would like to just mmap it, but a read or write of a mapped page
	// that lies past the end of the file raises SIGBUS.
	//
	// So we can only mmap the block if it lies wholly inside the file (or
	// block device), i.e. if it holds all pvt->_writeblocksize bytes of
	// the block.  A partial last block, an empty block at the end of the
	// file, or a block past the end of the file gets a traditional buffer,
	// so...

	bool	canmmap=false;
	bool	pastend=false;
	if (pvt->_writebuffermmapenabled) {

		// get the type and size of the file and
		// determine if we can mmap the block
		file	f;
		f.setFileDescriptor(pvt->_fd);
		bool	success=f.getCurrentProperties();
		f.setFileDescriptor(-1);
		off64_t	filesize=(success)?f.getSize():-1;
		if (filesize<0) {
			#if defined(DEBUG_BUFFERING)
			debugPrintf(",error getting file size)\n");
			#endif
			// drop the buffer, so a retry realigns it to the new block
			dropWriteBuffer();
			return RESULT_ERROR;
		}

		if (f.isBlockDevice()) {

			// A block device reports a size of 0, so ask the
			// device.  Without a size, never map.
			off64_t	devsize=blockDeviceSize(pvt->_fd);
			if (devsize<0) {
				canmmap=false;
			} else {
				// the whole block must lie inside the device
				canmmap=(pvt->_writeblockoffset<=
					devsize-(off64_t)pvt->_writeblocksize);
				pastend=(pvt->_writeblockoffset>=devsize);
			}

			#if defined(DEBUG_BUFFERING)
			if (devsize<0) {
				debugPrintf(",block device,no size");
			} else if (pastend) {
				debugPrintf(",block past end of device");
			} else if (canmmap) {
				debugPrintf(",block inside device");
			} else {
				debugPrintf(",block not inside device");
			}
			#endif

		} else {

			// the whole block must lie inside the file
			canmmap=(pvt->_writeblockoffset<=
					filesize-(off64_t)pvt->_writeblocksize);

			#if defined(DEBUG_BUFFERING)
			if (canmmap) {
				debugPrintf(",block inside file");
			} else {
				debugPrintf(",block not inside file");
			}
			#endif
		}

		#if defined(DEBUG_BUFFERING)
		if (canmmap) {
			debugPrintf(",can mmap");
		} else {
			debugPrintf(",can't mmap...\n");
		}
		#endif

	}
	#if defined(DEBUG_BUFFERING)
	else {
		debugPrintf(",mmap disabled,can't mmap...\n");
	}
	#endif


	// if we can mmap the block...
	if (canmmap) {

		// We need to know if the current buffer is an mmap, so we
		// can determine whether we need to delete it or hang on to
		// it below.  Determine that here.
		bool	previouslymmapped=pvt->_writebuffermap;

		// make sure we actually have a memorymap
		if (!pvt->_writebuffermap) {
			pvt->_writebuffermap=new memorymap();
		}

		// A map must start at a multiple of the allocation
		// granularity, so map from the multiple below the block and
		// point the buffer at the block inside the map.
		off64_t	granularity=sys::getAllocationGranularity();
		size_t	delta=(granularity>1)?
				(size_t)(pvt->_writeblockoffset%granularity):0;

		// attempt to attach the memorymap to the current block
		if (pvt->_writebuffermap->attach(
					pvt->_fd,
					pvt->_writeblockoffset-(off64_t)delta,
					pvt->_writeblocksize+delta,
					PROT_WRITE|PROT_READ,MAP_SHARED)) {

			// success...

			// if the previous buffer wasn't mmapped,
			// then delete the traditional buffer
			if (!previouslymmapped) {
				delete[] pvt->_writebufferunaligned;
				pvt->_writebufferunaligned=NULL;
			}

			// update the write buffer pointers and counts
			pvt->_writebuffer=((byte_t *)
					pvt->_writebuffermap->getData())+delta;
			pvt->_writebufferhead=pvt->_writebuffer+
					(pvt->_offset-pvt->_writeblockoffset);
			pvt->_writebuffertail=
					pvt->_writebuffer+pvt->_writeblocksize;
			pvt->_writebufferend=pvt->_writebuffertail;
			pvt->_writebufferreadavail=
					pvt->_writebuffertail-
					pvt->_writebufferhead;
			pvt->_writebufferwriteavail=
					pvt->_writebufferend-
					pvt->_writebufferhead;

			#if defined(DEBUG_BUFFERING)
			debugPrintf(",mapped %d bytes at %08llx)",
					(int)(pvt->_writeblocksize+delta),
					(unsigned long long)
					(pvt->_writeblockoffset-(off64_t)delta));
			#endif

			// return non-error
			return 0;
		}

		// delete the failed memorymap now, so that a failed lseek()
		// below can't leave both a memorymap and a traditional buffer
		delete pvt->_writebuffermap;
		pvt->_writebuffermap=NULL;

		// if the previous buffer was mmapped then we need to set
		// it NULL so a traditional buffer will be created below
		if (previouslymmapped) {
			pvt->_writebuffer=NULL;
		}

		#if defined(DEBUG_BUFFERING)
		char	*err=error::getErrorString();
		debugPrintf(",mmap failed: %s,"
			"attempting traditional buffer...\n",err);
		delete[] err;
		#endif
	}

	// if we couldn't mmap the block, either because we're in the last
	// block of the file and it's a partial block, or past the end, or
	// just because the attempt failed, then buffer this block
	// traditionally...

	// move to the beginning of the current block, unless it's past the
	// end of a block device, where the seek fails
	if (!pastend && lseek(pvt->_writeblockoffset,SEEK_SET)!=
						pvt->_writeblockoffset) {
		#if defined(DEBUG_BUFFERING)
		debugPrintf("...,error)\n");
		#endif
		// drop the buffer, so a retry realigns it to the new block
		dropWriteBuffer();
		return RESULT_ERROR;
	}

	// delete any existing memorymap, we don't want to have a memory map
	// and a traditional buffer, just one or the other
	delete pvt->_writebuffermap;
	pvt->_writebuffermap=NULL;

	// we may or may not already have a buffer, depending on too many
	// conditions to list here, but if we don't, then create one
	// (and align it to a pvt->_writeblocksize boundary)
	if (!pvt->_writebuffer) {
		allocateWriteBuffer(pvt->_writeblocksize);
	}

	// update the write buffer pointers
	pvt->_writebufferhead=pvt->_writebuffer+
				(pvt->_offset-pvt->_writeblockoffset);
	pvt->_writebuffertail=pvt->_writebuffer;
	pvt->_writebufferend=pvt->_writebuffer+pvt->_writeblocksize;

	// attempt to fill the buffer, unless the block is past the end of a
	// block device, where there is nothing to read
	// (temporarily not allowing short reads)
	ssize_t	result=0;
	if (!pastend) {
		bool	saveasr=pvt->_allowshortreads;
		pvt->_allowshortreads=false;
		result=unBufferedRead(pvt->_writebuffer,
					pvt->_writeblocksize,sec,usec);
		pvt->_allowshortreads=saveasr;

		// if an error, timeout, abort, max-read, etc.
		// occurred then return that
		if (result<0) {
			#if defined(DEBUG_BUFFERING)
			debugPrintf("...error reading: %d)\n",(int)result);
			#endif
			// drop the buffer, so a retry realigns it to the new block
			dropWriteBuffer();
			return result;
		}

		// a short read that ended in an error is an error too,
		// but a short read at the end of the data is not
		if (result<(ssize_t)pvt->_writeblocksize &&
				error::getErrorNumber() &&
				error::getErrorNumber()!=EAGAIN) {
			#if defined(DEBUG_BUFFERING)
			debugPrintf("...error reading after %d bytes)\n",
							(int)result);
			#endif
			// drop the buffer, so a retry realigns it to the new block
			#ifdef ETIMEDOUT
			if (error::getErrorNumber()==ETIMEDOUT) {
				dropWriteBuffer();
				return RESULT_TIMEOUT;
			}
			#endif
			dropWriteBuffer();
			return RESULT_ERROR;
		}
	}

	#if defined(DEBUG_BUFFERING)
	if (!result) {
		debugPrintf("...EOF");
	} else if (result!=(ssize_t)pvt->_writeblocksize) {
		debugPrintf("...short read");
	} else {
		debugPrintf("...success");
	}
	#endif

	// all went well enough...

	// Zero the rest of the buffer.  A write past the end of the file
	// then saves zeros in the gap.
	bytestring::zero(pvt->_writebuffer+result,
				pvt->_writeblocksize-result);

	// update the write buffer tail
	pvt->_writebuffertail=pvt->_writebuffer+result;

	// update the number of bytes available in the buffer
	// Note that these could be different for read/write, if this is the
	// last block of the file and it's a partial block.  After a seek past
	// the end of the file, the head is past the tail, and there is nothing
	// to read.
	pvt->_writebufferreadavail=
			(pvt->_writebufferhead<pvt->_writebuffertail)?
			pvt->_writebuffertail-pvt->_writebufferhead:0;
	pvt->_writebufferwriteavail=pvt->_writebufferend-pvt->_writebufferhead;

	#if defined(DEBUG_BUFFERING)
	debugPrintf(",read %d bytes)\n",(int)result);
	#endif

	// return non-error
	return 0;
}

ssize_t filedescriptor::write(uint16_t number) {
	if (pvt->_translatebyteorder) {
		number=convertHostToNet(number);
	}
	return highLevelWrite((const byte_t *)&number,sizeof(uint16_t));
}

ssize_t filedescriptor::write(uint32_t number) {
	if (pvt->_translatebyteorder) {
		number=convertHostToNet(number);
	}
	return highLevelWrite((const byte_t *)&number,sizeof(uint32_t));
}

ssize_t filedescriptor::write(uint64_t number) {
	if (pvt->_translatebyteorder) {
		number=convertHostToNet(number);
	}
	return highLevelWrite((const byte_t *)&number,sizeof(uint64_t));
}

ssize_t filedescriptor::write(int16_t number) {
	if (pvt->_translatebyteorder) {
		number=convertHostToNet((uint16_t)number);
	}
	return highLevelWrite((const byte_t *)&number,sizeof(int16_t));
}

ssize_t filedescriptor::write(int32_t number) {
	if (pvt->_translatebyteorder) {
		number=convertHostToNet((uint32_t)number);
	}
	return highLevelWrite((const byte_t *)&number,sizeof(int32_t));
}

ssize_t filedescriptor::write(int64_t number) {
	if (pvt->_translatebyteorder) {
		number=convertHostToNet((uint64_t)number);
	}
	return highLevelWrite((const byte_t *)&number,sizeof(int64_t));
}

ssize_t filedescriptor::write(uint16_t number, int32_t sec, int32_t usec) {
	if (pvt->_translatebyteorder) {
		number=convertHostToNet(number);
	}
	return highLevelWrite((const byte_t *)&number,
					sizeof(uint16_t),sec,usec);
}

ssize_t filedescriptor::write(uint32_t number, int32_t sec, int32_t usec) {
	if (pvt->_translatebyteorder) {
		number=convertHostToNet(number);
	}
	return highLevelWrite((const byte_t *)&number,
					sizeof(uint32_t),sec,usec);
}

ssize_t filedescriptor::write(uint64_t number, int32_t sec, int32_t usec) {
	if (pvt->_translatebyteorder) {
		number=convertHostToNet(number);
	}
	return highLevelWrite((const byte_t *)&number,
					sizeof(uint64_t),sec,usec);
}

ssize_t filedescriptor::write(int16_t number, int32_t sec, int32_t usec) {
	if (pvt->_translatebyteorder) {
		number=convertHostToNet((uint16_t)number);
	}
	return highLevelWrite((const byte_t *)&number,
					sizeof(int16_t),sec,usec);
}

ssize_t filedescriptor::write(int32_t number, int32_t sec, int32_t usec) {
	if (pvt->_translatebyteorder) {
		number=convertHostToNet((uint32_t)number);
	}
	return highLevelWrite((const byte_t *)&number,
					sizeof(int32_t),sec,usec);
}

ssize_t filedescriptor::write(int64_t number, int32_t sec, int32_t usec) {
	if (pvt->_translatebyteorder) {
		number=convertHostToNet((uint64_t)number);
	}
	return highLevelWrite((const byte_t *)&number,
					sizeof(int64_t),sec,usec);
}

ssize_t filedescriptor::read(uint16_t *buffer) {
	ssize_t	retval=highLevelRead((byte_t *)buffer,sizeof(uint16_t));
	if (pvt->_translatebyteorder) {
		*buffer=convertNetToHost(*buffer);
	}
	return retval;
}

ssize_t filedescriptor::read(uint32_t *buffer) {
	ssize_t	retval=highLevelRead((byte_t *)buffer,sizeof(uint32_t));
	if (pvt->_translatebyteorder) {
		*buffer=convertNetToHost(*buffer);
	}
	return retval;
}

ssize_t filedescriptor::read(uint64_t *buffer) {
	ssize_t	retval=highLevelRead((byte_t *)buffer,sizeof(uint64_t));
	if (pvt->_translatebyteorder) {
		*buffer=convertNetToHost(*buffer);
	}
	return retval;
}

ssize_t filedescriptor::read(int16_t *buffer) {
	ssize_t	retval=highLevelRead((byte_t *)buffer,sizeof(int16_t));
	if (pvt->_translatebyteorder) {
		*buffer=convertNetToHost((uint16_t)*buffer);
	}
	return retval;
}

ssize_t filedescriptor::read(int32_t *buffer) {
	ssize_t	retval=highLevelRead((byte_t *)buffer,sizeof(int32_t));
	if (pvt->_translatebyteorder) {
		*buffer=convertNetToHost((uint32_t)*buffer);
	}
	return retval;
}

ssize_t filedescriptor::read(int64_t *buffer) {
	ssize_t	retval=highLevelRead((byte_t *)buffer,sizeof(int64_t));
	if (pvt->_translatebyteorder) {
		*buffer=convertNetToHost((uint64_t)*buffer);
	}
	return retval;
}

ssize_t filedescriptor::read(uint16_t *buffer,
				int32_t sec, int32_t usec) {
	ssize_t	retval=highLevelRead((byte_t *)buffer,
					sizeof(uint16_t),sec,usec);
	if (pvt->_translatebyteorder) {
		*buffer=convertNetToHost(*buffer);
	}
	return retval;
}

ssize_t filedescriptor::read(uint32_t *buffer,
				int32_t sec, int32_t usec) {
	ssize_t	retval=highLevelRead((byte_t *)buffer,
					sizeof(uint32_t),sec,usec);
	if (pvt->_translatebyteorder) {
		*buffer=convertNetToHost(*buffer);
	}
	return retval;
}

ssize_t filedescriptor::read(uint64_t *buffer,
				int32_t sec, int32_t usec) {
	ssize_t	retval=highLevelRead((byte_t *)buffer,
					sizeof(uint64_t),sec,usec);
	if (pvt->_translatebyteorder) {
		*buffer=convertNetToHost(*buffer);
	}
	return retval;
}

ssize_t filedescriptor::read(int16_t *buffer,
				int32_t sec, int32_t usec) {
	ssize_t	retval=highLevelRead((byte_t *)buffer,
					sizeof(int16_t),sec,usec);
	if (pvt->_translatebyteorder) {
		*buffer=convertNetToHost((uint16_t)*buffer);
	}
	return retval;
}

ssize_t filedescriptor::read(int32_t *buffer,
				int32_t sec, int32_t usec) {
	ssize_t	retval=highLevelRead((byte_t *)buffer,
					sizeof(int32_t),sec,usec);
	if (pvt->_translatebyteorder) {
		*buffer=convertNetToHost((uint32_t)*buffer);
	}
	return retval;
}

ssize_t filedescriptor::read(int64_t *buffer,
				int32_t sec, int32_t usec) {
	ssize_t	retval=highLevelRead((byte_t *)buffer,
					sizeof(int64_t),sec,usec);
	if (pvt->_translatebyteorder) {
		*buffer=convertNetToHost((uint64_t)*buffer);
	}
	return retval;
}

bool filedescriptor::close() {

	// flush the write buffer of a storage file
	bool	flushed=true;
	int32_t	flusherr=0;
	if (!pvt->_isstream && pvt->_fd!=-1 && pvt->_writebuffer) {
		flushed=flushWriteBuffer(-1,-1);
		if (!flushed) {
			flusherr=error::getErrorNumber();
		}
	}

	// reset offsets
	pvt->_offset=0;
	pvt->_seekpending=false;
	pvt->_writeblockoffset=0;

	// empty the read buffer...
	if (pvt->_readbuffer) {

		// preserve the buffer so it can be reused if we open another
		// file, but mark it empty by setting the head and tail to the
		// beginning
		pvt->_readbufferhead=pvt->_readbuffer;
		pvt->_readbuffertail=pvt->_readbuffer;
	}

	// empty the write buffer...
	if (pvt->_isstream) {

		// preserve a stream buffer so it can be reused if we open
		// another file, but mark it empty
		if (pvt->_writebuffer) {
			pvt->_writebufferhead=pvt->_writebuffer;
			pvt->_writebuffertail=pvt->_writebuffer;
			pvt->_writebufferreadavail=0;
		}

	} else {

		// drop a storage buffer, it holds bytes of the closed file
		dropWriteBuffer();
	}

	// mark the write buffer not dirty
	pvt->_writebufferdirty=false;

	// reset the nodelay flag
	pvt->_nodelay=0;

	// close the actual file
	if (pvt->_fd!=-1) {

		// do a low level close
		int32_t	result;
		error::clearError();
		do {
			result=lowLevelClose();
		} while (result==-1 && error::getErrorNumber()==EINTR &&
						!process::getShutDownFlag());
		if (result==-1) {
			return false;
		}

		// reset the file descriptor
		setFileDescriptor(-1);
	}

	// report a failed flush
	if (!flushed) {
		error::setErrorNumber(flusherr);
		return false;
	}
	return true;
}

int32_t filedescriptor::lowLevelClose() {
	#if defined(RUDIMENTS_HAVE__CLOSE)
		return _close(pvt->_fd);
	#elif defined(RUDIMENTS_HAVE_CLOSE)
		return ::close(pvt->_fd);
	#else
		#error no close or anything like it
	#endif
}

void filedescriptor::setRetryInterruptedReads(bool retry) {
	pvt->_retryinterruptedreads=retry;
}

bool filedescriptor::getRetryInterruptedReads() {
	return pvt->_retryinterruptedreads;
}

void filedescriptor::setRetryInterruptedWrites(bool retry) {
	pvt->_retryinterruptedwrites=retry;
}

bool filedescriptor::getRetryInterruptedWrites() {
	return pvt->_retryinterruptedwrites;
}

void filedescriptor::setRetryInterruptedWaits(bool retry) {
	pvt->_retryinterruptedwaits=retry;
}

bool filedescriptor::getRetryInterruptedWaits() {
	return pvt->_retryinterruptedwaits;
}

void filedescriptor::setRetryInterruptedFcntl(bool retry) {
	pvt->_retryinterruptedfcntl=retry;
}

bool filedescriptor::getRetryInterruptedFcntl() {
	return pvt->_retryinterruptedfcntl;
}

void filedescriptor::setRetryInterruptedIoctl(bool retry) {
	pvt->_retryinterruptedioctl=retry;
}

bool filedescriptor::getRetryInterruptedIoctl() {
	return pvt->_retryinterruptedioctl;
}

void filedescriptor::setAllowShortReads(bool allow) {
	pvt->_allowshortreads=allow;
}

bool filedescriptor::getAllowShortReads() {
	return pvt->_allowshortreads;
}

void filedescriptor::setAllowShortWrites(bool allow) {
	pvt->_allowshortwrites=allow;
}

bool filedescriptor::getAllowShortWrites() {
	return pvt->_allowshortwrites;
}

ssize_t filedescriptor::highLevelRead(byte_t *buf, size_t count) {

	// degenerate cases, bail immediately
	if (!buf || !count) {
		return 0;
	}

	// limit count to max ssize_t or the return
	// value won't make sense for very large reads
	if (count>pvt->_maxssizet) {
		count=pvt->_maxssizet;
	}

	// do the actual read
	return (this->*pvt->_readPtr)(buf,count,-1,-1);
}

ssize_t filedescriptor::highLevelRead(byte_t *buf, size_t count,
						int32_t sec, int32_t usec) {

	// degenerate cases, bail immediately
	if (!buf || !count) {
		return 0;
	}

	// limit count to max ssize_t or the return
	// value won't make sense for very large reads
	if (count>pvt->_maxssizet) {
		count=pvt->_maxssizet;
	}

	// do the actual read
	return (this->*pvt->_readPtr)(buf,count,sec,usec);
}

ssize_t filedescriptor::streamBufferedRead(byte_t *buf, size_t count,
						int32_t sec, int32_t usec) {

	#if defined(DEBUG_READ) && defined(DEBUG_BUFFERING)
	debugPrintf("streamBufferedRead of %d bytes\n",(int)count);
	#endif

	// do a bufffered read...
	bool		saveasr;
	ssize_t		result;
	size_t		bytesread=0;
	size_t		bytesunread=count;
	for (;;) {

		// copy out what we can from the buffer
		size_t	bytesavailable=pvt->_readbuffertail-
						pvt->_readbufferhead;
		if (bytesavailable) {

			#if defined(DEBUG_READ) && defined(DEBUG_BUFFERING)
			debugPrintf("%d bytes in read buffer\n",
						(int)bytesavailable);
			#endif

			// calculate how many bytes to copy out
			size_t	bytestocopy=(bytesavailable<bytesunread)?
						bytesavailable:bytesunread;

			#if defined(DEBUG_READ) && defined(DEBUG_BUFFERING)
			debugPrintf("copying %d bytes out of read buffer\n",
							(int)bytestocopy);
			#endif

			// copy out those bytes
			// (use memcpy to improve performance by
			// avoiding bytestring::copy()'s NULL checks)
			memcpy(buf,pvt->_readbufferhead,bytestocopy);

			// advance various pointers
			buf+=bytestocopy;
			bytesread+=bytestocopy;
			pvt->_readbufferhead+=bytestocopy;
			bytesunread-=bytestocopy;

			// return if we've copied out
			// enough to satisfy the request
			if (bytesread==count) {
				#if defined(DEBUG_READ) && \
					 defined(DEBUG_BUFFERING)
				debugPrintf("yay, we're done reading\n");
				#endif
				return bytesread;
			}

			#if defined(DEBUG_READ) && defined(DEBUG_BUFFERING)
			debugPrintf("need to read %d more bytes\n",
							(int)bytesunread);
			#endif
		}

		// if we've emptied the buffer, then fill it again
		// FIXME: I think if we're here then we must have copied out
		// the entire buffer, and pvt->_readbufferhead will always
		// equal pvt->_readbuffertail, so this test is redundant
		if (pvt->_readbufferhead==pvt->_readbuffertail) {

			#if defined(DEBUG_READ) && defined(DEBUG_BUFFERING)
			debugPrintf("attempting to fill read buffer, "
					"reading %d bytes...\n",
						(int)(pvt->_readbufferend-
							pvt->_readbuffer));
			#endif

			// reset ptr and tail
			pvt->_readbufferhead=pvt->_readbuffer;
			pvt->_readbuffertail=pvt->_readbuffer;

			// attempt to fill the buffer
			// (temporarily allowing short reads)
			saveasr=pvt->_allowshortreads;
			pvt->_allowshortreads=true;
			result=unBufferedRead(pvt->_readbuffer,
						pvt->_readbufferend-
						pvt->_readbuffer,
						sec,usec);
			pvt->_allowshortreads=saveasr;

			// if we encountered an EOF...
			if (!result) {

				// if short reads are allowed, then just
				// return the number of bytes that we were
				// able to read prior to hitting the EOF
				if (pvt->_allowshortreads) {
					#if defined(DEBUG_READ) && \
						defined(DEBUG_BUFFERING)
					debugPrintf("EOF\n");
					#endif
					return bytesread;
				}

				#if defined(DEBUG_READ) && \
					defined(DEBUG_BUFFERING)
				debugPrintf("still need %d bytes, "
							"reading...\n",
							(int)bytesunread);
				#endif

				// don't read more than the buffer can hold
				size_t	bytestoread=pvt->_readbufferend-
							pvt->_readbuffer;
				if (bytestoread>bytesunread) {
					bytestoread=bytesunread;
				}

				// if short reads are not allowed, then
				// try again, this time not allowing further
				// short reads
				result=unBufferedRead(pvt->_readbuffer,
							bytestoread,
							sec,usec);

				// if we still got short read (I think in this
				// case, it could only have been an EOF) then
				// return the number of bytes that we were able
				// to read prior to hitting the EOF
				if (result>-1 && (size_t)result!=bytestoread) {
					#if defined(DEBUG_READ) && \
						defined(DEBUG_BUFFERING)
					debugPrintf("EOF\n");
					#endif
					pvt->_readbuffertail=
						pvt->_readbuffer+result;
					return bytesread;
				}
			}

			// if an error, timeout, abort, max-read, etc. occurred
			// during any of the above then return that
			if (result<0) {
				#if defined(DEBUG_READ) && \
					defined(DEBUG_BUFFERING)
				debugPrintf("error reading: %d...\n",
								(int)result);
				#endif
				return result;
			}

			// all went well
			pvt->_readbufferhead=pvt->_readbuffer;
			pvt->_readbuffertail=pvt->_readbuffer+result;

			#if defined(DEBUG_READ) && defined(DEBUG_BUFFERING)
			debugPrintf("read %d bytes\n",(int)result);
			#endif
		}
	}
}

ssize_t filedescriptor::storageBufferedRead(byte_t *buf, size_t count,
						int32_t sec, int32_t usec) {

	#if defined(DEBUG_READ) && defined(DEBUG_BUFFERING)
	debugPrintf("%d: storageBufferedRead(%d,attempting %d bytes...\n",
			(int)process::getProcessId(),(int)pvt->_fd,(int)count);
	#endif

	// do a bufffered read...
	ssize_t		result;
	ssize_t		bytesread=0;
	ssize_t		bytestocopy;
	for (;;) {

		if (!pvt->_writebufferreadavail) {

			// realign/fill the write buffer
			result=realignWriteBuffer(sec,usec);
			if (result) {
				// if an error, timeout, abort, max-read,
				// etc. occurred then return that
				#if defined(DEBUG_READ) && \
						defined(DEBUG_BUFFERING)
				debugPrintf("...,error: %d)\n",(int)result);
				#endif
				return result;
			}

			// bail on EOF
			// (this can occur if the file size is an exact
			// multiple of the block size)
			if (!pvt->_writebufferreadavail) {
				#if defined(DEBUG_READ) && \
					defined(DEBUG_BUFFERING)
				debugPrintf("...0 bytes available!)\n");
				#endif
				return bytesread;
			}
		}

		// calculate how many bytes to actually copy out
		bytestocopy=(pvt->_writebufferreadavail<count)?
					pvt->_writebufferreadavail:count;

		#if defined(DEBUG_READ) && defined(DEBUG_BUFFERING)
		debugPrintf("...%d bytes available,copying out %d bytes",
					(int)pvt->_writebufferreadavail,
					(int)bytestocopy);
		#endif

		// copy out those bytes
		// (use memcpy to improve performance by
		// avoiding bytestring::copy()'s NULL checks)
		memcpy(buf,pvt->_writebufferhead,bytestocopy);

		// adjust positions and counts
		pvt->_writebufferhead+=bytestocopy;
		pvt->_offset+=bytestocopy;
		bytesread+=bytestocopy;
		count-=bytestocopy;
		pvt->_writebufferreadavail-=bytestocopy;
		pvt->_writebufferwriteavail-=bytestocopy;

		// return if we've copied out enough to satisfy the request
		if (!count) {
			#if defined(DEBUG_READ) && defined(DEBUG_BUFFERING)
			debugPrintf(")\n");
			#endif
			return bytesread;
		}

		// adjust buf
		buf+=bytestocopy;

		#if defined(DEBUG_READ) && defined(DEBUG_BUFFERING)
		debugPrintf(",need to read %d more bytes",(int)count);
		#endif
	}
}

ssize_t filedescriptor::unBufferedRead(byte_t *buf, size_t count,
						int32_t sec, int32_t usec) {

	#ifdef DEBUG_READ
	debugPrintf("%d: unBufferedRead(%d,attempting %d bytes,sec=%d,usec=%d",
		(int)process::getProcessId(),(int)pvt->_fd,(int)count,sec,usec);
	#endif

	// read from the file descriptor:
	// * timing out, if necessary
	// * doing multiple individual reads, if necessary
	// * limiting individual reads to SSIZE_MAX,
	//   (or whatever maximum size is set by the socketlayer)
	// * retrying interrupted reads, if necessary

	size_t	totalread=0;
	size_t	sizetoread;
	ssize_t	actualread;
	size_t	sizemax=(pvt->_socklr)?pvt->_socklr->getSizeMax():SSIZE_MAX;
	bool	isusingnonblockingmode=getNonBlockingMode();
	while (totalread<count) {

		// limit size of individual reads
		sizetoread=count-totalread;
		if (sizetoread>sizemax) {
			sizetoread=sizemax;
		}

		// wait if necessary
		if (sec>-1 && usec>-1) {

			int32_t	waitresult=waitForNonBlockingRead(sec,usec);

			// return error or timeout
			if (waitresult<0) {
				#ifdef DEBUG_READ
				debugPrintf(",ERROR/TIMEOUT)\n");
				#endif
				// return earlier passes, if any
				if (totalread) {
					if (waitresult==RESULT_TIMEOUT) {
						#ifdef ETIMEDOUT
						error::setErrorNumber(ETIMEDOUT);
						#else
						error::setErrorNumber(EIO);
						#endif
					} else if (!error::getErrorNumber()) {
						error::setErrorNumber(EIO);
					}
					return totalread;
				}
				return waitresult;
			}
		}

		// set a pointer to the position in the buffer that we need
		// to read data into
		void	*ptr=(void *)(buf+totalread);

		// read into that position...
		error::clearError();
		if (pvt->_socklr) {
			#ifdef DEBUG_READ
			debugPrintf(",(SocketLayer)");
			#endif
			actualread=pvt->_socklr->read(ptr,sizetoread);
		} else {
			actualread=lowLevelRead(ptr,sizetoread);
		}

		#ifdef DEBUG_READ
		debugPrintf(",");
		for (int32_t i=0; i<actualread; i++) {
			debugSafePrint(((byte_t *)ptr)[i]);
		}
		debugPrintf(",%ld bytes",(long)actualread);
		if (actualread==-1) {
			char	*e=error::getErrorString();
			debugPrintf(",%s",e);
			delete[] e;
		}
		stdoutput.flush();
		#endif

		// if we didn't read the number of bytes we expected to,
		// handle that...
		if ((size_t)actualread!=sizetoread) {
			if (isusingnonblockingmode &&
				error::getErrorNumber()==EAGAIN) {
				#ifdef DEBUG_READ
				debugPrintf(",EAGAIN");
				#endif
				// if we got an EAGAIN, and we're in
				// non-blocking mode, then try again
				break;
			} else if (error::getErrorNumber()==EINTR) {
				#ifdef DEBUG_READ
				debugPrintf(",EINTR");
				#endif
				// if we got an EINTR, then we may need to
				// retry the read
				if (process::getShutDownFlag()) {
					// return earlier passes, if any
					if (totalread) {
						error::setErrorNumber(EINTR);
						return totalread;
					}
					return RESULT_ERROR;
				} else if (pvt->_retryinterruptedreads) {
					continue;
				} else {
					// a failed pass adds nothing
					if (actualread>0) {
						totalread+=actualread;
					}
					return (totalread || actualread>=0)?
						(ssize_t)totalread:RESULT_ERROR;
				}
			} else if (actualread==0 &&
					error::getErrorNumber()==0) {
				// eof condition
				#ifdef DEBUG_READ
				debugPrintf(",EOF");
				#endif
				break;
			} else if (actualread==-1) {
				// error condition
				#ifdef DEBUG_READ
				debugPrintf(",ERROR)\n");
				#endif
				// return earlier passes, if any
				if (totalread) {
					if (!error::getErrorNumber()) {
						error::setErrorNumber(EIO);
					}
					return totalread;
				}
				return RESULT_ERROR;
			}
		}

		totalread=totalread+actualread;

		// if short reads are allowed, then break out here
		if (pvt->_allowshortreads) {
			#ifdef DEBUG_READ
			debugPrintf(",SHORTREAD");
			#endif
			break;
		}
	}

	#ifdef DEBUG_READ
	debugPrintf(",%d)\n",(int)totalread);
	#endif

	// return the total number of bytes that we were able to read
	return totalread;
}

ssize_t filedescriptor::lowLevelRead(void *buf, size_t count) {
	#if defined(RUDIMENTS_HAVE__READ)
		// the C runtime ends the program on a closed descriptor
		if (pvt->_fd==-1) {
			error::setErrorNumber(EBADF);
			return -1;
		}
		return _read(pvt->_fd,buf,count);
	#elif defined(RUDIMENTS_HAVE_READ)
		return ::read(pvt->_fd,buf,count);
	#else
		#error no read or anything like it
	#endif
}

ssize_t filedescriptor::highLevelWrite(
			const byte_t *buf, size_t count) {

	// degenerate cases, bail immediately
	if (!buf || !count) {
		return 0;
	}

	// limit count to max ssize_t or the return
	// value won't make sense for very large reads
	if (count>pvt->_maxssizet) {
		count=pvt->_maxssizet;
	}

	// do the actual write
	return (this->*pvt->_writePtr)(buf,count,-1,-1);
}

ssize_t filedescriptor::highLevelWrite(
			const byte_t *buf, size_t count,
			int32_t sec, int32_t usec) {

	// degenerate cases, bail immediately
	if (!buf || !count) {
		return 0;
	}

	// limit count to max ssize_t or the return
	// value won't make sense for very large reads
	if (count>pvt->_maxssizet) {
		count=pvt->_maxssizet;
	}

	// do the actual write
	return (this->*pvt->_writePtr)(buf,count,sec,usec);
}

ssize_t filedescriptor::streamBufferedWrite(
				const byte_t *buf, size_t count,
				int32_t sec, int32_t usec) {

	#if defined(DEBUG_WRITE) && defined(DEBUG_BUFFERING)
	debugPrintf("streamBufferedWrite of %d bytes\n",(int)count);
	#endif

	// do a bufffered write...
	size_t	byteswritten=0;
	for (;;) {

		// calculate the number of bytes currently buffered
		size_t	writebuffersize=pvt->_writebuffertail-
						pvt->_writebuffer;

		// detemine the number of bytes of space remaining in the
		// buffer after the data
		size_t	writebufferspace=pvt->_writebufferend-
						pvt->_writebuffertail;

		// calculate how many bytes to copy in
		size_t	bytestocopy=count-byteswritten;
		if (bytestocopy>writebufferspace) {
			bytestocopy=writebufferspace;
		}

		#if defined(DEBUG_WRITE) && defined(DEBUG_BUFFERING)
		debugPrintf("	writebuffersize=%d\n",
						(int)writebuffersize);
		debugPrintf("	writebufferspace=%d\n",
						(int)writebufferspace);
		debugPrintf("	byteswritten=%d\n",
						(int)byteswritten);
		debugPrintf("buffering %d bytes\n",
						(int)bytestocopy);
		#endif

		// copy the data into the buffer
		// (use memcpy to improve performance by
		// avoiding bytestring::copy()'s NULL checks)
		memcpy(pvt->_writebuffertail,buf+byteswritten,bytestocopy);
		pvt->_writebuffertail+=bytestocopy;
		byteswritten+=bytestocopy;

		// return if everything fit
		if (byteswritten==count) {
			return byteswritten;
		}

		#if defined(DEBUG_BUFFERING)
		debugPrintf("auto-flush write buffer: %d bytes\n",
				(int)(writebuffersize+bytestocopy));
		#endif

		// attempt to write the contents of the buffer
		size_t	flushed=0;
		ssize_t	result=writeBufferPasses(&flushed,
						pvt->_allowshortwrites,
						sec,usec);

		// reset the buffer tail and keep going
		if (result==1) {
			pvt->_writebuffertail=pvt->_writebuffer;
			continue;
		}

		// On a short or failed write, keep only the unwritten bytes
		// from before this round.  The unwritten bytes of the caller
		// come back out of the buffer, and are not counted, so a retry
		// of the rest of the data neither repeats nor drops any bytes.
		if (flushed<writebuffersize) {
			bytestring::copyWithOverlap(pvt->_writebuffer,
						pvt->_writebuffer+flushed,
						writebuffersize-flushed);
			pvt->_writebuffertail=pvt->_writebuffer+
						writebuffersize-flushed;
			byteswritten-=bytestocopy;
		} else {
			pvt->_writebuffertail=pvt->_writebuffer;
			byteswritten-=bytestocopy-(flushed-writebuffersize);
		}

		#if defined(DEBUG_WRITE) && defined(DEBUG_BUFFERING)
		debugPrintf("short or failed auto-flush: "
				"%d bytes flushed, %d bytes accepted\n",
				(int)flushed,(int)byteswritten);
		#endif

		// return the count of the caller's bytes,
		// or the error if there were none
		if (byteswritten) {
			return byteswritten;
		}
		return (result<0)?result:0;
	}
}

ssize_t filedescriptor::storageBufferedWrite(
				const byte_t *buf, size_t count,
				int32_t sec, int32_t usec) {

	#if defined(DEBUG_WRITE) && defined(DEBUG_BUFFERING)
	debugPrintf("%d: storageBufferedWrite(%d,attempting %d bytes...\n",
			(int)process::getProcessId(),(int)pvt->_fd,(int)count);
	#endif

	// do a bufffered write...
	ssize_t		result;
	size_t		byteswritten=0;
	size_t		bytestocopy;
	for (;;) {

		if (!pvt->_writebufferwriteavail) {

			// realign/fill the write buffer
			result=realignWriteBuffer(sec,usec);
			if (result) {
				// If an error, timeout, abort, max-read, etc.
				// occurred, then return the count of the bytes
				// already copied in, or the error if there
				// were none.  _offset counts only those bytes,
				// so a retry writes the rest at the right
				// offset.
				#if defined(DEBUG_WRITE) && \
						defined(DEBUG_BUFFERING)
				debugPrintf("...,error: %d)\n",(int)result);
				#endif
				return (byteswritten)?
					(ssize_t)byteswritten:result;
			}

			// bail on out of file system space or simmilar
			if (!pvt->_writebufferwriteavail) {
				#if defined(DEBUG_WRITE) && \
					defined(DEBUG_BUFFERING)
				debugPrintf("...0 bytes available!)\n");
				#endif
				return byteswritten;
			}
		}

		// calculate how many bytes to actually copy in
		bytestocopy=(pvt->_writebufferwriteavail<count)?
					pvt->_writebufferwriteavail:count;

		#if defined(DEBUG_WRITE) && defined(DEBUG_BUFFERING)
		debugPrintf("...%d bytes available,copying in %d bytes",
					(int)pvt->_writebufferwriteavail,
					(int)bytestocopy);
		#endif

		// copy in those bytes
		// (use memcpy to improve performance by
		// avoiding bytestring::copy()'s NULL checks)
		memcpy(pvt->_writebufferhead,buf,bytestocopy);

		// advance various pointers
		pvt->_writebufferhead+=bytestocopy;
		pvt->_offset+=bytestocopy;
		byteswritten+=bytestocopy;
		count-=bytestocopy;
		pvt->_writebufferwriteavail-=bytestocopy;

		// If the buffer head catches up to the buffer tail, then
		// adjust the buffer tail.  This can happen if we're
		// appending to the last block of a file, and it was a
		// partial block.
		if (pvt->_writebufferhead>pvt->_writebuffertail) {
			pvt->_writebuffertail=pvt->_writebufferhead;
		}

		// reset the read avail
		pvt->_writebufferreadavail=pvt->_writebuffertail-
						pvt->_writebufferhead;

		// mark the buffer dirty
		pvt->_writebufferdirty=true;

		// return if we've copied in enough to satisfy the request
		if (!count) {
			#if defined(DEBUG_WRITE) && defined(DEBUG_BUFFERING)
			debugPrintf(")\n");
			#endif
			return byteswritten;
		}

		// adjust buf
		buf+=bytestocopy;

		#if defined(DEBUG_WRITE) && defined(DEBUG_BUFFERING)
		debugPrintf(",need to write %d more bytes",(int)count);
		#endif
	}
}

bool filedescriptor::flushWriteBuffer(int32_t sec, int32_t usec) {

	// FIXME: this can actually fail in various ways and really ought to
	// return the number of bytes flushed, one of the various error
	// conditions, or EOF rather than just true/false

	#if defined(DEBUG_BUFFERING)
	debugPrintf("%d: flushWriteBuffer(%d",
					(int)process::getProcessId(),
					(int)pvt->_fd);
	#endif

	// degenerate case, bail immediately
	if (!pvt->_writebuffer) {
		#if defined(DEBUG_BUFFERING)
		debugPrintf(",no write buffer,nothing to flush)\n");
		#endif
		return true;
	}

	// if this isn't a streaming filedescriptor (i.e. is a storage file
	// descriptor) and the buffer isn't dirty (i.e. hasn't had anything
	// actually written to it), or we're using a memorymap, then just reset
	// the buffer tail and mark the buffer clean
	if ((!pvt->_isstream && !pvt->_writebufferdirty) ||
					pvt->_writebuffermap) {
		#if defined(DEBUG_BUFFERING)
		debugPrintf(",write buffer clean,nothing to flush)\n");
		#endif
		pvt->_writebuffertail=pvt->_writebuffer;
		pvt->_writebufferreadavail=0;
		pvt->_writebufferdirty=false;
		return true;
	}

	// calculate how much to write
	size_t	writebuffersize=pvt->_writebuffertail-pvt->_writebuffer;
	#if defined(DEBUG_BUFFERING)
	debugPrintf(",attempting %d bytes",(int)writebuffersize);
	#endif

	// bail if nothing is pending
	if (!writebuffersize) {
		#if defined(DEBUG_BUFFERING)
		debugPrintf(",nothing to flush)\n");
		#endif
		pvt->_writebufferreadavail=0;
		pvt->_writebufferdirty=false;
		return true;
	}

	// set the position in the file to write to
	// (unless this is a streaming filedescriptor)
	// FIXME: this appears to be necessary, though I need to figure out
	// in what situations we're not just naturally at this position, as
	// we may be able to avoid doing this sometimes
	if (!pvt->_isstream) {
		#if defined(DEBUG_BUFFERING)
		debugPrintf(",current pos=%08llx,seeking to %08llx",
				(unsigned long long)lseek(0,SEEK_CUR),
				(unsigned long long)pvt->_writeblockoffset);
		#endif
		if (lseek(pvt->_writeblockoffset,SEEK_SET)!=
						pvt->_writeblockoffset) {
			#if defined(DEBUG_BUFFERING)
			debugPrintf(",lseek failed)\n");
			#endif
			return false;
		}
	}

	#if defined(DEBUG_BUFFERING)
	debugPrintf(",...\n");
	#endif

	// write the contents of the buffer
	size_t	written=0;
	ssize_t	result=writeBufferPasses(&written,false,sec,usec);

	#if defined(DEBUG_BUFFERING)
	debugPrintf("...,%d bytes,%s)\n",(int)written,
					(result==1)?"true":"false");
	#endif

	// reset the buffer tail and mark the buffer clean
	if (result==1) {
		pvt->_writebuffertail=pvt->_writebuffer;
		pvt->_writebufferreadavail=0;
		pvt->_writebufferdirty=false;
		return true;
	}

	// On a short or failed write to a stream, move the unwritten bytes to
	// the front of the buffer, so a retry sends only those bytes.  A
	// storage buffer is an image of the block at _writeblockoffset, so it
	// stays as it is, and a retry writes the whole block there again.
	if (pvt->_isstream && written) {
		bytestring::copyWithOverlap(pvt->_writebuffer,
					pvt->_writebuffer+written,
					writebuffersize-written);
		pvt->_writebuffertail-=written;
	}
	return false;
}

ssize_t filedescriptor::writeBufferPasses(size_t *written, bool onepass,
						int32_t sec, int32_t usec) {

	size_t	size=pvt->_writebuffertail-pvt->_writebuffer;
	size_t	done=0;
	ssize_t	result=1;

	// write one pass per call
	bool	saveasw=pvt->_allowshortwrites;
	pvt->_allowshortwrites=true;
	while (done<size) {
		result=unBufferedWrite(pvt->_writebuffer+done,
						size-done,sec,usec);
		if (result<=0) {
			break;
		}
		done+=result;
		if (onepass) {
			break;
		}
	}
	pvt->_allowshortwrites=saveasw;

	*written=done;
	if (done==size) {
		return 1;
	}
	return (result<0)?result:0;
}

ssize_t filedescriptor::unBufferedWrite(
				const byte_t *buf, size_t count,
				int32_t sec, int32_t usec) {

	#ifdef DEBUG_WRITE
	debugPrintf("%d: unBufferedWrite(%d,attempting %d bytes,sec=%d,usec=%d",
		(int)process::getProcessId(),(int)pvt->_fd,(int)count,sec,usec);
	#endif

	// write to the file descriptor:
	// * timing out, if necessary
	// * doing multiple individual writes, if necessary
	// * limiting individual writes to SSIZE_MAX,
	//   (or whatever maximum size is set by the socketlayer)
	// * retrying interrupted writes, if necessary

	int32_t	olderrno=error::getErrorNumber();
	pvt->_writeerrno=0;

	size_t	totalwrite=0;
	size_t	sizetowrite;
	ssize_t	actualwrite;
	size_t	sizemax=(pvt->_socklr)?pvt->_socklr->getSizeMax():SSIZE_MAX;
	bool	isusingnonblockingmode=getNonBlockingMode();
	while (totalwrite<count) {

		// limit size of individual writes
		sizetowrite=count-totalwrite;
		if (sizetowrite>sizemax) {
			sizetowrite=sizemax;
		}

		// wait if necessary
		if (sec>-1 && usec>-1) {

			int32_t	waitresult=waitForNonBlockingWrite(sec,usec);

			// return error or timeout
			if (waitresult<0) {
				#ifdef DEBUG_WRITE
				debugPrintf(",ERROR/TIMEOUT)\n");
				#endif
				// return earlier passes, if any
				if (totalwrite) {
					error::setErrorNumber(olderrno);
					return totalwrite;
				}
				return waitresult;
			}
		}

		// set a pointer to the position in the buffer that we need
		// to write data from
		const void	*ptr=
			(const void *)(buf+totalwrite);

		error::clearError();
		if (pvt->_socklr) {
			#ifdef DEBUG_WRITE
			debugPrintf(",(SocketLayer)");
			#endif
			actualwrite=pvt->_socklr->write(ptr,sizetowrite);
		} else {
			actualwrite=lowLevelWrite(ptr,sizetowrite);
		}

		#ifdef DEBUG_WRITE
		debugPrintf(",");
		for (int32_t i=0; i<actualwrite; i++) {
			debugSafePrint(((const byte_t *)(ptr))[i]);
		}
		debugPrintf(",%ld bytes",(long)actualwrite);
		if (actualwrite==-1) {
			char	*e=error::getErrorString();
			debugPrintf(",%s",e);
			delete[] e;
		}
		stdoutput.flush();
		#endif

		// if we didn't write the number of bytes we expected to,
		// handle that...
		if ((size_t)actualwrite!=sizetowrite) {
			if (isusingnonblockingmode &&
				error::getErrorNumber()==EAGAIN) {
				#ifdef DEBUG_READ
				debugPrintf(",EAGAIN");
				#endif
				// if we got an EAGAIN, and we're in
				// non-blocking mode, then try again
				pvt->_writeerrno=EAGAIN;
				break;
			} else if (error::getErrorNumber()==EINTR) {
				#ifdef DEBUG_WRITE
				debugPrintf(",EINTR");
				#endif
				// if we got an EINTR, then we may need to
				// retry the write
				if (process::getShutDownFlag()) {
					// return earlier passes, if any
					if (totalwrite) {
						pvt->_writeerrno=EINTR;
						error::setErrorNumber(olderrno);
						return totalwrite;
					}
					return RESULT_ERROR;
				} else if (pvt->_retryinterruptedwrites) {
					continue;
				} else {
					// a failed pass adds nothing
					if (actualwrite>0) {
						totalwrite+=actualwrite;
					}
					pvt->_writeerrno=EINTR;
					error::setErrorNumber(olderrno);
					return (totalwrite || actualwrite>=0)?
						(ssize_t)totalwrite:RESULT_ERROR;
				}
			} else if (actualwrite==0 &&
					error::getErrorNumber()==0) {
				// eof condition
				#ifdef DEBUG_WRITE
				debugPrintf(",EOF");
				#endif
				break;
			} else if (actualwrite==-1) {
				// error condition
				#ifdef DEBUG_WRITE
				debugPrintf(",ERROR)\n");
				#endif
				// return earlier passes, if any
				if (totalwrite) {
					pvt->_writeerrno=error::getErrorNumber();
					error::setErrorNumber(olderrno);
					return totalwrite;
				}
				return RESULT_ERROR;
			}
		}

		totalwrite=totalwrite+actualwrite;

		// if short writes are allowed, then break out here
		if (pvt->_allowshortwrites) {
			#ifdef DEBUG_WRITE
			debugPrintf(",SHORTWRITE");
			#endif
			break;
		}
	}

	#ifdef DEBUG_WRITE
	debugPrintf(",%d)\n",(int)totalwrite);
	#endif
	error::setErrorNumber(olderrno);

	// return the total number of bytes that we were able to write
	return totalwrite;
}

ssize_t filedescriptor::lowLevelWrite(const void *buf, size_t count) {
	#if defined(RUDIMENTS_HAVE__WRITE)
		// the C runtime ends the program on a closed descriptor
		if (pvt->_fd==-1) {
			error::setErrorNumber(EBADF);
			return -1;
		}
		return _write(pvt->_fd,buf,count);
	#elif defined(RUDIMENTS_HAVE_WRITE)
		return ::write(pvt->_fd,buf,count);
	#else
		#error no write or anything like it
	#endif
}

int32_t filedescriptor::waitForNonBlockingRead(
				int32_t sec, int32_t usec) {
	if (!pvt->_lstnr) {
		pvt->_lstnr=new listener();
	} else {
		pvt->_lstnr->removeAllFileDescriptors();
	}
	pvt->_lstnr->addReadFileDescriptor((filedescriptor *)this);
	return pvt->_lstnr->listen(sec,usec);
}

int32_t filedescriptor::waitForNonBlockingWrite(
				int32_t sec, int32_t usec) {
	if (!pvt->_lstnr) {
		pvt->_lstnr=new listener();
	} else {
		pvt->_lstnr->removeAllFileDescriptors();
	}
	pvt->_lstnr->addWriteFileDescriptor((filedescriptor *)this);
	return pvt->_lstnr->listen(sec,usec);
}

void filedescriptor::setTranslateByteOrder(bool translate) {
	pvt->_translatebyteorder=translate;
}

bool filedescriptor::getTranslateByteOrder() {
	return pvt->_translatebyteorder;
}

bool filedescriptor::createPipe(filedescriptor *readfd,
				filedescriptor *writefd) {
	int32_t	result;
	int	fd[2];
	error::clearError();
	do {
		#if defined(RUDIMENTS_HAVE_PIPE)
			result=pipe(fd);
		#elif defined(RUDIMENTS_HAVE__PIPE)
			result=_pipe(fd,1024,0);
		#else
			#error no pipe or anything like it
		#endif
	} while (result==-1 && error::getErrorNumber()==EINTR &&
					!process::getShutDownFlag());
	if (!result) {
		if (readfd) {
			readfd->setFileDescriptor(fd[0]);
		}
		if (writefd) {
			writefd->setFileDescriptor(fd[1]);
		}
	}
	return !result;
}

uint16_t filedescriptor::convertHostToNet(uint16_t value) {
	return htons(value);
}

uint32_t filedescriptor::convertHostToNet(uint32_t value) {
	return htonl(value);
}

uint64_t filedescriptor::convertHostToNet(uint64_t value) {
	#if defined(RUDIMENTS_HAVE_HTONLL)
		return htonll(value);
	#elif __BYTE_ORDER == __BIG_ENDIAN
		return value;
	#elif defined(RUDIMENTS_HAVE_BSWAP_64)
		return bswap_64(value);
	#elif defined(RUDIMENTS_HAVE___BSWAP64)
		return __bswap64(value);
	#elif defined(RUDIMENTS_HAVE_BSWAP64)
		return bswap64(value);
	#elif defined(RUDIMENTS_HAVE_SWAP64)
		return swap64(value);
	#elif defined(RUDIMENTS_HAVE_SWAP_INT64)
		return __swap_int64(value);
	#elif defined(RUDIMENTS_HAVE_OSSWAPHOSTTOLITTLEINT64)
		return OSSwapHostToLittleInt64(value);
	#else
		#ifdef RUDIMENTS_HAVE_LONG_LONG
			return
			(((uint64_t)convertHostToNet(
				(uint32_t)(value&0x00000000FFFFFFFFLL)))<<32)|
			((uint64_t)convertHostToNet(
				(uint32_t)((value&0xFFFFFFFF00000000LL)>>32)));
		#else
			return htonl(value);
		#endif
	#endif
}

uint16_t filedescriptor::convertNetToHost(uint16_t value) {
	return ntohs(value);
}

uint32_t filedescriptor::convertNetToHost(uint32_t value) {
	return ntohl(value);
}

uint64_t filedescriptor::convertNetToHost(uint64_t value) {
	#if defined(RUDIMENTS_HAVE_NTOHLL)
		return ntohll(value);
	#elif __BYTE_ORDER == __BIG_ENDIAN
		return value;
	#elif defined(RUDIMENTS_HAVE_BSWAP_64)
		return bswap_64(value);
	#elif defined(RUDIMENTS_HAVE___BSWAP64)
		return __bswap64(value);
	#elif defined(RUDIMENTS_HAVE_BSWAP64)
		return bswap64(value);
	#elif defined(RUDIMENTS_HAVE_SWAP64)
		return swap64(value);
	#elif defined(RUDIMENTS_HAVE_SWAP_INT64)
		return __swap_int64(value);
	#elif defined(RUDIMENTS_HAVE_OSSWAPLITTLETOHOSTINT64)
		return OSSwapLittleToHostInt64(value);
	#else
		#ifdef RUDIMENTS_HAVE_LONG_LONG
			return
			(((uint64_t)convertNetToHost(
				(uint32_t)(value&0x00000000FFFFFFFFLL)))<<32)|
			((uint64_t)convertNetToHost(
				(uint32_t)((value&0xFFFFFFFF00000000LL)>>32)));
		#else
			return ntohl(value);
		#endif
	#endif
}

uint16_t filedescriptor::convertHostToLittleEndian(uint16_t value) {
	#if __BYTE_ORDER == __LITTLE_ENDIAN
		return value;
	#else
		return (((value&0x00FF)<<8)|((value&0xFF00)>>8));
	#endif
}

uint32_t filedescriptor::convertHostToLittleEndian(uint32_t value) {
	#if __BYTE_ORDER == __LITTLE_ENDIAN
		return value;
	#else
		return (((value&0x000000FF)<<24)|
			((value&0x0000FF00)<<8)|
			((value&0x00FF0000)>>8)|
			((value&0xFF000000)>>24));
	#endif
}

uint64_t filedescriptor::convertHostToLittleEndian(uint64_t value) {
	#if __BYTE_ORDER == __LITTLE_ENDIAN
		return value;
	#else
		#ifdef RUDIMENTS_HAVE_LONG_LONG
			uint32_t	low=(uint32_t)
					(value&0x00000000FFFFFFFFLL);
			uint32_t	high=(uint32_t)
					((value&0xFFFFFFFF00000000LL)>>32);
			low=(((low&0x000000FF)<<24)|
				((low&0x0000FF00)<<8)|
				((low&0x00FF0000)>>8)|
				((low&0xFF000000)>>24));
			high=(((high&0x000000FF)<<24)|
				((high&0x0000FF00)<<8)|
				((high&0x00FF0000)>>8)|
				((high&0xFF000000)>>24));
			return (((uint64_t)high)|(((uint64_t)low)<<32));
		#else
			return convertHostToLittleEndian((uint32_t)value);
		#endif
	#endif
}

uint16_t filedescriptor::convertLittleEndianToHost(uint16_t value) {
	#if __BYTE_ORDER == __LITTLE_ENDIAN
		return value;
	#else
		return (((value&0x00FF)<<8)|((value&0xFF00)>>8));
	#endif
}

uint32_t filedescriptor::convertLittleEndianToHost(uint32_t value) {
	#if __BYTE_ORDER == __LITTLE_ENDIAN
		return value;
	#else
		return (((value&0x000000FF)<<24)|
			((value&0x0000FF00)<<8)|
			((value&0x00FF0000)>>8)|
			((value&0xFF000000)>>24));
	#endif
}

uint64_t filedescriptor::convertLittleEndianToHost(uint64_t value) {
	#if __BYTE_ORDER == __LITTLE_ENDIAN
		return value;
	#else
		#ifdef RUDIMENTS_HAVE_LONG_LONG
			uint32_t	low=(uint32_t)
					(value&0x00000000FFFFFFFFLL);
			uint32_t	high=(uint32_t)
					((value&0xFFFFFFFF00000000LL)>>32);
			low=(((low&0x000000FF)<<24)|
				((low&0x0000FF00)<<8)|
				((low&0x00FF0000)>>8)|
				((low&0xFF000000)>>24));
			high=(((high&0x000000FF)<<24)|
				((high&0x0000FF00)<<8)|
				((high&0x00FF0000)>>8)|
				((high&0xFF000000)>>24));
			return (((uint64_t)high)|(((uint64_t)low)<<32));
		#else
			return convertLittleEndianToHost((uint32_t)value);
		#endif
	#endif
}

int32_t filedescriptor::fCntl(int32_t cmd, long arg) {
	#ifdef RUDIMENTS_HAVE_FCNTL
		int32_t	result;
		error::clearError();
		do {
			result=fcntl(pvt->_fd,cmd,arg);
		} while (pvt->_retryinterruptedfcntl && result==-1 &&
					error::getErrorNumber()==EINTR &&
					!process::getShutDownFlag());
		return result;
	#else
		return -1;
	#endif
}

int32_t filedescriptor::ioCtl(int32_t cmd, void *arg) {
	#ifdef RUDIMENTS_HAVE_IOCTL
		int32_t	result;
		error::clearError();
		do {
			result=ioctl(pvt->_fd,cmd,arg);
		} while (pvt->_retryinterruptedioctl && result==-1 &&
					error::getErrorNumber()==EINTR &&
					!process::getShutDownFlag());
		return result;
	#else
		return -1;
	#endif
}

bool filedescriptor::passFileDescriptor(int32_t fd) {
	return passFileDescriptor(fd,-1,-1);
}

bool filedescriptor::passFileDescriptor(int32_t fd, int32_t sec, int32_t usec) {

#if (defined(RUDIMENTS_HAVE_MSGHDR_MSG_CONTROLLEN) && \
		defined(RUDIMENTS_HAVE_CMSGHDR)) || \
		defined(RUDIMENTS_HAVE_MSGHDR_MSG_ACCRIGHTS)

	// have to use sendmsg to pass a file descriptor. 
	// sendmsg can only send a msghdr
	struct	msghdr	messageheader;

	// these must be null for stream sockets
	messageheader.msg_name=NULL;
	messageheader.msg_namelen=0;

	#ifdef RUDIMENTS_HAVE_MSGHDR_MSG_FLAGS
	// initialize flags to 0
	messageheader.msg_flags=0;
	#endif

	// must send at least 1 iovector with 1 byte of real data
	struct iovec	iovector[1];
	iovector[0].iov_base=(RUDIMENTS_IOV_BASE_TYPE)" ";
	iovector[0].iov_len=sizeof(char);
	messageheader.msg_iov=iovector;
	messageheader.msg_iovlen=1;

	// use other parts of the msghdr structure to send the descriptor
	#ifdef RUDIMENTS_HAVE_MSGHDR_MSG_CONTROLLEN

		// new-style: the descriptor is passed in the msg_control...

		// On OS X 10.7, CMSG_LEN ultimately makes a functon call, so
		// this array must be dynamically allocated.
		byte_t	*control=new byte_t[CMSG_LEN(sizeof(int32_t))];
		messageheader.msg_control=(caddr_t)control;
		messageheader.msg_controllen=CMSG_LEN(sizeof(int32_t));

		struct cmsghdr	*cmptr=CMSG_FIRSTHDR(&messageheader);
		cmptr->cmsg_level=SOL_SOCKET;
		cmptr->cmsg_type=SCM_RIGHTS;
		cmptr->cmsg_len=CMSG_LEN(sizeof(int32_t));

		// (use memcpy to improve performance by
		// avoiding bytestring::copy()'s NULL checks)
		memcpy((int32_t *)CMSG_DATA(cmptr),&fd,sizeof(int32_t));
	#else
		// old-style: the descriptor is passed in the accrights...
		messageheader.msg_accrights=(caddr_t)&fd;
		messageheader.msg_accrightslen=sizeof(int32_t);
	#endif

	// finally, send the msghdr
	int32_t	result;
	error::clearError();
	do {
		#if defined(RUDIMENTS_HAVE_SENDMSG) || \
			defined(RUDIMENTS_HAVE_UNDEFINED_SENDMSG)
			result=sendmsg(pvt->_fd,&messageheader,0);
		#else
			#error no sendmsg or anything like it
		#endif
	} while (result==-1 && error::getErrorNumber()==EINTR &&
					pvt->_retryinterruptedwrites &&
					!process::getShutDownFlag());

	// clean up
	#ifdef RUDIMENTS_HAVE_MSGHDR_MSG_CONTROLLEN
		delete[] control;
	#endif

	return (result!=-1);

#elif defined(RUDIMENTS_HAVE_DUPLICATEHANDLE)

	// get a handle to this process
	// Apparently we can't just use GetCurrentProcess() or
	// we'll just get the pseudo-handle for our process.
	HANDLE	localprocesshandle=OpenProcess(PROCESS_DUP_HANDLE,FALSE,
						(DWORD)GetCurrentProcessId());
	if (!localprocesshandle) {
		return false;
	}

	// tell the other process to go
	if (write(true)!=sizeof(bool)) {
		return false;
	}

	// read the process id from the other side
	uint32_t	otherpid;
	if (read(&otherpid)!=sizeof(uint32_t)) {
		return false;
	}

	// get a handle to that process
	bool	success=true;
	HANDLE	otherprocesshandle=OpenProcess(PROCESS_DUP_HANDLE,
						FALSE,(DWORD)otherpid);
	if (!otherprocesshandle) {
		success=false;
	}

	// get the handle from the fd
	HANDLE	localhandle=INVALID_HANDLE_VALUE;
	if (success) {
		localhandle=(HANDLE)getHandleFromFileDescriptor(fd);
		success=(localhandle!=INVALID_HANDLE_VALUE);
	}

	// duplicate the handle
	HANDLE	otherhandle=INVALID_HANDLE_VALUE;
	if (success) {
		success=(DuplicateHandle(localprocesshandle,
						localhandle,
						otherprocesshandle,
						&otherhandle,
						0,TRUE,
						DUPLICATE_SAME_ACCESS)==TRUE);
	}

	// send otherhandle to other process
	bool	retval=(write((uint64_t)otherhandle)==sizeof(uint64_t));

	// close the other process handle
	CloseHandle(otherprocesshandle);

	// send done flag
	return retval;
#else
	RUDIMENTS_SET_ENOSYS
	return false;
#endif
}

bool filedescriptor::receiveFileDescriptor(int32_t *fd) {
	return receiveFileDescriptor(fd,-1,-1);
}

bool filedescriptor::receiveFileDescriptor(int32_t *fd,
					int32_t sec, int32_t usec) {

#if (defined(RUDIMENTS_HAVE_MSGHDR_MSG_CONTROLLEN) && \
		defined(RUDIMENTS_HAVE_CMSGHDR)) || \
		defined(RUDIMENTS_HAVE_MSGHDR_MSG_ACCRIGHTS)

	// have to use recvmsg to receive a file descriptor. 
	// recvmsg can only send a msghdr
	struct msghdr	messageheader;

	// these must be null for stream sockets
	messageheader.msg_name=NULL;
	messageheader.msg_namelen=0;

	#ifdef RUDIMENTS_HAVE_MSGHDR_MSG_FLAGS
	// initialize flags to 0
	messageheader.msg_flags=0;
	#endif

	// the process that's going to handoff it's socket will also 
	// send a single iovector with a single byte of data in it, 
	// so we'll receive that too
	struct iovec	iovector[1];
	char		ptr;
	iovector[0].iov_base=(RUDIMENTS_IOV_BASE_TYPE)&ptr;
	iovector[0].iov_len=sizeof(char);
	messageheader.msg_iov=iovector;
	messageheader.msg_iovlen=1;

	#ifdef RUDIMENTS_HAVE_MSGHDR_MSG_CONTROLLEN
		// new-style: the descriptor is passed in the msg_control...

		// On OS X 10.7, CMSG_LEN ultimately makes a functon call, so
		// this array must be dynamically allocated.
		byte_t	*control=new byte_t[CMSG_LEN(sizeof(int32_t))];
		messageheader.msg_control=(caddr_t)control;
		messageheader.msg_controllen=CMSG_LEN(sizeof(int32_t));
	#else
		// old-style: the descriptor is received in the accrights...
		int32_t	newfd;
		messageheader.msg_accrights=(caddr_t)&newfd;
		messageheader.msg_accrightslen=sizeof(int32_t);
	#endif

	// receive the msghdr
	int32_t	result;
	error::clearError();
	do {
		// wait for data to come in
		bool	oldwaits=pvt->_retryinterruptedwaits;
		pvt->_retryinterruptedwaits=pvt->_retryinterruptedreads;
		result=waitForNonBlockingRead(sec,usec);
		pvt->_retryinterruptedwaits=oldwaits;
		if (result==RESULT_TIMEOUT) {
			#ifdef RUDIMENTS_HAVE_MSGHDR_MSG_CONTROLLEN
				delete[] control;
			#endif
			return false;
		}
		if (result>-1) {
			#if defined(RUDIMENTS_HAVE_RECVMSG) || \
				defined(RUDIMENTS_HAVE_UNDEFINED_RECVMSG)
				result=recvmsg(pvt->_fd,&messageheader,0);
			#else
				#error no recvmsg or anything like it
			#endif
		}
	} while (result==-1 && error::getErrorNumber()==EINTR &&
					pvt->_retryinterruptedreads &&
					!process::getShutDownFlag());
	if (result==-1) {
		#ifdef RUDIMENTS_HAVE_MSGHDR_MSG_CONTROLLEN
			delete[] control;
		#endif
		return false;
	}


	// if we got valid data, set the passed-in descriptor to the 
	// descriptor we received and return success
	#ifdef RUDIMENTS_HAVE_MSGHDR_MSG_CONTROLLEN

		struct cmsghdr  *cmptr=CMSG_FIRSTHDR(&messageheader);
		if (cmptr && cmptr->cmsg_len==CMSG_LEN(sizeof(int32_t)) &&
				cmptr->cmsg_level==SOL_SOCKET &&
				cmptr->cmsg_type==SCM_RIGHTS) {

			// (use memcpy to improve performance by
			// avoiding bytestring::copy()'s NULL checks)
			memcpy(fd,(int32_t *)CMSG_DATA(cmptr),sizeof(int32_t));

			delete[] control;
			return true;
		}
		#ifdef DEBUG_PASSFD
		else {

			// if we got bad data, be specific about what was
			// wrong, this will help debug problems with different
			// platforms
			if (!cmptr) {
				debugPrintf("%d: ",
						(int)process::getProcessId());
				debugPrintf("null cmptr\n");
			} else {
				if (cmptr->cmsg_level!=SOL_SOCKET) {
					debugPrintf("%d: ",
						(int)process::getProcessId());
					debugPrintf("got cmsg_level=%ld",
						(long)(cmptr->cmsg_level));
					debugPrintf(" instead of %ld",
						(long)(SOL_SOCKET));
					debugPrintf("\n");
				}
				if (cmptr->cmsg_type!=SCM_RIGHTS) {
					debugPrintf("%d: ",
						(int)process::getProcessId());
					debugPrintf("got cmsg_type=%ld",
						(long)(cmptr->cmsg_type));
					debugPrintf(" instead of %ld",
						(long)(SCM_RIGHTS));
					debugPrintf("\n");
				}
			}
		}
		#endif

		delete[] control;
	#else
		if (messageheader.msg_accrightslen==sizeof(int32_t)) {
			*fd=newfd;
			return true;
		}
	#endif

	// if we're here then we must have received some bad data
	return false;

#elif defined(RUDIMENTS_HAVE_DUPLICATEHANDLE)

	// wait for the other process to tell us to go
	bool	go;
	if (read(&go)!=sizeof(bool)) {
		return false;
	}

	// send our process id
	uint32_t	pid=process::getProcessId();
	if (write(pid)!=sizeof(uint32_t)) {
		return false;
	}

	// get the handle from the other process
	uint64_t	handle;
	if (read(&handle)!=sizeof(uint64_t)) {
		return false;
	}

	// get file descriptor from handle
	if ((HANDLE)handle!=INVALID_HANDLE_VALUE) {
		*fd=_open_osfhandle((long)handle,0);
		return true;
	}
	return false;
#else
	RUDIMENTS_SET_ENOSYS
	return false;
#endif
}

bool filedescriptor::supportsPassAndReceiveFileDescriptor() {

        // not supported on Cygwin, Linux < 2.2, syllable, IRIX, HP-UX,
        // mac os 10.0, FreeBSD, NetBSD, or OpenBSD
        char    *os=sys::getOperatingSystemName();
        char    *rel=sys::getOperatingSystemRelease();
        double  ver=charstring::convertToFloat(rel);
	delete[] rel;
	bool	supported=!(
			!charstring::compare(os,"CYGWIN",6) ||
			(!charstring::compare(os,"Linux",5) && ver<2.2) ||
			!charstring::compare(os,"syllable",8) ||
			!charstring::compare(os,"IRIX",4) ||
			!charstring::compare(os,"HP-UX",5) ||
               		(!charstring::compare(os,"Darwin",6) && ver<1.4) ||
               		!charstring::compare(os,"FreeBSD",7) ||
               		!charstring::compare(os,"NetBSD",6) ||
               		!charstring::compare(os,"OpenBSD",7)
			);
	delete[] os;
	return supported;
}

bool filedescriptor::passSocket(int32_t sock) {
	return passSocket(sock,-1,-1);
}

bool filedescriptor::passSocket(int32_t sock, int32_t sec, int32_t usec) {

#if defined(RUDIMENTS_HAVE_WSADUPLICATESOCKET)

	// tell the other process to go
	if (write(true)!=sizeof(bool)) {
		return false;
	}

	// read the process id from the other side
	uint32_t	otherpid;
	if (read(&otherpid)!=sizeof(uint32_t)) {
		return false;
	}

	// duplicate the socket
	WSAPROTOCOL_INFO	wpinfo;
	if (WSADuplicateSocket((SOCKET)sock,otherpid,&wpinfo)) {
		return false;
	}

	// write the wsaprotocol_info to the other side
	if (write((void *)&wpinfo,sizeof(wpinfo))!=sizeof(wpinfo)) {
		return false;
	}

	// get result from the other process
	bool	result;
	if (read(&result)!=sizeof(bool)) {
		return false;
	}
	return result;
#else
	return passFileDescriptor(sock);
#endif
}

bool filedescriptor::receiveSocket(int32_t *sock) {
	return receiveSocket(sock,-1,-1);
}

bool filedescriptor::receiveSocket(int32_t *sock, int32_t sec, int32_t usec) {

#if defined(RUDIMENTS_HAVE_WSADUPLICATESOCKET)

	// wait for the other process to tell us to go
	bool	go;
	if (read(&go)!=sizeof(bool)) {
		return false;
	}

	// send our process id
	uint32_t	pid=process::getProcessId();
	if (write(pid)!=sizeof(uint32_t)) {
		return false;
	}

	// read a wsaprotocol_info from the other side
	WSAPROTOCOL_INFO	wpinfo;
	if (read((void *)&wpinfo,sizeof(wpinfo))!=sizeof(wpinfo)) {
		return false;
	}

	// create the socket
	*sock=WSASocket(AF_INET,SOCK_STREAM,IPPROTO_TCP,
					&wpinfo,0,WSA_FLAG_OVERLAPPED);
	bool	result=(*sock!=INVALID_SOCKET);

	// tell the other process how it went
	if (write(result)!=sizeof(bool)) {
		return false;
	}
	return result;
#else
	return receiveFileDescriptor(sock);
#endif
}

bool filedescriptor::supportsPassAndReceiveSocket() {
	// so far, any platform that supports passing file
	// descriptors also supports passing sockets
	return supportsPassAndReceiveFileDescriptor();
}

bool filedescriptor::setNaglesAlgorithmEnabled(bool enabled) {
	pvt->_nodelay=(enabled)?0:1;
#ifdef TCP_NODELAY
	return setSockOpt(IPPROTO_TCP,TCP_NODELAY,
			(RUDIMENTS_SETSOCKOPT_OPTVAL_TYPE)&(pvt->_nodelay),
			(socklen_t)sizeof(int))!=-1;
#else
	RUDIMENTS_SET_ENOSYS
	return false;
#endif
}

bool filedescriptor::getNaglesAlgorithmEnabled() {
	return pvt->_nodelay;
}

bool filedescriptor::getSocketWriteBufferSize(int32_t *size) {
	socklen_t	intsize=sizeof(int);
	return getSockOpt(SOL_SOCKET,SO_SNDBUF,
				(RUDIMENTS_GETSOCKOPT_OPTVAL_TYPE)size,
				&intsize)!=-1;
}

bool filedescriptor::setSocketWriteBufferSize(int32_t size) {
	return setSockOpt(SOL_SOCKET,SO_SNDBUF,
				(RUDIMENTS_SETSOCKOPT_OPTVAL_TYPE)&size,
				(socklen_t)sizeof(int))!=-1;
}

bool filedescriptor::getSocketReadBufferSize(int32_t *size) {
	socklen_t	intsize=sizeof(int);
	return getSockOpt(SOL_SOCKET,SO_RCVBUF,
				(RUDIMENTS_GETSOCKOPT_OPTVAL_TYPE)size,
				&intsize)!=-1;
}

bool filedescriptor::setSocketReadBufferSize(int32_t size) {
	return setSockOpt(SOL_SOCKET,SO_RCVBUF,
				(RUDIMENTS_SETSOCKOPT_OPTVAL_TYPE)&size,
				(socklen_t)sizeof(int))!=-1;
}

bool filedescriptor::disableIPv4() {
#ifdef IPV6_V6ONLY
	int32_t	no=0;
	return setSockOpt(IPPROTO_IPV6,IPV6_V6ONLY,
				(void *)&no,
				(socklen_t)sizeof(int32_t))!=-1;
#else
	RUDIMENTS_SET_ENOSYS
	return false;
#endif
}

bool filedescriptor::enableIPv4() {
#ifdef IPV6_V6ONLY
	int32_t	yes=1;
	return setSockOpt(IPPROTO_IPV6,IPV6_V6ONLY,
				(void *)&yes,
				(socklen_t)sizeof(int32_t))!=-1;
#else
	RUDIMENTS_SET_ENOSYS
	return false;
#endif
}

const char *filedescriptor::getType() {
	return pvt->_type;
}

char *filedescriptor::getPeerAddress() {

	// initialize a socket address structure
	struct sockaddr_in		clientsin;
	RUDIMENTS_SOCKLEN_OR_SIZE_T	size=sizeof(clientsin);
	bytestring::zero(&clientsin,sizeof(clientsin));

	// get the peer address
	int32_t	result;
	error::clearError();
	do {
		#if defined(RUDIMENTS_HAVE_GETPEERNAME) || \
			defined(RUDIMENTS_HAVE_UNDEFINED_GETPEERNAME)
			result=getpeername(pvt->_fd,
						(struct sockaddr *)&clientsin,
						&size);
		#else
			#error no getpeername or anything like it
		#endif
	} while (result==-1 && error::getErrorNumber()==EINTR &&
					!process::getShutDownFlag());

	// if getpeername was successful and the peer was an inet socket,
	// convert the address to a string and return a copy of it,
	// otherwise return NULL
	if (result!=-1 && ((struct sockaddr *)&clientsin)->sa_family==AF_INET) {
		return charstring::duplicate(inet_ntoa(clientsin.sin_addr));
	}
	return NULL;
}

int32_t filedescriptor::getSockOpt(int32_t level, int32_t optname,
				void *optval, socklen_t *optlen) {
	int32_t	result;
	RUDIMENTS_SOCKLEN_OR_SIZE_T	tempoptlen;
	if (optlen) {
		tempoptlen=*optlen;
	}
	error::clearError();
	do {
		#if defined(RUDIMENTS_HAVE_GETSOCKOPT) || \
			defined(RUDIMENTS_HAVE_UNDEFINED_GETSOCKOPT)
			result=getsockopt(pvt->_fd,level,optname,
				(RUDIMENTS_GETSOCKOPT_OPTVAL_TYPE)optval,
				&tempoptlen);
		#else
			#error no getsockopt or anything like it
		#endif
	} while (result==-1 && error::getErrorNumber()==EINTR &&
					!process::getShutDownFlag());
	if (optlen) {
		*optlen=tempoptlen;
	}
	return result;
}

int32_t filedescriptor::setSockOpt(int32_t level, int32_t optname,
				const void *optval, socklen_t optlen) {
	int32_t	result;
	error::clearError();
	do {
		#if defined(RUDIMENTS_HAVE_SETSOCKOPT) || \
			defined(RUDIMENTS_HAVE_UNDEFINED_SETSOCKOPT)
			result=setsockopt(pvt->_fd,level,optname,
				(RUDIMENTS_SETSOCKOPT_OPTVAL_TYPE)optval,
				optlen);
		#else
			#error no setsockopt or anything like it
		#endif
	} while (result==-1 && error::getErrorNumber()==EINTR &&
					!process::getShutDownFlag());
	return result;
}

const char *filedescriptor::type() {
	return pvt->_type;
}

void filedescriptor::type(const char *tp) {
	pvt->_type=tp;
}

int32_t filedescriptor::fd() {
	return pvt->_fd;
}

void filedescriptor::fd(int32_t filedes) {
	setFileDescriptor(filedes);
}

socketlayer *filedescriptor::socklr() {
	return pvt->_socklr;
}

bool filedescriptor::setCloseOnExec(bool close) {
	#if defined(RUDIMENTS_HAVE_FD_CLOEXEC)
		return !fCntl(F_SETFD,
				(close)?
				fCntl(F_GETFD,FD_CLOEXEC)|FD_CLOEXEC:
				fCntl(F_GETFD,FD_CLOEXEC)&(~FD_CLOEXEC));
	#elif defined(RUDIMENTS_HAVE_HANDLE_FLAG_INHERIT)
		return SetHandleInformation(
				(HANDLE)getHandleFromFileDescriptor(pvt->_fd),
				HANDLE_FLAG_INHERIT,
				(close)?0:HANDLE_FLAG_INHERIT)!=0;
	#else
		#error no FD_CLOEXEC or anything like it
	#endif
}

bool filedescriptor::getCloseOnExec() {
	#if defined(RUDIMENTS_HAVE_FD_CLOEXEC)
		return fCntl(F_GETFD,FD_CLOEXEC);
	#elif defined(RUDIMENTS_HAVE_HANDLE_FLAG_INHERIT)
		DWORD	inherit;
		if (GetHandleInformation(
				(HANDLE)getHandleFromFileDescriptor(pvt->_fd),
				&inherit)) {
			return (bool)(inherit&HANDLE_FLAG_INHERIT);
		}
		return false;
	#else
		#error no FD_CLOEXEC or anything like it
	#endif
}

ssize_t filedescriptor::printfDelegate(const char *format, va_list *argp) {

	int32_t	olderr=error::getErrorNumber();

	// write the formatted data to a buffer
	char	*buffer=NULL;
	#ifdef RUDIMENTS_HAVE_VASPRINTF
		ssize_t	size=vasprintf(&buffer,format,*argp);
		if (size<0) {
			buffer=NULL;
		}
	#else
		ssize_t	size=charstring::printf(&buffer,format,argp);
	#endif

	// write the buffer to the file descriptor
	size=(size<0)?RESULT_ERROR:printfWrite(buffer,size,olderr);

	// clean up
	#ifdef RUDIMENTS_HAVE_VASPRINTF
		free(buffer);
	#else
		delete[] buffer;
	#endif

	return size;
}

ssize_t filedescriptor::printfWrite(const char *buffer, ssize_t size,
							int32_t olderr) {

	// Use write(), even without a write buffer, so that the socket
	// layer and any lowLevelWrite() override see the data.
	pvt->_writeerrno=0;
	ssize_t	result=write(buffer,size);
	if (result==size) {
		error::setErrorNumber(olderr);
		return size;
	}

	// An unbuffered write that ends early on EAGAIN or
	// EINTR restores the old errno.  So set EAGAIN or
	// EINTR here.
	if (pvt->_writeerrno) {
		error::setErrorNumber(pvt->_writeerrno);
	}
	return (result<0)?result:RESULT_ERROR;
}

// Converts "size" wide characters at "buffer" to the character set of the
// current locale, one null-separated run at a time, because %ls stops at a
// null.  "buffer[size]" must be a null.  Sets "converted" to a new buffer
// that the caller must delete[].  Returns the number of bytes, or -1 on an
// error.
static ssize_t wideToLocale(const wchar_t *buffer, size_t size,
							char **converted) {

	*converted=NULL;
	const wchar_t	*end=buffer+size;

	// measure the runs, plus a null after each one
	size_t	total=0;
	const wchar_t	*run=buffer;
	for (;;) {
		// Some compilers throw a warning if they see "printf(NULL..."
		// at all.  Using *converted here works around that.
		ssize_t	mbsize=charstring::printf(*converted,0,"%ls",run);
		if (mbsize<0) {
			return -1;
		}
		if ((size_t)mbsize>=(((size_t)-1)>>1)-total) {
			#ifdef EOVERFLOW
			error::setErrorNumber(EOVERFLOW);
			#endif
			return -1;
		}
		total+=mbsize+1;
		run+=wcharstring::getLength(run);
		if (run>=end) {
			break;
		}
		run++;
	}

	// convert the runs, separated by nulls
	char	*buf=new char[total];
	char	*pos=buf;
	run=buffer;
	for (;;) {
		size_t	remain=total-(pos-buf);
		ssize_t	mbsize=charstring::printf(pos,remain,"%ls",run);
		if (mbsize<0 || (size_t)mbsize>=remain) {
			delete[] buf;
			return -1;
		}
		pos+=mbsize+1;
		run+=wcharstring::getLength(run);
		if (run>=end) {
			break;
		}
		run++;
	}

	*converted=buf;
	return total-1;
}

ssize_t filedescriptor::printfDelegate(const wchar_t *format, va_list *argp) {

	// Don't be tempted to use fdopen() and vfwprintf() here.  The first
	// write fixes the orientation of a stream, wide or narrow.  So each
	// call needs a new stream, and has to close it, and fclose() closes the
	// descriptor too.  If the FILE descriptor is set to -1 first, then
	// glibc leaks the wide buffer.  That is about 16 KB per call.  An
	// fclose() of a dup() of the descriptor releases all fcntl() record
	// locks of the process on the file.  After a failed fflush(), that
	// fclose() also writes the buffered data a second time.  So, format to
	// memory and print that.

	int32_t	olderr=error::getErrorNumber();

	// write the formatted data to a buffer
	wchar_t	*buffer=NULL;
	ssize_t	size=wcharstring::printf(&buffer,format,argp);
	if (size<0) {
		delete[] buffer;
		return RESULT_ERROR;
	}

	// To emulate what vfwprintf() does, the buffer needs to be converted
	// to the character set specified by the current locale, before being
	// written out.  There are various options for doing this, but 
	// unfortunately none of them give the exact same results as vfwprintf()
	// on all platforms.  Eg. they don't transliterate characters or return
	// ?'s for unconvertable characters.
	//
	// My charstring::duplicate() method currently only converts to ascii,
	// rather than to proper multibyte sequences, so I can't really use it
	// at the moment, but I'll save the code just in case.
	//
	// Using printf(const char *format,...) at least gives results that are
	// consistent with calling printf(const char *format) directly, if not
	// vfwprintf(), so we'll go with that for now.
	#if 0
	// convert the buffer to the current locale
	// and write it to the file descriptor
	char	*convertedbuffer=charstring::duplicate(buffer,(size_t)size,'?');
	size=write(convertedbuffer);
	delete[] convertedbuffer;
	#else
	// convert the buffer to the current locale
	// and write it to the file descriptor
	char	*converted=NULL;
	size=wideToLocale(buffer,size,&converted);
	size=(size<0)?RESULT_ERROR:printfWrite(converted,size,olderr);
	delete[] converted;
	#endif

	// clean up
	delete[] buffer;

	return size;
}

ssize_t filedescriptor::printfUcs2Delegate(const ucs2_t *format,
							va_list *argp) {

	int32_t	olderr=error::getErrorNumber();

	// write the formatted data to a buffer
	ucs2_t	*buffer=NULL;
	ssize_t	size=ucs2charstring::printf(&buffer,format,argp);
	if (size<=0) {
		delete[] buffer;
		if (size<0) {
			return RESULT_ERROR;
		}
		error::setErrorNumber(olderr);
		return 0;
	}

	// My charstring::duplicate() method currently only converts to ascii,
	// rather than to proper multibyte sequences, so I can't really use it
	// at the moment, but I'll save the code just in case.
	#if 0
	// convert the buffer to the current locale
	// and write it to the file descriptor
	char	*convertedbuffer=charstring::duplicate(buffer,(size_t)size,'?');
	size=write(convertedbuffer);
	delete[] convertedbuffer;
	#else
	// convert the buffer to the current locale
	// and write it to the file descriptor
	// (ucs2 printf is only supported on windows, where wchar_t is ucs2)
	char	*converted=NULL;
	size=wideToLocale((const wchar_t *)buffer,size,&converted);
	size=(size<0)?RESULT_ERROR:printfWrite(converted,size,olderr);
	delete[] converted;
	#endif

	// clean up
	delete[] buffer;

	// formatting clears errno, so restore it on success
	if (size>=0) {
		error::setErrorNumber(olderr);
	}

	return size;
}

#if defined(_WIN32) && defined(RUDIMENTS_HAVE_LONG_LONG)
static void invalidParameterHandler(const wchar_t *expression,
					const wchar_t *function,
					const wchar_t *file,
					unsigned int line,
					uintptr_t preserved) {
	// don't do anything
}
#endif

void *filedescriptor::getHandleFromFileDescriptor(int32_t fd) {
	#if defined(_WIN32)
		#if defined(RUDIMENTS_HAVE_LONG_LONG)
		if (fd<0) {
			return INVALID_HANDLE_VALUE;
		}
		_invalid_parameter_handler	oldiph=
			_set_invalid_parameter_handler(invalidParameterHandler);
		intptr_t	handle=_get_osfhandle(fd);
		_set_invalid_parameter_handler(oldiph);
		return (void *)handle;
		#else
		// this is dangerous, and can crash if fd is invalid,
		// but I'm not sure what else to do
		return (void *)_get_osfhandle(fd);
		#endif
	#else
		return NULL;
	#endif
}
