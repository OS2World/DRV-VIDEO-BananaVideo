/* bvrotate (REXX), SPDX-License-Identifier: BSD-3-Clause
 * Copyright (c) 2026, Banana Video contributors
 * choose the screen direction for the next start of the Banana Video driver.
 *   bvrotate 90 | 270 | 0 [config-file]
 * Only the line SET BANANA_ROTATE= is added, changed or removed. The previous file is kept as
 * CONFIG.ROT beside it. Log: bvrotate.log beside it.
 */
parse arg how cfg
if cfg = '' then cfg = 'C:\CONFIG.SYS'
if how <> '90' & how <> '270' & how <> '0' then do
  say 'use: bvrotate 90 | 270 | 0'
  exit 2
end
base = left(cfg, lastpos('\', cfg))
log = base'bvrotate.log'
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
  if left(u, 18) = 'SET BANANA_ROTATE=' then iterate
  if u = 'SET C1=BANANAHW' then do
    found = found + 1
    if how <> '0' then out = out || 'SET BANANA_ROTATE=' || how || crlf
  end
  out = out || line || end_
end
if found <> 1 then call fail 'expected one line SET C1=BANANAHW, found' found '- nothing changed'

keep = base'CONFIG.ROT'
call put keep, data
call put cfg, out
if how = '0' then say 'Landscape chosen.'
else say 'Portrait chosen.'
say 'Shut down and start the computer again to see it.'
call lineout log, date() time() 'rotation' how 'ok'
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
