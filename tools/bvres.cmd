/* bvres (REXX), SPDX-License-Identifier: BSD-3-Clause
 * Copyright (c) 2026, Banana Video contributors
 * choose the screen size for the next start of the Banana Video driver.
 *   bvres native | 1680x1050 | ... [config-file]
 * Only the lines SET BANANA_MODE= and SET BANANA_ROTATE= are added or removed. The previous file
 * is kept as CONFIG.RES beside it. Log: bvres.log beside it.
 */
parse arg how cfg
if cfg = '' then cfg = 'C:\CONFIG.SYS'
how = translate(how, 'x', 'X')
parse var how w 'x' h
if how <> 'native' & \(datatype(w, 'W') & datatype(h, 'W')) then do
  say 'use: bvres native | widthxheight'
  exit 2
end
base = left(cfg, lastpos('\', cfg))
log = base'bvres.log'
if stream(cfg, 'c', 'query exists') = '' then call fail 'no' cfg
size = stream(cfg, 'c', 'query size')
data = charin(cfg, 1, size)
call stream cfg, 'c', 'close'
crlf = '0d0a'x

out = ''
found = 0
rest = data
do while rest <> ''
  p = pos(crlf, rest)
  if p = 0 then do
    line = rest; rest = ''; end_ = ''
  end
  else do
    line = left(rest, p - 1); rest = substr(rest, p + 2); end_ = crlf
  end
  u = translate(strip(line))
  if left(u, 16) = 'SET BANANA_MODE=' then iterate
  if left(u, 18) = 'SET BANANA_ROTATE=' then iterate
  if u = 'SET C1=BANANAHW' then do
    found = found + 1
    if how <> 'native' then out = out || 'SET BANANA_MODE=' || how || crlf
  end
  out = out || line || end_
end
if found <> 1 then call fail 'expected one line SET C1=BANANAHW, found' found '- nothing changed'

call put base'CONFIG.RES', data
call put cfg, out
if how = 'native' then say 'The full size of the panel chosen.'
else say how 'chosen.'
say 'Shut down and start the computer again to see it.'
call lineout log, date() time() 'size' how 'ok'
call lineout log
exit 0

put: procedure
  parse arg name, text
  '@if exist "'name'" del "'name'"'
  if charout(name, text, 1) <> 0 then do
    say 'could not write' name
    exit 1
  end
  call stream name, 'c', 'close'
  return

fail:
  parse arg why
  say why
  call lineout log, date() time() why
  call lineout log
  exit 1
