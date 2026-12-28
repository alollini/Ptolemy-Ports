# SPDX-License-Identifier: GPL-2.0-or-later
# drop.py WINDOW FILE...: drops files on a window, together, as a file manager does (XDND 5). lab.sh drop
import sys, time, urllib.parse
from Xlib import X, display, Xatom
from Xlib.protocol import event
d=display.Display(); w=int(sys.argv[1]); x=y=300; data=''.join('file://'+urllib.parse.quote(f)+'\r\n' for f in sys.argv[2:]).encode()
r=d.screen().root; me=r.create_window(0,0,10,10,0,X.CopyFromParent); A=d.intern_atom
sel,uri=A('XdndSelection'),A('text/uri-list'); me.set_selection_owner(sel,X.CurrentTime); t=d.create_resource_object('window',w)
def send(name,*v):
    v=(list(v)+[0]*5)[:5]; t.send_event(event.ClientMessage(window=t,client_type=A(name),data=(32,v)),event_mask=0); d.sync()
send('XdndEnter',me.id,5<<24,uri); send('XdndPosition',me.id,0,(x<<16)|y,0,A('XdndActionCopy'))
end=time.time()+15; dropped=0
while time.time()<end:
    while d.pending_events():
        e=d.next_event()
        if e.type==X.ClientMessage and e.client_type==A('XdndStatus') and not dropped: dropped=1; send('XdndDrop',me.id,0,X.CurrentTime)
        elif e.type==X.ClientMessage and e.client_type==A('XdndFinished'): print('finished'); sys.exit()
        elif e.type==X.SelectionRequest:
            p=e.property or e.target; ok=e.target==uri
            if ok: e.requestor.change_property(p,uri,8,data)
            e.requestor.send_event(event.SelectionNotify(time=e.time,requestor=e.requestor,selection=e.selection,target=e.target,property=p if ok else X.NONE)); d.flush()
    time.sleep(.02)
print('no end', dropped)
