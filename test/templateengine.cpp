// Copyright (c) David Muse
// See the COPYING file for more information

#include <rudiments/templateengine.h>
#include <rudiments/stringbuffer.h>
#include <rudiments/dictionary.h>
#include <rudiments/charstring.h>
#include <rudiments/sys.h>
#include <rudiments/stdio.h>
#include "test.cpp"

struct parserresult {
	bool		called;
	stringbuffer	filename;
};

static bool recordCall(output *out, const char *filename, void *data) {
	parserresult	*result=(parserresult *)data;
	result->called=true;
	result->filename.clear();
	result->filename.append(filename);
	return true;
}

// parse "filename" against a single file parser with pattern "pattern"
static bool parseFile(const char *filename,
			const char *pattern,
			dictionary<const char *,const char *> *vars,
			parserresult *result) {

	result->called=false;
	result->filename.clear();

	fileparser	fp[]={
		{pattern,recordCall,result},
		{NULL,NULL,NULL}
	};

	templateengine	te;
	stringbuffer	out;
	bool	retval=te.parse(&out,filename,fp,vars);
	if (!retval) {
		stdoutput.printf("\t%s",te.getError());
	}
	return retval;
}

int main(int argc, const char **argv) {

	header("templateengine");

	// build paths with the native directory separator,
	// eg. C:\a\b\pr.html on Windows and /a/b/pr.html on Unix
	char		sep=sys::getDirectorySeparator();
	stringbuffer	dir;
	if (sep=='\\') {
		dir.append("C:");
	}
	dir.append(sep)->append("a")->append(sep)->append("b");
	stringbuffer	page;
	page.append(dir.getString())->append(sep)->append("pr.html");

	dictionary<const char *,const char *>	vars;
	vars.setValue("dir",dir.getString());

	stdoutput.printf("dir : %s\n",dir.getString());
	stdoutput.printf("page: %s\n\n",page.getString());

	parserresult	result;

	stdoutput.printf("file parser does not match\n");
	test("parse fails",
		!parseFile(page.getString(),"$(dir)/other.html",
							&vars,&result));
	test("parser not called",!result.called);
	stdoutput.printf("\n");

	stdoutput.printf("regular expression pattern\n");
	test("parse succeeds",
		parseFile(page.getString(),".*\\.html$",&vars,&result));
	test("parser called",result.called);
	test("parser gets original filename",
		!charstring::compare(result.filename.getString(),
						page.getString()));
	stdoutput.printf("\n");

	stdoutput.printf("variable with native directory separators\n");
	test("parse succeeds",
		parseFile(page.getString(),"$(dir)/pr.html",&vars,&result));
	test("parser called",result.called);
	test("parser gets original filename",
		!charstring::compare(result.filename.getString(),
						page.getString()));
	stdoutput.printf("\n");

	stdoutput.printf("variable and regular expression\n");
	test("parse succeeds",
		parseFile(page.getString(),"$(dir)/.*\\.html$",
							&vars,&result));
	test("parser called",result.called);
	test("parser gets original filename",
		!charstring::compare(result.filename.getString(),
						page.getString()));
	stdoutput.printf("\n");

	return 0;
}
