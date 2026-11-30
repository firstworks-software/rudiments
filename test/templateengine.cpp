// Copyright (c) David Muse
// See the COPYING file for more information

#include <rudiments/templateengine.h>
#include <rudiments/stringbuffer.h>
#include <rudiments/dictionary.h>
#include <rudiments/charstring.h>
#include <rudiments/sys.h>
#include <rudiments/stdio.h>
#include <rudiments/bytestring.h>
#include <rudiments/file.h>
#include <rudiments/permissions.h>
#include <rudiments/memorymap.h>
#ifdef _WIN32
	#include <windows.h>
#endif
#include "test.cpp"

#if defined(MAP_ANONYMOUS)
	#define GUARD_MAP_ANON	MAP_ANONYMOUS
#elif defined(MAP_ANON)
	#define GUARD_MAP_ANON	MAP_ANON
#else
	#define GUARD_MAP_ANON	0
#endif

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

// parse the first "length" bytes of "text", and expect success and
// output "expect" if "result" is true, or failure and an error that
// contains "expect" if "result" is false
static void testText(const char *text, uint64_t length,
			dictionary<const char *,const char *> *vars,
			bool result, const char *expect) {

	templateengine	te;
	stringbuffer	out;
	bool	retval=te.parse(&out,text,length,NULL,vars);
	if (result) {
		test("parse succeeds",retval);
		if (charstring::compare(out.getString(),expect)) {
			stdoutput.printf("\toutput: \"%s\"\n",out.getString());
		}
		test("output",!charstring::compare(out.getString(),expect));
	} else {
		if (retval) {
			stdoutput.printf("\toutput: \"%s\"\n",out.getString());
		} else if (!charstring::contains(te.getError(),expect)) {
			stdoutput.printf("\terror: %s",te.getError());
		}
		test("parse fails",!retval);
		test("error",charstring::contains(te.getError(),expect));
	}
}

// copy "text" into the last bytes before "guard", an unreadable page,
// and parse it with its exact length
static void testGuard(byte_t *guard, const char *text,
			dictionary<const char *,const char *> *vars,
			bool result, const char *expect) {

	size_t	length=charstring::getLength(text);
	char	*start=(char *)guard-length;
	bytestring::copy(start,text,length);
	stdoutput.printf("\t%s\n",text);
	testText(start,length,vars,result,expect);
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

	dictionary<const char *,const char *>	textvars;
	textvars.setValue("var","value");

	const char	*noend=
			"getBlockLength(s1) failed: no end-of-block marker";
	const char	*noname="getName() failed: no end-of-block marker";
	const char	*block="<!-- start s1 -->abc<!-- end s1 -->TAIL";

	// create a file to include
	const char	*incfile="templateengine.inc";
	file		inc;
	test("create include file",
		inc.create(incfile,permissions::parsePermString("rw-r--r--")));
	test("write include file",inc.write("included")==8);
	test("close include file",inc.close());

	stdoutput.printf("block end marker past the length\n");
	testText(block,20,&textvars,false,noend);
	stdoutput.printf("\n");

	stdoutput.printf("block end marker cut by the length\n");
	testText(block,31,&textvars,false,noend);
	stdoutput.printf("\n");

	stdoutput.printf("block start marker cut by the length\n");
	testText(block,13,&textvars,false,noname);
	stdoutput.printf("\n");

	stdoutput.printf("include marker cut by the length\n");
	testText("<!-- include templateengine.inc -->TAIL",33,
					&textvars,false,noname);
	stdoutput.printf("\n");

	stdoutput.printf("variable end cut by the length\n");
	testText("$(var)",5,&textvars,true,"$(var");
	stdoutput.printf("\n");

	stdoutput.printf("include marker at the end of the text\n");
	testText("a<!-- include templateengine.inc -->",36,
					&textvars,true,"aincluded");
	stdoutput.printf("\n");

	stdoutput.printf("variable at the end of the text\n");
	testText("a$(var)",7,&textvars,true,"avalue");
	stdoutput.printf("\n");

	file::remove(incfile);

	// make two pages, the second one unreadable
	stdoutput.printf("text before an unreadable page\n");
	size_t	pagesize=sys::getPageSize();
	byte_t	*pages=NULL;
	bool	guarded=false;
	#ifdef _WIN32
	pages=(byte_t *)VirtualAlloc(NULL,2*pagesize,
					MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);
	DWORD	oldprot;
	guarded=(pages && VirtualProtect(pages+pagesize,pagesize,
						PAGE_NOACCESS,&oldprot));
	#else
	memorymap	mm;
	if (mm.attach(-1,0,2*pagesize,PROT_READ|PROT_WRITE,
					MAP_PRIVATE|GUARD_MAP_ANON)) {
		pages=(byte_t *)mm.getData();
		guarded=sys::setProtection(pages+pagesize,pagesize,PROT_NONE);
	}
	#endif

	if (guarded) {
		byte_t	*guard=pages+pagesize;
		testGuard(guard,"plain text",&textvars,true,"plain text");
		testGuard(guard,"<!-- start s1 -->abc<!-- end s1 -->",
						&textvars,true,"abc");
		testGuard(guard,"<!-- start s1 -->abc",&textvars,false,noend);
		testGuard(guard,"<!-- start s1 -->abc<!-- end s1 ",
						&textvars,false,noend);
		testGuard(guard,"$(var",&textvars,true,"$(var");
		testGuard(guard,"<!-- start s1",&textvars,false,noname);
		testGuard(guard,"text$",&textvars,true,"text$");
		testGuard(guard,"text<!-- ",&textvars,true,"text<!-- ");
		testGuard(guard,"text<!-- incl",
						&textvars,true,"text<!-- incl");
		testGuard(guard,"<!-- start s1 -->abc<!-- ",
						&textvars,false,noend);
		testGuard(guard,"<!-- start s1 -->abc<!-- en",
						&textvars,false,noend);
	} else {
		stdoutput.printf("\tno unreadable page could be made, "
							"skipped\n");
	}

	// clean up
	#ifdef _WIN32
	if (pages) {
		VirtualFree(pages,0,MEM_RELEASE);
	}
	#else
	mm.detach();
	#endif
	stdoutput.printf("\n");

	return 0;
}
