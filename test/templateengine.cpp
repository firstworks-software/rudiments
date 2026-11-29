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

// copy "path" into "sb" with the native directory separator,
// eg. C:\a\b on Windows and /a/b on Unix
static const char *nativePath(stringbuffer *sb, const char *path) {
	char	sep=sys::getDirectorySeparator();
	sb->clear();
	if (sep=='\\') {
		sb->append("C:");
	}
	for (const char *c=path; *c; c++) {
		sb->append((*c=='/')?sep:*c);
	}
	return sb->getString();
}

// run "pattern" with "v" set to "value" against "filename",
// and expect the parser to be called only if "match" is true
static void testMatch(const char *value, const char *pattern,
				const char *filename, bool match) {

	stringbuffer	nv;
	stringbuffer	nf;
	dictionary<const char *,const char *>	vars;
	vars.setValue("v",nativePath(&nv,value));
	nativePath(&nf,filename);

	parserresult	result;
	bool	retval=parseFile(nf.getString(),pattern,&vars,&result);
	if (match) {
		test("parse succeeds",retval);
		test("parser called",result.called);
		test("parser gets original filename",
			!charstring::compare(result.filename.getString(),
							nf.getString()));
	} else {
		test("parse fails",!retval);
		test("parser not called",!result.called);
	}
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

	stdoutput.printf("variable with regular expression characters\n");
	testMatch("/a+b(c)/d.e","$(v)/pr.html","/a+b(c)/d.e/pr.html",true);
	testMatch("/a+b(c)/d.e","$(v)/pr.html","/abc/dxe/pr.html",false);
	stdoutput.printf("\n");

	stdoutput.printf("variable with parentheses and spaces\n");
	testMatch("/Program Files (x86)/www","$(v)/pr.html",
			"/Program Files (x86)/www/pr.html",true);
	testMatch("/Program Files (x86)/www","$(v)/pr.html",
			"/Program Files x86/www/pr.html",false);
	stdoutput.printf("\n");

	stdoutput.printf("variable with regular expression characters "
				"and catch-all pattern\n");
	testMatch("/a+b(c)/d.e","$(v)/.*","/a+b(c)/d.e/x/y.html",true);
	stdoutput.printf("\n");

	stdoutput.printf("variable with every regular expression character\n");
	testMatch("/a^.[$()|*+?{}]!-#","$(v)/pr.html",
			"/a^.[$()|*+?{}]!-#/pr.html",true);
	stdoutput.printf("\n");

	stdoutput.printf("variable with regular expression operators\n");
	testMatch("/a.b[cd]|(e)f+g?h*i{2}j!-#","$(v)/pr.html",
			"/a.b[cd]|(e)f+g?h*i{2}j!-#/pr.html",true);
	testMatch("/a.b[cd]|(e)f+g?h*i{2}j!-#","$(v)/pr.html",
			"/axbc/pr.html",false);
	stdoutput.printf("\n");

	// on Windows, \ in a value is swapped to /
	if (sys::getDirectorySeparator()=='/') {
		stdoutput.printf("variable with backslash\n");
		testMatch("/a\\w","$(v)/pr.html","/a\\w/pr.html",true);
		testMatch("/a\\w","$(v)/pr.html","/ax/pr.html",false);
		stdoutput.printf("\n");
	}

	stdoutput.printf("quoted variable\n");
	testMatch("/it's (x86)","$q(v)/pr.html","/it's (x86)/pr.html",true);
	testMatch("/it's (x86)","$q(v)/pr.html","/it's x86/pr.html",false);
	stdoutput.printf("\n");

	stdoutput.printf("double-quoted variable\n");
	testMatch("/say \"hi\" (x86)","$dq(v)/pr.html",
			"/say \"hi\" (x86)/pr.html",true);
	testMatch("/say \"hi\" (x86)","$dq(v)/pr.html",
			"/say \"hi\" x86/pr.html",false);
	stdoutput.printf("\n");

	return 0;
}
