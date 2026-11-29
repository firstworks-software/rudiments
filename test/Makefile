top_builddir = ..

include ../config.mk

CPPFLAGS = $(BASECPPFLAGS) $(INC)../ $(INC)../include $(ALLSTATICCPPFLAGS)
LIBS=$(RUDIMENTSLIB) $(SOCKETLIBS) $(PTHREADLIB) $(LIBEDITLIBS) $(SSLLIBS) $(GSSLIBS) $(PCRELIBS) $(LIBCURLLIBS) $(LIBICONVLIBS) $(NANOSLEEPLIB) $(CLOCKNANOSLEEPLIB) $(CRYPTLIB) $(INETATONLIB) $(BELIB) $(GNULIB) $(CRTLIB) $(DLLIB) $(GETPGIDLIB) $(MASLIB) $(DEBUGLIB)

PROGS0 = listener$(EXE) \
	directory$(EXE) \
	groupentry$(EXE) \
	commandline$(EXE) \
	parameterstring$(EXE) \
	hostentry$(EXE) \
	userentry$(EXE) \
	serviceentry$(EXE) \
	permissions$(EXE) \
	protocolentry$(EXE) \
	regularexpression$(EXE) \
	semaphoreset$(EXE) \
	charstring$(EXE) \
	wcharstring$(EXE) \
	ucs2charstring$(EXE) \
	datetime$(EXE)

PROGS1= dictionary$(EXE) \
	environment$(EXE) \
	file$(EXE) \
	filesystem$(EXE) \
	linkedlist$(EXE) \
	avltree$(EXE) \
	singlylinkedlist$(EXE) \
	listmetrics$(EXE) \
	memorypool$(EXE) \
	prng$(EXE) \
	csprng$(EXE) \
	sharedmemory$(EXE) \
	signal$(EXE) \
	signalhandler$(EXE) \
	alarm$(EXE) \
	kill$(EXE) \
	stringbuffer$(EXE) \
	wstringbuffer$(EXE) \
	ucs2stringbuffer$(EXE) \
	bytebuffer$(EXE) \
	des$(EXE)

PROGS2= dynamicarray$(EXE) \
	staticarray$(EXE) \
	dynamiclib$(EXE) \
	error$(EXE) \
	thread$(EXE) \
	threadmutex$(EXE) \
	process$(EXE) \
	snooze$(EXE) \
	memorymap$(EXE) \
	character$(EXE) \
	wcharacter$(EXE) \
	ucs2character$(EXE) \
	bytestring$(EXE) \
	tlsserver$(EXE) \
	tlsclient$(EXE)

PROGS3= handoff$(EXE) \
	xmldom$(EXE) \
	domnode$(EXE) \
	logger$(EXE) \
	sys$(EXE) \
	reboot$(EXE) \
	halt$(EXE) \
	shutdown$(EXE) \
	url$(EXE) \
	gssserver$(EXE) \
	gssclient$(EXE) \
	md5$(EXE) \
	sha1$(EXE) \
	sha256$(EXE) \
	sha512$(EXE) \
	csvsax$(EXE) \
	csvdom$(EXE) \
	jsondom$(EXE) \
	urlhttprequest$(EXE) \
	cgi.cgi$(EXE) \
	headers.cgi$(EXE) \
	multipart.cgi$(EXE) \
	app1/app2/pr.cgi$(EXE) \
	inidom$(EXE) \
	propdom$(EXE) \
	mvcproperties$(EXE) \
	mvcresult$(EXE) \
	wastebasket$(EXE) \
	aes128$(EXE) \
	aes192$(EXE) \
	aes256$(EXE) \
	singledes$(EXE) \
	tripledes$(EXE) \
	pbkdf2$(EXE) \
	dh$(EXE) \
	arc4$(EXE) \
	bignumber$(EXE) \
	table$(EXE) \
	templateengine$(EXE) \
	scalar$(EXE) \
	sensitivevalue$(EXE) \
	resourcepool$(EXE) \
	domevents$(EXE) \
	locale$(EXE) \
	iconvert$(EXE) \
	collectionprint$(EXE) \
	client$(EXE) \
	server$(EXE)

