"""Offline, fail-closed PCAPNG/TCP decoder using NetLib/Keychain.c's algorithm.

No network, process hooks, credentials, session replay, or server changes.
Packet bodies are excluded from the JSON catalogue except connect/version.
"""
import argparse,collections,hashlib,ipaddress,json,pathlib,struct
MASK=0xffffffff
def u32(b,p=0):return struct.unpack_from('<I',b,p)[0]

def parse_pcapng(data):
    pos=0;endian='<';interfaces=[]
    while pos<len(data):
        if len(data)-pos<12:raise ValueError('truncated PCAPNG block')
        if data[pos:pos+4]==b'\x0a\x0d\x0d\x0a':
            bom=data[pos+8:pos+12]
            if bom==b'\x4d\x3c\x2b\x1a':endian='<'
            elif bom==b'\x1a\x2b\x3c\x4d':endian='>'
            else:raise ValueError('invalid PCAPNG byte order')
            interfaces=[]
        kind,size=struct.unpack_from(endian+'II',data,pos)
        if size<12 or size%4 or pos+size>len(data) or struct.unpack_from(endian+'I',data,pos+size-4)[0]!=size:raise ValueError('invalid PCAPNG block size')
        body=data[pos+8:pos+size-4]
        if kind==1:
            if len(body)<8:raise ValueError('short interface')
            link=struct.unpack_from(endian+'H',body)[0];scale=1e-6;opt=8
            while opt+4<=len(body):
                code,n=struct.unpack_from(endian+'HH',body,opt);opt+=4
                if code==0:break
                value=body[opt:opt+n]
                if len(value)!=n:raise ValueError('truncated interface option')
                if code==9 and n==1:scale=(2**-(value[0]&127)) if value[0]&128 else 10**-value[0]
                opt+=(n+3)//4*4
            interfaces.append((link,scale))
        elif kind==6:
            if len(body)<20:raise ValueError('short enhanced packet')
            interface,hi,lo,cap,wire=struct.unpack_from(endian+'IIIII',body)
            if interface>=len(interfaces) or cap>len(body)-20 or cap!=wire:raise ValueError('truncated packet or invalid interface')
            link,scale=interfaces[interface]
            yield {'link_type':link,'timestamp':((hi<<32)|lo)*scale,'data':body[20:20+cap]}
        pos+=size

def tcp_packet(packet):
    b=packet['data'];link=packet['link_type'];off=0
    # PktMon can also export bare IPv4 with link type 1 (capture of 17/11, VPN/virtual adapter): the IPv4 total length is the whole packet
    if link==1 and len(b)>=20 and b[0]>>4==4 and 20<=(b[0]&15)*4 and struct.unpack_from('>H',b,2)[0]==len(b):link=101
    if link==1:
        if len(b)<14:return
        eth=struct.unpack_from('>H',b,12)[0];off=14
        while eth in (0x8100,0x88a8):
            if len(b)<off+4:return
            eth=struct.unpack_from('>H',b,off+2)[0];off+=4
        if eth!=0x0800:
            # PktMon on native Wi-Fi can export 802.11 bytes with link type 1.
            control=struct.unpack_from('<H',b)[0]
            if ((control>>2)&3)!=2:return
            hdr=24+(6 if control&0x300==0x300 else 0)+(2 if control&0x80 else 0)
            if control&0x80 and control&0x8000:hdr+=4
            if b[hdr:hdr+8]!=b'\xaa\xaa\x03\0\0\0\x08\0':return
            off=hdr+8
    elif link not in (101,228):return
    if len(b)<off+20 or b[off]>>4!=4 or b[off+9]!=6:return
    ihl=(b[off]&15)*4;total=struct.unpack_from('>H',b,off+2)[0]
    if ihl<20 or total<ihl+20 or off+total>len(b):raise ValueError('truncated IPv4/TCP')
    if struct.unpack_from('>H',b,off+6)[0]&0x3fff:raise ValueError('fragmented IPv4 is not supported')
    ip1=str(ipaddress.IPv4Address(b[off+12:off+16]));ip2=str(ipaddress.IPv4Address(b[off+16:off+20]))
    p=off+ihl;port1,port2,seq=struct.unpack_from('>HHI',b,p);hlen=(b[p+12]>>4)*4;flags=b[p+13]
    if hlen<20 or p+hlen>off+total:raise ValueError('bad TCP header')
    return {'source':(ip1,port1),'destination':(ip2,port2),'sequence':seq,'flags':flags,'data':b[p+hlen:off+total],'timestamp':packet['timestamp']}

