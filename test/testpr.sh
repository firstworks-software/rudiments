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

PATH_INFO="/default/mod1/mod2/pr.html"
export PATH_INFO

PWD="`pwd`/app1/app2"
export PWD

DOCUMENT_ROOT="`pwd`"
export DOCUMENT_ROOT

SERVER_NAME="localhost.localdomain"
export SERVER_NAME

REMOTE_ADDR=127.0.0.1
export REMOTE_ADDR

HTTP_REFERER="http://www.firstworks.com"
export HTTP_REFERER

# run the cgi, keeping stdout and stderr
./app1/app2/pr.cgi > testpr.out 2> testpr.err
rc=$?

# compare stdout, without the lines that hold a path, with the expected text
sed -e '/^DOCUMENT_ROOT=/d' -e '/^application=/d' -e '/^applicationPath=/d' -e '/^programPath=/d' -e '/^skinPath=/d' -e '/^module=/d' -e '/^modulePath=/d' -e '/^pagePath=/d' testpr.out > testpr.rest
cmp -s testpr.rest testpr-stdout.txt
outrc=$?

# compare the lines that hold a path with the paths built from the current directory
sed -n -e '/^DOCUMENT_ROOT=/p' -e '/^application=/p' -e '/^applicationPath=/p' -e '/^programPath=/p' -e '/^skinPath=/p' -e '/^module=/p' -e '/^modulePath=/p' -e '/^pagePath=/p' testpr.out > testpr.paths
printf '%s\n' "DOCUMENT_ROOT=$DOCUMENT_ROOT" "application=app1/app2" "applicationPath=$DOCUMENT_ROOT/app1/app2" "programPath=$DOCUMENT_ROOT/app1/app2/pr.cgi" "skinPath=$DOCUMENT_ROOT/app1/app2/default" "module=mod1/mod2" "modulePath=$DOCUMENT_ROOT/app1/app2/default/mod1/mod2" "pagePath=$DOCUMENT_ROOT/app1/app2/default/mod1/mod2/pr.html" > testpr.want
cmp -s testpr.paths testpr.want
pathrc=$?

# stderr must be empty
errrc=0
if ( test -s testpr.err )
then
	errrc=1
fi

# clean up
rm -f testpr.out testpr.err testpr.rest testpr.paths testpr.want

if ( test "$rc" = "0" && test "$outrc" = "0" && test "$pathrc" = "0" && test "$errrc" = "0" )
then
	echo "testpr: success"
	exit 0
fi
echo "testpr: failed (exit status $rc, stdout match $outrc, path match $pathrc, stderr $errrc)"
exit 1
