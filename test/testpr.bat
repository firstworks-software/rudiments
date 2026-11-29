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
set "PATH_INFO=/default/mod1/mod2/pr.html"
set "PWD=%CD%\app1\app2"
rem A path with a regular expression character, such as ( or ^, fails in the template engine, not here.
set "DOCUMENT_ROOT=%CD%"
set "SERVER_NAME=localhost.localdomain"
set "REMOTE_ADDR=127.0.0.1"
set "HTTP_REFERER=http://www.firstworks.com"

rem run the cgi, keeping stdout and stderr
app1\app2\pr.cgi.exe > testpr.out 2> testpr.err
set rc=%ERRORLEVEL%

rem compare stdout, without the lines that hold a path, with the expected text
findstr /v /b /l /c:"DOCUMENT_ROOT=" /c:"application=" /c:"applicationPath=" /c:"programPath=" /c:"skinPath=" /c:"module=" /c:"modulePath=" /c:"pagePath=" testpr.out > testpr.rest
fc /b testpr.rest testpr-stdout.txt > nul
set outrc=%ERRORLEVEL%

rem compare the lines that hold a path with the paths built from the current directory
findstr /b /l /c:"DOCUMENT_ROOT=" /c:"application=" /c:"applicationPath=" /c:"programPath=" /c:"skinPath=" /c:"module=" /c:"modulePath=" /c:"pagePath=" testpr.out > testpr.paths
rem The engine joins directories with the OS separator, a backslash on Windows, so application= and module= hold one.
set "w1=DOCUMENT_ROOT=%CD%"
set "w2=application=app1\app2"
set "w3=applicationPath=%CD%\app1\app2"
set "w4=programPath=%CD%\app1\app2\pr.cgi"
set "w5=skinPath=%CD%\app1\app2\default"
set "w6=module=mod1\mod2"
set "w7=modulePath=%CD%\app1\app2\default\mod1\mod2"
set "w8=pagePath=%CD%\app1\app2\default\mod1\mod2\pr.html"
rem write the lines from variables, so & and ^ in the path stay literal
setlocal enabledelayedexpansion
>testpr.want echo !w1!
>>testpr.want echo !w2!
>>testpr.want echo !w3!
>>testpr.want echo !w4!
>>testpr.want echo !w5!
>>testpr.want echo !w6!
>>testpr.want echo !w7!
>>testpr.want echo !w8!
endlocal
fc testpr.paths testpr.want > nul
set pathrc=%ERRORLEVEL%

rem Fc compares text and ignores CR, so check the line ends by size: echo adds 8 CRs.
set paths=0
set want=0
for %%f in (testpr.paths) do set paths=%%~zf
for %%f in (testpr.want) do set want=%%~zf
set /a lfdiff=%want%-%paths%

rem stderr must be empty
set errsize=x
for %%f in (testpr.err) do set errsize=%%~zf

rem clean up
del testpr.out testpr.err testpr.rest testpr.paths testpr.want > nul 2>&1

if "%rc%"=="0" if "%outrc%"=="0" if "%pathrc%"=="0" if "%lfdiff%"=="8" if "%errsize%"=="0" (
	echo testpr: success
	exit /b 0
)
echo testpr: failed (exit status %rc%, stdout match %outrc%, path match %pathrc%, path line ends %lfdiff% (want 8), stderr size %errsize%)
exit /b 1