def reassemble(segments,start):
    ordered=sorted((((seq-start)&MASK),data) for seq,data in segments)
    out=bytearray()
    for pos,data in ordered:
        if pos>len(out):raise ValueError('TCP gap at '+str(len(out)))
        overlap=min(len(data),len(out)-pos)
        if out[pos:pos+overlap]!=data[:overlap]:raise ValueError('TCP retransmission conflict')
        out.extend(data[overlap:])
    return bytes(out)

def make_keys(seed=0x8f54c37b):
    keys=[]
    for _ in range(0x4000):
        first=(seed*0x2f6b6f5+0x14698b7)&MASK
        low=((((first>>16)*0x27f41c3+0xb327bd)&MASK)>>16)
        seed=(first*0x2f6b6f5+0x14698b7)&MASK
        high=(((seed>>16)*0x27f41c3+0xb327bd)&MASK)&0xffff0000
        keys.append(high|low)
    return keys

def server_length(data,keys):
    if len(data)<4:return None
    header=u32(data)^0x7ab38cf1;sig=header&65535
    if sig==0xb7e2:return header>>16
    if sig==0xc8f3:
        if len(data)<8:return None
        return ((header>>16)|((u32(data,4)^keys[u32(data)&0x3fff])<<16))&MASK
    raise ValueError('unrecognized encrypted S2C signature '+hex(sig))

def decode_server_packet(data,keys):
    n=server_length(data,keys)
    if n is None or n!=len(data) or n<6 or n>16*1024*1024:raise ValueError('invalid S2C frame length')
    out=bytearray(data);key=keys[u32(data)&0x3fff];struct.pack_into('<I',out,0,u32(data)^0x7ab38cf1)
    for p in range(4,n,4):
        chunk=data[p:p+4];word=int.from_bytes(chunk,'little')
        plain=(word^key).to_bytes(4,'little');out[p:p+len(chunk)]=plain[:len(chunk)]
        key=keys[word&0x3fff]
    return bytes(out)

def server_frames(data,keys):
    frames=[];pos=0
    while pos<len(data):
        n=server_length(data[pos:],keys)
        if n is None or n<6 or pos+n>len(data):raise ValueError('incomplete S2C frame at '+str(pos))
        plain=decode_server_packet(data[pos:pos+n],keys);extended=struct.unpack_from('<H',plain)[0]==0xc8f3
        frames.append((struct.unpack_from('<H',plain,6 if extended else 4)[0],plain));pos+=n
    return frames

def client_frames(data,keys,seed):
    # The first CONNECT is unseeded; following packets use the server's CONNECT seed.
    pos=0;step=0;mul=1;header_xor=0xeb7e2;table=keys;frames=[]
    while pos<len(data):
        if len(data)-pos<4:raise ValueError('short C2S header')
        cipher=data[pos:];header=u32(cipher)^header_xor
        # The real client randomizes its initial table index (VA 0x140440680).
        # The server already treats its first CONNECT as a fixed fourteen bytes.
        if pos and header&65535!=0xb7e2:raise ValueError('C2S header does not match negotiated keys')
        n=14 if pos==0 else header>>16
        if n<10 or pos+n>len(data):raise ValueError('incomplete C2S frame')
        frame=cipher[:n];out=bytearray(frame);struct.pack_into('<I',out,0,(n<<16)|0xb7e2);out[4:8]=b'\0'*4
        key=table[(u32(frame)&0x3fff)*mul]
        for p in range(8,n,4):
            chunk=frame[p:p+4];word=int.from_bytes(chunk,'little');out[p:p+len(chunk)]=(word^key).to_bytes(4,'little')[:len(chunk)];key=table[(word&0x3fff)*mul]
        opcode=struct.unpack_from('<H',out,8)[0];frames.append((opcode,bytes(out)));pos+=n
        if len(frames)==1:
            # World CONNECT uses opcode 140 (verified in 20261125-174753 capture).
            if opcode not in (101,140,401):raise ValueError('initial frame is not CONNECT')
            if seed is None:
                if pos==len(data):return frames
                raise ValueError('CONNECT seed absent; cannot decode remainder')
            table=keys+make_keys(seed[0]);step=(seed[1]-1)&0x3fff;mul=2
        else:step=(step+1)&0x3fff
        header_xor=table[step*mul]
    return frames

