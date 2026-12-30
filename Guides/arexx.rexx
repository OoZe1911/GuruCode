/* ARexx: control another application (editor, browser, Workbench...): read this first */

/* Work in this order:

   1. Find the commands of the application. Never guess them: each application has
      its own. The examples are for TurboText: put the name of yours instead.
      - Its drawer, if you do not know it (this takes a few seconds):
          List SYS: DIRS ALL P=#?TurboText#? LFORMAT "%p%n"
      - Its documentation, often a .guide file.
        If there is one, your next command is a Search in it, as below:
          List Work:TurboText ALL P=#?.(guide|doc|txt|html|hlp) LFORMAT "%p%n"
        For Workbench, TextEdit and MultiView:
          List SYS:Locale/Help ALL P=#?(arexx|rexx)#? LFORMAT "%p%n"
      - In a long file, find the line first, then read from that line. In a .guide
        file each page starts with @node, and each command often has its page.
        Search takes one text only:
          Search TurboText.guide "node arexx"
          Search TurboText.guide "node save"
      - If there is none, read the scripts that came with the application. They are
        ARexx too and show its port and its real commands. Their extension is
        often the name of the application, as in Crop.TurboText:
          List Work:TurboText ALL P=(#?rexx#?|#?rx|#?.TurboText) LFORMAT "%p%n"
        Then find those that hold a word of what you want to do, and read one:
          Search Work:TurboText/ItsScripts "size" QUIET
        Never search the whole drawer of the application: it takes minutes.
      - No such script either? Look on the internet, or say that you did not find them.
   2. List the ports of the running applications: rx "say show('P',,'0A'x)"
      A port name has its own capitals, and often a number: TEXTEDIT.1
      An application that was already open may hold work of the user: never write
      in it, close it or save over it without asking.
   3. Write a script to T: from the example below, and run it: rx T:temp.rexx
      Some applications put their answer in a variable of their own instead of
      result: the scripts that came with them show it.
      Its first line must be a comment, or you get "Program not found".
      RexxMast already runs: no need to check.

   This example works. It opens TextEdit, types a line, reads it back and saves it.
   Always limit the time spent waiting, as here: a loop without end blocks all. */

options results
port = 'TEXTEDIT.1'
if ~show('P', port) then do
  address command 'Run >NIL: <NIL: SYS:Tools/TextEdit'
  do i = 1 to 10 while ~show('P', port)
    address command 'Wait 1'
  end
end
if ~show('P', port) then do
  say 'No port' port
  exit 20
end

address value port
call send 'TEXT Hello'
say 'The line is now:' send('GETLINE')
call send 'SAVEAS NAME RAM:hello.txt'       /* with a name: no window that waits */
exit 0

/* Sends one command to the application. Returns its answer, or stops. */
send:
  parse arg line
  drop result
  line
  if rc ~= 0 then do
    say 'Refused, code' rc':' line
    exit 10
  end
  if symbol('result') = 'VAR' then return result
  return ''
