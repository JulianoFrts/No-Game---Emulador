"""Bounded Windows IP-layer capture; no driver install or client injection.

RCVALL_IPLEVEL=3 avoids adapter promiscuous mode. Only TCP records involving
the explicit server IP are written. Always disable capture when closing.
"""
import argparse,datetime,json,pathlib,socket,struct,time,traceback
def block(kind,payload):
    payload+=b'\0'*((-len(payload))%4);size=len(payload)+12
    return struct.pack('<II',kind,size)+payload+struct.pack('<I',size)
def capture(bind,server,seconds,root):
    root.mkdir(parents=True,exist_ok=True);tag=datetime.datetime.now().strftime('%Y%m%d-%H%M%S')
    path=root/('ip-'+tag+'.pcapng');state=root/'ip-capture-state.json';stop=root/('STOP-IP-'+tag)
    s=None;count=0;status={'state':'starting','capture':str(path),'stop_file':str(stop),'bind':bind,'server':server}
    def save():state.write_text(json.dumps(status,indent=2),encoding='utf-8')
    try:
        s=socket.socket(socket.AF_INET,socket.SOCK_RAW,socket.IPPROTO_IP)
        s.bind((bind,0));s.settimeout(.5);s.setsockopt(socket.SOL_SOCKET,socket.SO_RCVBUF,4*1024*1024)
        s.ioctl(socket.SIO_RCVALL,3)
        with path.open('wb') as f:
            f.write(block(0x0a0d0d0a,struct.pack('<IHHq',0x1a2b3c4d,1,0,-1)))
            f.write(block(1,struct.pack('<HHI',101,0,65535)));f.flush()
            status['state']='capturing';save();started=time.monotonic();remote=socket.inet_aton(server)
            while time.monotonic()-started<seconds and not stop.exists():
                try:b=s.recv(65535)
                except socket.timeout:continue
                if len(b)<20 or b[0]>>4!=4 or b[9]!=6:continue
                if b[12:16]!=remote and b[16:20]!=remote:continue
                size=struct.unpack_from('>H',b,2)[0]
                if size>len(b) or size<20:continue
                b=b[:size];stamp=time.time_ns()//1000
                f.write(block(6,struct.pack('<IIIII',0,stamp>>32,stamp&0xffffffff,len(b),len(b))+b));f.flush();count+=1
        status['state']='complete';status['packets']=count;save()
    except Exception:status['state']='error';status['error']=traceback.format_exc();save()
    finally:
        if s:
            try:s.ioctl(socket.SIO_RCVALL,0)
            finally:s.close()
if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('--bind',required=True);p.add_argument('--server',required=True);p.add_argument('--seconds',type=int,default=240);p.add_argument('--root',type=pathlib.Path,required=True);a=p.parse_args();capture(a.bind,a.server,a.seconds,a.root)