def parse_server_list(data):
    if len(data)<7 or struct.unpack_from('<H',data,4)[0]!=121:raise ValueError('not a server list')
    if struct.unpack_from('<H',data,2)[0]!=len(data):raise ValueError('server list length mismatch')
    offset=7;servers=[]
    for _ in range(data[6]):
        if offset+9>len(data):raise ValueError('short server record')
        sid,flags,count=struct.unpack_from('<IIB',data,offset);offset+=9;worlds=[]
        for _ in range(count):
            if offset+103>len(data):raise ValueError('short world record')
            w=data[offset:offset+103];host=w[28:93].split(b'\0',1)[0].decode('ascii')
            worlds.append({'server':w[0],'world':w[1],'players':struct.unpack_from('<H',w,2)[0],'capacity':struct.unpack_from('<H',w,26)[0],'host':host,'port':struct.unpack_from('<H',w,93)[0],'type':u32(w,95)})
            offset+=103
        servers.append({'server':sid,'flags':flags,'worlds':worlds})
    if offset!=len(data):raise ValueError('unexplained server list bytes')
    return servers

def catalogue(path):
    groups={};issues=[]
    for packet in parse_pcapng(path.read_bytes()):
        tcp=tcp_packet(packet)
        if not tcp:continue
        a,b=tcp['source'],tcp['destination']
        def server_port(n):return 38100<=n<=38199 or 63100<=n<=63199
        if not (server_port(a[1]) or server_port(b[1])):continue
        server=a if server_port(a[1]) else b;client=b if server==a else a
        key=(client,server)
        if key not in groups:groups[key]={'s2c':[],'c2s':[],'starts':{},'time':tcp['timestamp']}
        g=groups[key];direction='s2c' if a==server else 'c2s'
        seq=(tcp['sequence']+bool(tcp['flags']&2))&MASK
        if tcp['flags']&2:g['starts'][direction]=seq
        if tcp['data']:g[direction].append((seq,tcp['data']))
    keys=make_keys();flows=[]
    for (client,server),g in groups.items():
        result={'client':client,'server':server,'start':g['time'],'packets':[]};seed=None
        for direction in ['s2c','c2s']:
            try:
                if not g[direction]:continue
                start=g['starts'].get(direction,g[direction][0][0])
                if direction not in g['starts']:result.setdefault('capture_notes',[]).append(direction+': TCP SYN absent; protocol CONNECT required to establish cipher state')
                ordered=sorted((((seq-start)&MASK),data) for seq,data in g[direction]);prefix=[];end=0
                for offset,payload in ordered:
                    if offset>end:
                        result.setdefault('errors',[]).append(direction+': TCP gap at '+str(end)+'; decoding only preceding contiguous bytes');break
                    prefix.append(((start+offset)&MASK,payload));end=max(end,offset+len(payload))
                wire=reassemble(prefix,start)
                frames=server_frames(wire,keys) if direction=='s2c' else client_frames(wire,keys,seed)
                for opcode,plain in frames:
                    row={'direction':direction,'opcode':opcode,'size':len(plain),'sha256':hashlib.sha256(plain).hexdigest()}
                    # World CONNECT (opcode 140, 20261125-174753 capture) uses the same seed layout as 101/401.
                    if direction=='s2c' and opcode in (101,140,401) and len(plain)>=18:
                        xor_key,auth_key,connection_id,index=struct.unpack_from('<IIHH',plain,6);seed=(xor_key,index)
                        row['negotiation']={'xor_seed':xor_key,'key_index':index,'connection_id':connection_id}
                    if opcode==122:
                        offset=6 if direction=='s2c' else 10
                        row['version_fields']=[u32(plain,p) for p in range(offset,len(plain)-3,4)]
                    result['packets'].append(row)
            except ValueError as exc:result.setdefault('errors',[]).append(direction+': '+str(exc))
        flows.append(result)
    return {'capture':str(path),'capture_sha256':hashlib.sha256(path.read_bytes()).hexdigest(),'cipher_profile':'EP35 NetLib; EP42 compatibility measured per decoded frame','flows':flows,'limitations':['IPv4 TCP; SYN absence is explicit. Gaps are never filled and prevent decoding later stateful C2S traffic.','Metadata only; no login plaintext or credentials exported.','A protocol catalogue does not constitute a compatible emulator.']}

if __name__=='__main__':
    ap=argparse.ArgumentParser();ap.add_argument('capture',type=pathlib.Path);ap.add_argument('--output',required=True,type=pathlib.Path);a=ap.parse_args()
    result=catalogue(a.capture);a.output.write_text(json.dumps(result,indent=2),encoding='utf-8');print(json.dumps({'flows':len(result['flows']),'decoded_packets':sum(len(f['packets']) for f in result['flows']),'flows_with_errors':sum(bool(f.get('errors')) for f in result['flows'])}))
