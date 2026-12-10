// Copyright (c) David Muse
// See the COPYING file for more information

#define HTTP_MODULE_NAME cgitest
#define HTTP_MODULE_CGI

#include <rudiments/httpserverapi.h>
#include <rudiments/urlhttprequest.h>
#include <rudiments/httpresponse.h>
#include <rudiments/httpserverapimain.h>
#include <rudiments/stdio.h>
#ifdef _WIN32
	#include <windows.h>
	#include <malloc.h>
#endif

#ifdef _WIN32
// Counts the busy blocks in the heap that the program and the dll share.
// Returns false if the heap walk fails.
static bool countHeapBlocks(uint64_t *count) {
	HANDLE			heap=(HANDLE)_get_heap_handle();
	PROCESS_HEAP_ENTRY	entry;
	entry.lpData=NULL;
	*count=0;
	HeapLock(heap);
	while (HeapWalk(heap,&entry)) {
		if (entry.wFlags&PROCESS_HEAP_ENTRY_BUSY) {
			(*count)++;
		}
	}
	bool	result=(GetLastError()==ERROR_NO_MORE_ITEMS);
	HeapUnlock(heap);
	return result;
}

static bool		heapcheck=false;
static uint64_t		heapblocks=0;
#endif

static bool httpModuleInit(httpserverapi *sapi) {
#ifdef _WIN32
	// Windows has no valgrind.  If HEAPCHECK is set, count the heap blocks
	// here and in httpModuleExit(), and print the difference.  A warm-up
	// request makes the one-time allocations first, so they are not
	// counted.  The warm-up would read a POST body, so it runs only when
	// HEAPCHECK is set.
	heapcheck=(sapi->getEnvironmentVariable("HEAPCHECK")!=NULL);
	if (heapcheck) {
		{
			urlhttprequest	req(sapi);
		}

		// warm up file reads
		{
			file	wf;
			char	wb[64];
			if (wf.open("cgi-file.txt",O_RDONLY|O_BINARY)) {
				wf.read(wb,sizeof(wb));
			}
		}

		// The count misses the dll's allocations unless the dll uses
		// this heap too, so check that one allocation in the dll adds
		// one block.  If anything fails, print no count.
		uint64_t	before=0;
		uint64_t	after=0;
		heapcheck=countHeapBlocks(&before);
		char	*dllblock=charstring::duplicate("x");
		heapcheck=countHeapBlocks(&after) &&
				heapcheck && after==before+1;
		delete[] dllblock;
		heapcheck=countHeapBlocks(&heapblocks) && heapcheck;
	}
#endif
	return true;
}

