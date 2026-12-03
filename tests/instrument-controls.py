from pathlib import Path
import re,sys
s=Path(sys.argv[1]).read_text()
if '#include "export-trace.h"' not in s:s=s.replace('#include "kaarne/ui.h"','#include "kaarne/ui.h"\n#include "export-trace.h"')
# GCC cleanup guarantees balanced trace records, including early returns.
rules={
'button':('r','kind','0','f'),'icon_button':('r','icon','0','f'),'checkbox':('r','0','0','f'),
'radio':('r','0','0','f'),'switch':('r','0','0','f'),'field':('r','0','0','f'),
'dropdown':('r','expanded','0','f'),'option':('r','0','0','f'),'segment':('r','0','0','f'),
'row':('r','sub&&*sub','0','f'),'progress':('r','value','maximum','0'),'slider':('r','value','maximum','f'),
'scrollbar':('r','axis','position','f'),'pagination':('r','index','count','f'),'status':('r','state','0','0'),
'dialog':('r','0','0','0'),'edit_field':('r','0','0','flags'),'icon_native':('r','icon','col','0'),
'wifi_status':('r','bars','state','0'),'light_status':('r','on','ink','0'),'round_control':('r','kind','0','flags'),
'battery':('(KuRect){x,y,74,62}','percent','(charging?1:0)|(full?2:0)','0')}
for name,(r,a,b,f) in rules.items():
 pattern=r'(void ku_'+name+r'\([^\n]*\)\s*\{)'
 s,n=re.subn(pattern,lambda m:m[0]+'\n    int trace_guard __attribute__((cleanup(trace_control_end)))=trace_control_begin(c,"'+name+'",'+r+','+a+','+b+','+f+');',s)
 if n>1:raise RuntimeError(name)
Path(sys.argv[2]).write_text(s)
