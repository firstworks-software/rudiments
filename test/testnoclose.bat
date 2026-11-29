@echo off
setlocal

rem find librudiments.dll when run by hand
set "PATH=%CD%\..\src;%PATH%"

rem set the cgi environment
set "HTTP_COOKIE=cookievar1=cookieval1; cookievar2=cookieval2; cookievar3=cookieval3"
set "REQUEST_METHOD=GET"
rem Cmd cannot hold an empty variable, so an unset one stands for an empty one.
set "CONTENT_TYPE="
set "QUERY_STRING=var1=val1&var2=val2&var3=val3"
set "CONTENT_LENGTH=29"
set "SCRIPT_NAME=/app1/app2/pr.cgi"
set "PATH_INFO=/default/mod1/mod2/noclose.html"
rem A path with a regular expression character, such as ( or ^, fails in the template engine, not here.
set "DOCUMENT_ROOT=%CD%"
set "SERVER_NAME=localhost.localdomain"
rem Cmd cannot hold an empty variable, so an unset one stands for an empty one.
set "REMOTE_ADDR="

rem run the cgi, keeping stdout and stderr
app1\app2\pr.cgi.exe > testnoclose.out 2> testnoclose.err
set rc=%ERRORLEVEL%

rem compare stdout with the text before the segment
fc /b testnoclose.out testnoclose-stdout.txt > nul
set outrc=%ERRORLEVEL%

rem look for the error on stderr
findstr /l /c:"getBlockLength(segment1) failed: no end-of-block marker" testnoclose.err > nul
set errrc=%ERRORLEVEL%

rem clean up
del testnoclose.out testnoclose.err > nul 2>&1

if "%rc%"=="1" if "%outrc%"=="0" if "%errrc%"=="0" (
	echo testnoclose: success
	exit /b 0
)
echo testnoclose: failed (exit status %rc%, stdout match %outrc%, stderr match %errrc%)
exit /b 1