static bool httpModuleMain(httpserverapi *sapi) {

	urlhttprequest	req(sapi);
	httpresponse	resp(sapi);


	// set a skin variable to its own stored name and value
	const char	*repeatval=req.getSkinVariable("repeatvar");
	if (repeatval) {
		const char * const *skinvars=req.getSkinVariables();
		for (uint64_t i=0; skinvars[i]; i++) {
			if (!charstring::compare(skinvars[i],"repeatvar")) {
				req.setSkinVariable(skinvars[i],repeatval);
				break;
			}
		}
	}


	// convenience methods

	// send an http header
	resp.writeTextPlainHeaderBlock();

	// access checks
	if (req.getSkinVariable("accesschecks")) {
		stdoutput.printf("isMethodAllowed=%d\n",req.isMethodAllowed());
		stdoutput.printf("isIpAllowed=%d\n",req.isIpAllowed());
		stdoutput.printf("isRefererAllowed=%d\n",
						req.isRefererAllowed());
	}

	req.writeVariables();



	// file ouptut
	stdoutput.printf("File Output:\n");
	file	f;
	if (f.open("cgi-file.txt",O_RDONLY|O_BINARY)) {
		ssize_t	size=resp.write(&f);
		stdoutput.printf("fileoutput=%lld\n",(int64_t)size);
	}
	file	f1024;
	if (f1024.open("cgi-file1024.txt",O_RDONLY|O_BINARY)) {
		ssize_t	size=resp.write(&f1024);
		stdoutput.printf("fileoutput1024=%lld\n",(int64_t)size);
	}



	// parameter methods

	// get a specific parameter
	stdoutput.printf("\n");
	stdoutput.printf("Specific Parameter:\n");
	stdoutput.printf("	var1=%s\n",req.getParameter("var1"));
	stdoutput.printf("	var1=");
	resp.write(req.getParameter("var1"));
	stdoutput.printf("\n\n");

	// all parameters as a get string:
	const char	*exceptions[]={"var1",NULL};
	stringbuffer	*container=new stringbuffer();

	req.getParametersAsGetString(container,NULL);
	stdoutput.printf("Get string: \n%s\n\n",container->getString());
	delete container;

	container=new stringbuffer();
	req.getParametersAsGetString(container,exceptions);
	stdoutput.printf("Get string (without var1): \n%s\n\n",container->getString());
	delete container;

	// all parameters as hidden variables
	container=new stringbuffer();
	req.getParametersAsHiddenVariables(container,NULL);
	stdoutput.printf("Hidden vars: \n%s\n\n",container->getString());
	delete container;

	container=new stringbuffer();
	req.getParametersAsHiddenVariables(container,exceptions);
	stdoutput.printf("Hidden vars (without var1): \n%s\n\n",container->getString());
	delete container;

	// list all parameters
	stdoutput.printf("All Parameters: %d\n",req.getParameterCount());
	const char * const *vars=req.getParameterVariables();
	const char * const *vals=req.getParameterValues();
	int	index=0;
	while (vars[index]) {
		stdoutput.printf("	%s=%s\n",vars[index],vals[index]);
		index++;
	}
	stdoutput.printf("\n");

	// new parameter
	req.setParameter("newentry","newvalue");
	stdoutput.printf("New Parameter: %s\n\n",req.getParameter("newentry"));
	req.setParameter("newentry","newervalue");
	stdoutput.printf("Changed Parameter: %s\n\n",req.getParameter("newentry"));



	// cookie entry methods

	// get a specific cookie entry
	stdoutput.printf("Specific Cookie:\n");
	stdoutput.printf("	cookie=%s\n",req.getCookie("cookievar1"));
	stdoutput.printf("	cookie=");
	resp.write(req.getCookie("cookievar1"));
	stdoutput.printf("\n\n");

	// list all cookie entries
	stdoutput.printf("All Cookies: %d\n",req.getCookieCount());
	vars=req.getCookieVariables();
	vals=req.getCookieValues();
	index=0;
	while (vars[index]) {
		stdoutput.printf("	%s=%s\n",vars[index],vals[index]);
		index++;
	}
	stdoutput.printf("\n");

	// new cookie entry
	req.setCookie("newentry","newvalue");
	stdoutput.printf("New Cookie: %s\n\n",req.getCookie("newentry"));
	req.setCookie("newentry","newervalue");
	stdoutput.printf("Changed Cookie: %s\n\n",req.getCookie("newentry"));



	// file entry methods

	// get a specific file entry
	stdoutput.printf("Specific File Parameter:\n");
	stdoutput.printf("	     file=%s\n",req.getFileParameterFileName("file"));
	stdoutput.printf("	temp file=%s\n",req.getFileParameterTempFileName("file"));
	stdoutput.printf("	mime type=%s\n\n",req.getFileParameterMimeType("file"));

	stdoutput.printf("Count of File Parameters: %d\n",req.getFileCount());

	// new file entry
	req.setFileParameter("newfile","filename","tempfilename","text/html");
	stdoutput.printf("	     file=%s\n",req.getFileParameterFileName("newfile"));
	stdoutput.printf("	temp file=%s\n",req.getFileParameterTempFileName("newfile"));
	stdoutput.printf("	mime type=%s\n",req.getFileParameterMimeType("newfile"));
	stdoutput.printf("Count of File Parameters: %d\n",req.getFileCount());
	stdoutput.printf("\n");



	// a second request on the same server api
	if (!charstring::compare(req.getEnvironmentVariable("PATH_INFO"),
							"/tworequests/page")) {
		uint64_t	envcount1=req.getEnvironmentVariableCount();
		urlhttprequest	req2(sapi);
		stdoutput.printf("envcount1=%lld\n",(int64_t)envcount1);
		stdoutput.printf("envcount2=%lld\n",
				(int64_t)req2.getEnvironmentVariableCount());
	}

	return true;
}

static bool httpModuleExit(httpserverapi *sapi) {
#ifdef _WIN32
	uint64_t	count=0;
	if (heapcheck && countHeapBlocks(&count)) {
		stdoutput.printf("heapblocks=%lld\n",
				(int64_t)(count-heapblocks));
	}
#endif
	return true;
}
