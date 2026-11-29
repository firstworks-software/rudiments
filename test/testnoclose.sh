HTTP_COOKIE="cookievar1=cookieval1; cookievar2=cookieval2; cookievar3=cookieval3"
export HTTP_COOKIE

REQUEST_METHOD="GET"
export REQUEST_METHOD

CONTENT_TYPE=
export CONTENT_TYPE

QUERY_STRING="var1=val1&var2=val2&var3=val3"
export QUERY_STRING

CONTENT_LENGTH="29"
export CONTENT_LENGTH

SCRIPT_NAME="/app1/app2/pr.cgi"
export SCRIPT_NAME

PATH_INFO="/default/mod1/mod2/noclose.html"
export PATH_INFO

DOCUMENT_ROOT="`pwd`"
export DOCUMENT_ROOT

SERVER_NAME="localhost.localdomain"
export SERVER_NAME

REMOTE_ADDR=
export REMOTE_ADDR

# run the cgi, keeping stdout and stderr
./app1/app2/pr.cgi > testnoclose.out 2> testnoclose.err
rc=$?

# compare stdout with the text before the segment
printf 'Content-type: text/html\r\n\r\n<html>\n<head>\n<title>Test Page</title>\n</head>\n<body bgcolor="white">\n\n' | cmp -s - testnoclose.out
outrc=$?

# look for the error on stderr
grep "getBlockLength(segment1) failed: no end-of-block marker" testnoclose.err > /dev/null
errrc=$?

# clean up
rm -f testnoclose.out testnoclose.err

if ( test "$rc" = "1" && test "$outrc" = "0" && test "$errrc" = "0" )
then
	echo "testnoclose: success"
	exit 0
fi
echo "testnoclose: failed (exit status $rc, stdout match $outrc, stderr match $errrc)"
exit 1