PROGS = $(PROGS0) $(PROGS1) $(PROGS2) $(PROGS3)

#ALLSTATIC=-all-static 
ALLSTATICCPPFLAGS=$(ALLSTATIC:-all-static=-DTEST_ALLSTATIC)

.SUFFIXES: .lo .obj .cpp

.cpp.lo:
	$(LTCOMPILE) $(CXX) $(CXXFLAGS) $(CPPFLAGS) $(COMPILE) $< $(OUT)$@

.cpp.obj:
	$(CXX) $(CXXFLAGS) $(CPPFLAGS) $(COMPILE) $<

all: $(PROGS) $(SERVERPEM)

tests: all
	$(SCRIPTINT) $(THISDIR)testall$(SCRIPTEXT)
	
clean:
	$(RM) $(PROGS0)
	$(RM) $(PROGS1)
	$(RM) $(PROGS2)
	$(RM) $(PROGS3)
	$(RM) *.exe *.ilk *.idb *.pdb *.manifest *.lo *.o *.obj test.log testfile *.pem *.pfx *.xml *.sck *.ii *.csv *.json *.ini .prop handofffile *.cgi app1/app2/*.cgi$(EXE) app1/app2/*.ilk app1/app2/*.pdb semout semkey urlhttprequest.vg testpr.out testpr.err testpr.rest testpr.paths testpr.want testnoend.out testnoend.err testnoclose.out testnoclose.err
	$(RMTREE) .libs app1/app2/.libs
	cd certificates $(AND) $(MAKE) clean

# a test that includes test.cpp must be listed here so it rebuilds when test.cpp changes
TESTCPPOBJS = \
	aes128.$(OBJ) \
	aes192.$(OBJ) \
	aes256.$(OBJ) \
	alarm.$(OBJ) \
	arc4.$(OBJ) \
	avltree.$(OBJ) \
	bignumber.$(OBJ) \
	bytebuffer.$(OBJ) \
	bytestring.$(OBJ) \
	character.$(OBJ) \
	charstring.$(OBJ) \
	collectionprint.$(OBJ) \
	commandline.$(OBJ) \
	csprng.$(OBJ) \
	csvdom.$(OBJ) \
	csvsax.$(OBJ) \
	datetime.$(OBJ) \
	des.$(OBJ) \
	dh.$(OBJ) \
	dictionary.$(OBJ) \
	directory.$(OBJ) \
	domevents.$(OBJ) \
	domnode.$(OBJ) \
	dynamicarray.$(OBJ) \
	dynamiclib.$(OBJ) \
	environment.$(OBJ) \
	error.$(OBJ) \
	file.$(OBJ) \
	filesystem.$(OBJ) \
	groupentry.$(OBJ) \
	handoff.$(OBJ) \
	hostentry.$(OBJ) \
	iconvert.$(OBJ) \
	inidom.$(OBJ) \
	jsondom.$(OBJ) \
	linkedlist.$(OBJ) \
	listener.$(OBJ) \
	locale.$(OBJ) \
	logger.$(OBJ) \
	md5.$(OBJ) \
	memorymap.$(OBJ) \
	memorypool.$(OBJ) \
	mvcproperties.$(OBJ) \
	mvcresult.$(OBJ) \
	parameterstring.$(OBJ) \
	pbkdf2.$(OBJ) \
	permissions.$(OBJ) \
	prng.$(OBJ) \
	process.$(OBJ) \
	propdom.$(OBJ) \
	protocolentry.$(OBJ) \
	regularexpression.$(OBJ) \
	resourcepool.$(OBJ) \
	scalar.$(OBJ) \
	semaphoreset.$(OBJ) \
	sensitivevalue.$(OBJ) \
	serviceentry.$(OBJ) \
	sha1.$(OBJ) \
	sha256.$(OBJ) \
	sha512.$(OBJ) \
	sharedmemory.$(OBJ) \
	signal.$(OBJ) \
	signalhandler.$(OBJ) \
	singledes.$(OBJ) \
	singlylinkedlist.$(OBJ) \
	snooze.$(OBJ) \
	staticarray.$(OBJ) \
	stringbuffer.$(OBJ) \
	sys.$(OBJ) \
	table.$(OBJ) \
	templateengine.$(OBJ) \
	thread.$(OBJ) \
	threadmutex.$(OBJ) \
	tripledes.$(OBJ) \
	ucs2character.$(OBJ) \
	ucs2charstring.$(OBJ) \
	ucs2stringbuffer.$(OBJ) \
	url.$(OBJ) \
	urlhttprequest.$(OBJ) \
	userentry.$(OBJ) \
	wastebasket.$(OBJ) \
	wcharacter.$(OBJ) \
	wcharstring.$(OBJ) \
	wstringbuffer.$(OBJ) \
	xmldom.$(OBJ)

$(TESTCPPOBJS): test.cpp

tlsserver$(EXE): tlsserver.cpp tlsserver.$(OBJ) 
	$(LTLINK) $(LINK) $(OUT)$@ tlsserver.$(OBJ) $(ALLSTATIC) $(LDFLAGS) $(LIBS)

listener$(EXE): listener.cpp listener.$(OBJ)
	$(LTLINK) $(LINK) $(OUT)$@ listener.$(OBJ) $(ALLSTATIC) $(LDFLAGS) $(LIBS)

tlsclient$(EXE): tlsclient.cpp tlsclient.$(OBJ)
	$(LTLINK) $(LINK) $(OUT)$@ tlsclient.$(OBJ) $(ALLSTATIC) $(LDFLAGS) $(LIBS)

directory$(EXE): directory.cpp directory.$(OBJ) 
	$(LTLINK) $(LINK) $(OUT)$@ directory.$(OBJ) $(ALLSTATIC) $(LDFLAGS) $(LIBS)

commandline$(EXE): commandline.cpp commandline.$(OBJ)
	$(LTLINK) $(LINK) $(OUT)$@ commandline.$(OBJ) $(ALLSTATIC) $(LDFLAGS) $(LIBS)

parameterstring$(EXE): parameterstring.cpp parameterstring.$(OBJ)
	$(LTLINK) $(LINK) $(OUT)$@ parameterstring.$(OBJ) $(ALLSTATIC) $(LDFLAGS) $(LIBS)

logger$(EXE): logger.cpp logger.$(OBJ)
	$(LTLINK) $(LINK) $(OUT)$@ logger.$(OBJ) $(ALLSTATIC) $(LDFLAGS) $(LIBS)

environment$(EXE): environment.cpp environment.$(OBJ)
	$(LTLINK) $(LINK) $(OUT)$@ environment.$(OBJ) $(ALLSTATIC) $(LDFLAGS) $(LIBS)

file$(EXE): file.cpp file.$(OBJ)
	$(LTLINK) $(LINK) $(OUT)$@ file.$(OBJ) $(ALLSTATIC) $(LDFLAGS) $(LIBS)

filesystem$(EXE): filesystem.cpp filesystem.$(OBJ)
	$(LTLINK) $(LINK) $(OUT)$@ filesystem.$(OBJ) $(ALLSTATIC) $(LDFLAGS) $(LIBS)

groupentry$(EXE): groupentry.cpp groupentry.$(OBJ)
	$(LTLINK) $(LINK) $(OUT)$@ groupentry.$(OBJ) $(ALLSTATIC) $(LDFLAGS) $(LIBS)

hostentry$(EXE): hostentry.cpp hostentry.$(OBJ)
	$(LTLINK) $(LINK) $(OUT)$@ hostentry.$(OBJ) $(ALLSTATIC) $(LDFLAGS) $(LIBS)

linkedlist$(EXE): linkedlist.cpp linkedlist.$(OBJ)
	$(LTLINK) $(LINK) $(OUT)$@ linkedlist.$(OBJ) $(ALLSTATIC) $(LDFLAGS) $(LIBS)

avltree$(EXE): avltree.cpp avltree.$(OBJ)
	$(LTLINK) $(LINK) $(OUT)$@ avltree.$(OBJ) $(ALLSTATIC) $(LDFLAGS) $(LIBS)

singlylinkedlist$(EXE): singlylinkedlist.cpp singlylinkedlist.$(OBJ)
	$(LTLINK) $(LINK) $(OUT)$@ singlylinkedlist.$(OBJ) $(ALLSTATIC) $(LDFLAGS) $(LIBS)

listmetrics$(EXE): listmetrics.cpp listmetrics.$(OBJ)
	$(LTLINK) $(LINK) $(OUT)$@ listmetrics.$(OBJ) $(ALLSTATIC) $(LDFLAGS) $(LIBS)

memorypool$(EXE): memorypool.cpp memorypool.$(OBJ)
	$(LTLINK) $(LINK) $(OUT)$@ memorypool.$(OBJ) $(ALLSTATIC) $(LDFLAGS) $(LIBS)

userentry$(EXE): userentry.cpp userentry.$(OBJ)
	$(LTLINK) $(LINK) $(OUT)$@ userentry.$(OBJ) $(ALLSTATIC) $(LDFLAGS) $(LIBS)

serviceentry$(EXE): serviceentry.cpp serviceentry.$(OBJ)
	$(LTLINK) $(LINK) $(OUT)$@ serviceentry.$(OBJ) $(ALLSTATIC) $(LDFLAGS) $(LIBS)

permissions$(EXE): permissions.cpp permissions.$(OBJ)
	$(LTLINK) $(LINK) $(OUT)$@ permissions.$(OBJ) $(ALLSTATIC) $(LDFLAGS) $(LIBS)

protocolentry$(EXE): protocolentry.cpp protocolentry.$(OBJ)
	$(LTLINK) $(LINK) $(OUT)$@ protocolentry.$(OBJ) $(ALLSTATIC) $(LDFLAGS) $(LIBS)

regularexpression$(EXE): regularexpression.cpp regularexpression.$(OBJ)
	$(LTLINK) $(LINK) $(OUT)$@ regularexpression.$(OBJ) $(ALLSTATIC) $(LDFLAGS) $(LIBS)

semaphoreset$(EXE): semaphoreset.cpp semaphoreset.$(OBJ)
	$(LTLINK) $(LINK) $(OUT)$@ semaphoreset.$(OBJ) $(ALLSTATIC) $(LDFLAGS) $(LIBS)

sharedmemory$(EXE): sharedmemory.cpp sharedmemory.$(OBJ)
	$(LTLINK) $(LINK) $(OUT)$@ sharedmemory.$(OBJ) $(ALLSTATIC) $(LDFLAGS) $(LIBS)

charstring$(EXE): charstring.cpp charstring.$(OBJ)
	$(LTLINK) $(LINK) $(OUT)$@ charstring.$(OBJ) $(ALLSTATIC) $(LDFLAGS) $(LIBS)

wcharstring$(EXE): wcharstring.cpp wcharstring.$(OBJ)
	$(LTLINK) $(LINK) $(OUT)$@ wcharstring.$(OBJ) $(ALLSTATIC) $(LDFLAGS) $(LIBS)

ucs2charstring$(EXE): ucs2charstring.cpp ucs2charstring.$(OBJ)
	$(LTLINK) $(LINK) $(OUT)$@ ucs2charstring.$(OBJ) $(ALLSTATIC) $(LDFLAGS) $(LIBS)

datetime$(EXE): datetime.cpp datetime.$(OBJ)
	$(LTLINK) $(LINK) $(OUT)$@ datetime.$(OBJ) $(ALLSTATIC) $(LDFLAGS) $(LIBS)

dictionary$(EXE): dictionary.cpp dictionary.$(OBJ)
	$(LTLINK) $(LINK) $(OUT)$@ dictionary.$(OBJ) $(ALLSTATIC) $(LDFLAGS) $(LIBS)

prng$(EXE): prng.cpp prng.$(OBJ)
	$(LTLINK) $(LINK) $(OUT)$@ prng.$(OBJ) $(ALLSTATIC) $(LDFLAGS) $(LIBS)

csprng$(EXE): csprng.cpp csprng.$(OBJ)
	$(LTLINK) $(LINK) $(OUT)$@ csprng.$(OBJ) $(ALLSTATIC) $(LDFLAGS) $(LIBS)

signal$(EXE): signal.cpp signal.$(OBJ)
	$(LTLINK) $(LINK) $(OUT)$@ signal.$(OBJ) $(ALLSTATIC) $(LDFLAGS) $(LIBS)

signalhandler$(EXE): signalhandler.cpp signalhandler.$(OBJ)
	$(LTLINK) $(LINK) $(OUT)$@ signalhandler.$(OBJ) $(ALLSTATIC) $(LDFLAGS) $(LIBS)

alarm$(EXE): alarm.cpp alarm.$(OBJ)
	$(LTLINK) $(LINK) $(OUT)$@ alarm.$(OBJ) $(ALLSTATIC) $(LDFLAGS) $(LIBS)

kill$(EXE): kill.cpp kill.$(OBJ)
	$(LTLINK) $(LINK) $(OUT)$@ kill.$(OBJ) $(ALLSTATIC) $(LDFLAGS) $(LIBS)

stringbuffer$(EXE): stringbuffer.cpp stringbuffer.$(OBJ) 
	$(LTLINK) $(LINK) $(OUT)$@ stringbuffer.$(OBJ) $(ALLSTATIC) $(LDFLAGS) $(LIBS)

wstringbuffer$(EXE): wstringbuffer.cpp wstringbuffer.$(OBJ) 
	$(LTLINK) $(LINK) $(OUT)$@ wstringbuffer.$(OBJ) $(ALLSTATIC) $(LDFLAGS) $(LIBS)

ucs2stringbuffer$(EXE): ucs2stringbuffer.cpp ucs2stringbuffer.$(OBJ) 
	$(LTLINK) $(LINK) $(OUT)$@ ucs2stringbuffer.$(OBJ) $(ALLSTATIC) $(LDFLAGS) $(LIBS)

handoff$(EXE): handoff.cpp handoff.$(OBJ)
	$(LTLINK) $(LINK) $(OUT)$@ handoff.$(OBJ) $(ALLSTATIC) $(LDFLAGS) $(LIBS)

bytebuffer$(EXE): bytebuffer.cpp bytebuffer.$(OBJ)
	$(LTLINK) $(LINK) $(OUT)$@ bytebuffer.$(OBJ) $(ALLSTATIC) $(LDFLAGS) $(LIBS)

xmldom$(EXE): xmldom.cpp xmldom.$(OBJ)
	$(LTLINK) $(LINK) $(OUT)$@ xmldom.$(OBJ) $(ALLSTATIC) $(LDFLAGS) $(LIBS)

domnode$(EXE): domnode.cpp domnode.$(OBJ)
	$(LTLINK) $(LINK) $(OUT)$@ domnode.$(OBJ) $(ALLSTATIC) $(LDFLAGS) $(LIBS)

des$(EXE): des.cpp des.$(OBJ) 
	$(LTLINK) $(LINK) $(OUT)$@ des.$(OBJ) $(ALLSTATIC) $(LDFLAGS) $(LIBS)

dynamicarray$(EXE): dynamicarray.cpp dynamicarray.$(OBJ) 
	$(LTLINK) $(LINK) $(OUT)$@ dynamicarray.$(OBJ) $(ALLSTATIC) $(LDFLAGS) $(LIBS)

staticarray$(EXE): staticarray.cpp staticarray.$(OBJ) 
	$(LTLINK) $(LINK) $(OUT)$@ staticarray.$(OBJ) $(ALLSTATIC) $(LDFLAGS) $(LIBS)

dynamiclib$(EXE): dynamiclib.cpp dynamiclib.$(OBJ) 
	$(LTLINK) $(LINK) $(OUT)$@ dynamiclib.$(OBJ) $(ALLSTATIC) $(LDFLAGS) $(LIBS)

error$(EXE): error.cpp error.$(OBJ) 
	$(LTLINK) $(LINK) $(OUT)$@ error.$(OBJ) $(ALLSTATIC) $(LDFLAGS) $(LIBS)

thread$(EXE): thread.cpp thread.$(OBJ) 
	$(LTLINK) $(LINK) $(OUT)$@ thread.$(OBJ) $(ALLSTATIC) $(LDFLAGS) $(LIBS)

threadmutex$(EXE): threadmutex.cpp threadmutex.$(OBJ) 
	$(LTLINK) $(LINK) $(OUT)$@ threadmutex.$(OBJ) $(ALLSTATIC) $(LDFLAGS) $(LIBS)

process$(EXE): process.cpp process.$(OBJ) 
	$(LTLINK) $(LINK) $(OUT)$@ process.$(OBJ) $(ALLSTATIC) $(LDFLAGS) $(LIBS)

snooze$(EXE): snooze.cpp snooze.$(OBJ) 
	$(LTLINK) $(LINK) $(OUT)$@ snooze.$(OBJ) $(ALLSTATIC) $(LDFLAGS) $(LIBS)

memorymap$(EXE): memorymap.cpp memorymap.$(OBJ) 
	$(LTLINK) $(LINK) $(OUT)$@ memorymap.$(OBJ) $(ALLSTATIC) $(LDFLAGS) $(LIBS)

character$(EXE): character.cpp character.$(OBJ) 
	$(LTLINK) $(LINK) $(OUT)$@ character.$(OBJ) $(ALLSTATIC) $(LDFLAGS) $(LIBS)

wcharacter$(EXE): wcharacter.cpp wcharacter.$(OBJ) 
	$(LTLINK) $(LINK) $(OUT)$@ wcharacter.$(OBJ) $(ALLSTATIC) $(LDFLAGS) $(LIBS)

ucs2character$(EXE): ucs2character.cpp ucs2character.$(OBJ) 
	$(LTLINK) $(LINK) $(OUT)$@ ucs2character.$(OBJ) $(ALLSTATIC) $(LDFLAGS) $(LIBS)

bytestring$(EXE): bytestring.cpp bytestring.$(OBJ) 
	$(LTLINK) $(LINK) $(OUT)$@ bytestring.$(OBJ) $(ALLSTATIC) $(LDFLAGS) $(LIBS)

sys$(EXE): sys.cpp sys.$(OBJ)
	$(LTLINK) $(LINK) $(OUT)$@ sys.$(OBJ) $(ALLSTATIC) $(LDFLAGS) $(LIBS)

reboot$(EXE): reboot.cpp reboot.$(OBJ)
	$(LTLINK) $(LINK) $(OUT)$@ reboot.$(OBJ) $(ALLSTATIC) $(LDFLAGS) $(LIBS)

halt$(EXE): halt.cpp halt.$(OBJ)
	$(LTLINK) $(LINK) $(OUT)$@ halt.$(OBJ) $(ALLSTATIC) $(LDFLAGS) $(LIBS)

shutdown$(EXE): shutdown.cpp shutdown.$(OBJ)
	$(LTLINK) $(LINK) $(OUT)$@ shutdown.$(OBJ) $(ALLSTATIC) $(LDFLAGS) $(LIBS)

url$(EXE): url.cpp url.$(OBJ)
	$(LTLINK) $(LINK) $(OUT)$@ url.$(OBJ) $(ALLSTATIC) $(LDFLAGS) $(LIBS)

gssserver$(EXE): gssserver.cpp gssserver.$(OBJ)
	$(LTLINK) $(LINK) $(OUT)$@ gssserver.$(OBJ) $(ALLSTATIC) $(LDFLAGS) $(LIBS)

gssclient$(EXE): gssclient.cpp gssclient.$(OBJ)
	$(LTLINK) $(LINK) $(OUT)$@ gssclient.$(OBJ) $(ALLSTATIC) $(LDFLAGS) $(LIBS)

md5$(EXE): md5.cpp md5.$(OBJ)
	$(LTLINK) $(LINK) $(OUT)$@ md5.$(OBJ) $(ALLSTATIC) $(LDFLAGS) $(LIBS)

sha1$(EXE): sha1.cpp sha1.$(OBJ)
	$(LTLINK) $(LINK) $(OUT)$@ sha1.$(OBJ) $(ALLSTATIC) $(LDFLAGS) $(LIBS)

sha256$(EXE): sha256.cpp sha256.$(OBJ)
	$(LTLINK) $(LINK) $(OUT)$@ sha256.$(OBJ) $(ALLSTATIC) $(LDFLAGS) $(LIBS)

sha512$(EXE): sha512.cpp sha512.$(OBJ)
	$(LTLINK) $(LINK) $(OUT)$@ sha512.$(OBJ) $(ALLSTATIC) $(LDFLAGS) $(LIBS)

csvsax$(EXE): csvsax.cpp csvsax.$(OBJ)
	$(LTLINK) $(LINK) $(OUT)$@ csvsax.$(OBJ) $(ALLSTATIC) $(LDFLAGS) $(LIBS)

csvdom$(EXE): csvdom.cpp csvdom.$(OBJ)
	$(LTLINK) $(LINK) $(OUT)$@ csvdom.$(OBJ) $(ALLSTATIC) $(LDFLAGS) $(LIBS)

jsondom$(EXE): jsondom.cpp jsondom.$(OBJ)
	$(LTLINK) $(LINK) $(OUT)$@ jsondom.$(OBJ) $(ALLSTATIC) $(LDFLAGS) $(LIBS)

urlhttprequest$(EXE): urlhttprequest.cpp urlhttprequest.$(OBJ) cgi.cgi$(EXE)
	$(LTLINK) $(LINK) $(OUT)$@ urlhttprequest.$(OBJ) $(ALLSTATIC) $(LDFLAGS) $(LIBS)

cgi.cgi$(EXE): cgi.cpp cgi.$(OBJ)
	$(LTLINK) $(LINK) $(OUT)$@ cgi.$(OBJ) $(ALLSTATIC) $(LDFLAGS) $(LIBS)

headers.cgi$(EXE): headers.cpp headers.$(OBJ)
	$(LTLINK) $(LINK) $(OUT)$@ headers.$(OBJ) $(ALLSTATIC) $(LDFLAGS) $(LIBS)

multipart.cgi$(EXE): multipart.cpp multipart.$(OBJ)
	$(LTLINK) $(LINK) $(OUT)$@ multipart.$(OBJ) $(ALLSTATIC) $(LDFLAGS) $(LIBS)

app1/app2/pr.cgi$(EXE): pr.cpp pr.$(OBJ)
	$(LTLINK) $(LINK) $(OUT)$@ pr.$(OBJ) $(ALLSTATIC) $(LDFLAGS) $(LIBS)

inidom$(EXE): inidom.cpp inidom.$(OBJ)
	$(LTLINK) $(LINK) $(OUT)$@ inidom.$(OBJ) $(ALLSTATIC) $(LDFLAGS) $(LIBS)

propdom$(EXE): propdom.cpp propdom.$(OBJ)
	$(LTLINK) $(LINK) $(OUT)$@ propdom.$(OBJ) $(ALLSTATIC) $(LDFLAGS) $(LIBS)

mvcproperties$(EXE): mvcproperties.cpp mvcproperties.$(OBJ)
	$(LTLINK) $(LINK) $(OUT)$@ mvcproperties.$(OBJ) $(ALLSTATIC) $(LDFLAGS) $(LIBS)

mvcresult$(EXE): mvcresult.cpp mvcresult.$(OBJ)
	$(LTLINK) $(LINK) $(OUT)$@ mvcresult.$(OBJ) $(ALLSTATIC) $(LDFLAGS) $(LIBS)

wastebasket$(EXE): wastebasket.cpp wastebasket.$(OBJ)
	$(LTLINK) $(LINK) $(OUT)$@ wastebasket.$(OBJ) $(ALLSTATIC) $(LDFLAGS) $(LIBS)

aes128$(EXE): aes128.cpp aes128.$(OBJ)
	$(LTLINK) $(LINK) $(OUT)$@ aes128.$(OBJ) $(ALLSTATIC) $(LDFLAGS) $(LIBS)

aes192$(EXE): aes192.cpp aes192.$(OBJ)
	$(LTLINK) $(LINK) $(OUT)$@ aes192.$(OBJ) $(ALLSTATIC) $(LDFLAGS) $(LIBS)

aes256$(EXE): aes256.cpp aes256.$(OBJ)
	$(LTLINK) $(LINK) $(OUT)$@ aes256.$(OBJ) $(ALLSTATIC) $(LDFLAGS) $(LIBS)

singledes$(EXE): singledes.cpp singledes.$(OBJ)
	$(LTLINK) $(LINK) $(OUT)$@ singledes.$(OBJ) $(ALLSTATIC) $(LDFLAGS) $(LIBS)

tripledes$(EXE): tripledes.cpp tripledes.$(OBJ)
	$(LTLINK) $(LINK) $(OUT)$@ tripledes.$(OBJ) $(ALLSTATIC) $(LDFLAGS) $(LIBS)

pbkdf2$(EXE): pbkdf2.cpp pbkdf2.$(OBJ)
	$(LTLINK) $(LINK) $(OUT)$@ pbkdf2.$(OBJ) $(ALLSTATIC) $(LDFLAGS) $(LIBS)

dh$(EXE): dh.cpp dh.$(OBJ)
	$(LTLINK) $(LINK) $(OUT)$@ dh.$(OBJ) $(ALLSTATIC) $(LDFLAGS) $(LIBS)

arc4$(EXE): arc4.cpp arc4.$(OBJ)
	$(LTLINK) $(LINK) $(OUT)$@ arc4.$(OBJ) $(ALLSTATIC) $(LDFLAGS) $(LIBS)

bignumber$(EXE): bignumber.cpp bignumber.$(OBJ)
	$(LTLINK) $(LINK) $(OUT)$@ bignumber.$(OBJ) $(ALLSTATIC) $(LDFLAGS) $(LIBS)

table$(EXE): table.cpp table.$(OBJ)
	$(LTLINK) $(LINK) $(OUT)$@ table.$(OBJ) $(ALLSTATIC) $(LDFLAGS) $(LIBS)

templateengine$(EXE): templateengine.cpp templateengine.$(OBJ)
	$(LTLINK) $(LINK) $(OUT)$@ templateengine.$(OBJ) $(ALLSTATIC) $(LDFLAGS) $(LIBS)

scalar$(EXE): scalar.cpp scalar.$(OBJ)
	$(LTLINK) $(LINK) $(OUT)$@ scalar.$(OBJ) $(ALLSTATIC) $(LDFLAGS) $(LIBS)

sensitivevalue$(EXE): sensitivevalue.cpp sensitivevalue.$(OBJ)
	$(LTLINK) $(LINK) $(OUT)$@ sensitivevalue.$(OBJ) $(ALLSTATIC) $(LDFLAGS) $(LIBS)

resourcepool$(EXE): resourcepool.cpp resourcepool.$(OBJ)
	$(LTLINK) $(LINK) $(OUT)$@ resourcepool.$(OBJ) $(ALLSTATIC) $(LDFLAGS) $(LIBS)

domevents$(EXE): domevents.cpp domevents.$(OBJ)
	$(LTLINK) $(LINK) $(OUT)$@ domevents.$(OBJ) $(ALLSTATIC) $(LDFLAGS) $(LIBS)

locale$(EXE): locale.cpp locale.$(OBJ)
	$(LTLINK) $(LINK) $(OUT)$@ locale.$(OBJ) $(ALLSTATIC) $(LDFLAGS) $(LIBS)

iconvert$(EXE): iconvert.cpp iconvert.$(OBJ)
	$(LTLINK) $(LINK) $(OUT)$@ iconvert.$(OBJ) $(ALLSTATIC) $(LDFLAGS) $(LIBS)

collectionprint$(EXE): collectionprint.cpp collectionprint.$(OBJ)
	$(LTLINK) $(LINK) $(OUT)$@ collectionprint.$(OBJ) $(ALLSTATIC) $(LDFLAGS) $(LIBS)

server$(EXE): server.cpp server.$(OBJ) 
	$(LTLINK) $(LINK) $(OUT)$@ server.$(OBJ) $(ALLSTATIC) $(LDFLAGS) $(LIBS)

client$(EXE): client.cpp client.$(OBJ) 
	$(LTLINK) $(LINK) $(OUT)$@ client.$(OBJ) $(ALLSTATIC) $(LDFLAGS) $(LIBS)

server.pem:
	cd certificates $(AND) $(MAKE) clean all
	cp certificates/certificatechains/ca.pem .
	cp certificates/certificatechains/server.pem .
	cp certificates/certificatechains/client.pem .
	cp certificates/certificatechains/ca.pfx .
	cp certificates/certificatechains/server.pfx .
	cp certificates/certificatechains/client.pfx .
