// Copyright (c) David Muse
// See the COPYING file for more information
#include <rudiments/stdio.h>
#include <rudiments/process.h>
#include <rudiments/datetime.h>
#include <rudiments/error.h>
#include <rudiments/charstring.h>

void header(const char *title) {
	stdoutput.printf("\n===============================================================================\n");
	stdoutput.printf("\n%s:\n\n",title);

	// start each program with no stale error
	error::clearError();
	error::clearNativeError();
}

void test(const char *printstring, bool result) {
	// Writes below can change the errors, so take them first.
	int32_t	errnum=error::getErrorNumber();
#ifdef _WIN32
	int32_t	nativeerrnum=error::getNativeErrorNumber();
#endif
	stdoutput.write("\t");
	stdoutput.write(printstring);
	stdoutput.write((result)?": success":": failed");
	stdoutput.write("\n");
	if (!result) {
		if (errnum) {
			error::setErrorNumber(errnum);
			char	*err=error::getErrorString();
			stdoutput.printf("%d: %s\n",errnum,err);
			delete[] err;
		}
#ifdef _WIN32
		if (nativeerrnum) {
			error::setNativeErrorNumber(nativeerrnum);
			char	*err=error::getNativeErrorString();
			charstring::rightTrim(err);
			stdoutput.printf("native %d: %s\n",
					nativeerrnum,(err)?err:"");
			delete[] err;
		}
#endif
		process::exit(1);
	}
	// Clear errors after a passed case, so that a failed case
	// reports only an error that it set.
	error::clearError();
	error::clearNativeError();
}

void test(const wchar_t *printstring, bool result) {
	// Writes below can change the errors, so take them first.
	int32_t	errnum=error::getErrorNumber();
#ifdef _WIN32
	int32_t	nativeerrnum=error::getNativeErrorNumber();
#endif
	stdoutput.write("\t");
	stdoutput.write(printstring);
	stdoutput.write((result)?": success":": failed");
	stdoutput.write("\n");
	if (!result) {
		if (errnum) {
			error::setErrorNumber(errnum);
			char	*err=error::getErrorString();
			stdoutput.printf("%d: %s\n",errnum,err);
			delete[] err;
		}
#ifdef _WIN32
		if (nativeerrnum) {
			error::setNativeErrorNumber(nativeerrnum);
			char	*err=error::getNativeErrorString();
			charstring::rightTrim(err);
			stdoutput.printf("native %d: %s\n",
					nativeerrnum,(err)?err:"");
			delete[] err;
		}
#endif
		process::exit(1);
	}
	// Clear errors after a passed case, so that a failed case
	// reports only an error that it set.
	error::clearError();
	error::clearNativeError();
}

void displayTime(datetime *start, datetime *end) {

	uint32_t	millisec=(end->getEpoch()*1000+
					end->getMicrosecond()/1000)-
					(start->getEpoch()*1000+
					start->getMicrosecond()/1000);
	long double	totalsec=(long double)millisec/1000.0;
	stdoutput.printf("time: %0.2Lf\n",totalsec);
}
