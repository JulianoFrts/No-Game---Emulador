import struct,unittest
from capture_protocol import parse_pcapng,reassemble,decode_server_packet,make_keys,tcp_packet,client_frames,parse_server_list

def block(kind,payload):
    payload+=b'\0'*((-len(payload))%4)
    return struct.pack('<II',kind,len(payload)+12)+payload+struct.pack('<I',len(payload)+12)

class CaptureTests(unittest.TestCase):
    def test_channel_list_uses_existing_packed_layout_and_rejects_truncation(self):
        world=bytearray(103);world[0:2]=bytes([1,3]);world[28:38]=b'127.0.0.1\0';struct.pack_into('<H',world,93,38123)
        data=struct.pack('<HHHB',0xb7e2,119,121,1)+struct.pack('<IIB',1,0,1)+world
        result=parse_server_list(data)
        self.assertEqual(result[0]['worlds'][0]['host'],'127.0.0.1');self.assertEqual(result[0]['worlds'][0]['port'],38123)
        with self.assertRaises(ValueError):parse_server_list(data[:-1])
    def test_cipher_matches_existing_emulator_c_reference(self):
        plain=decode_server_packet(bytes.fromhex('133ba97ae1e99b2a624c2e050cde452fecdfcb2ab69dff432754'),make_keys())
        self.assertEqual(plain,bytes.fromhex('e2b71a0065007856341221436587040007000200000004000000'))
        frames=client_frames(bytes.fromhex('00000000d13144d2d13cc06e8f3bcb067860bf4924143763b0e2818b1ce23018963b5e2861acbfff'),make_keys(),(0x12345678,7))
        self.assertEqual([op for op,b in frames],[101,122]);self.assertEqual(struct.unpack_from('<I',frames[1][1],10)[0],681)
    def test_pktmon_native_wifi_labelled_as_ethernet(self):
        ip=bytearray(20);ip[0]=0x45;ip[9]=6;struct.pack_into('>H',ip,2,43);ip[12:16]=bytes([10,0,0,1]);ip[16:20]=bytes([10,0,0,2])
        tcp=bytearray(20);struct.pack_into('>HHI',tcp,0,38111,50000,123);tcp[12]=0x50;tcp[13]=0x18
        wifi=bytes.fromhex('880238001091d1246166b4b2e97062f500ff6f0c8ff580810000aaaa030000000800')
        packet=tcp_packet({'data':wifi+ip+tcp+b'abc','link_type':1,'timestamp':1.5})
        self.assertEqual(packet['data'],b'abc');self.assertEqual(packet['source'],('10.0.0.1',38111))
    def test_pcapng_preserves_full_packet_and_timestamp(self):
        section=block(0x0a0d0d0a,struct.pack('<IHHq',0x1a2b3c4d,1,0,-1))
        interface=block(1,struct.pack('<HHI',1,0,65535))
        enhanced=block(6,struct.pack('<IIIII',0,0,1500000,5,5)+b'hello')
        packets=list(parse_pcapng(section+interface+enhanced))
        self.assertEqual(packets,[{'link_type':1,'timestamp':1.5,'data':b'hello'}])
    def test_reassembly_orders_retransmissions_and_handles_sequence_wrap(self):
        self.assertEqual(reassemble([(0xfffffffc,b'abcd'),(0,b'efgh'),(0xfffffffe,b'cdef')],0xfffffffc),b'abcdefgh')
    def test_reassembly_rejects_gap_and_conflicting_retransmission(self):
        with self.assertRaisesRegex(ValueError,'gap'):reassemble([(10,b'ab'),(14,b'ef')],10)
        with self.assertRaisesRegex(ValueError,'conflict'):reassemble([(10,b'abcd'),(12,b'XX')],10)
    def test_plaintext_is_not_mistaken_for_encrypted_server_packet(self):
        with self.assertRaises(ValueError):decode_server_packet(bytes.fromhex('e2b706006500'),make_keys())
    def test_truncated_capture_is_rejected(self):
        with self.assertRaises(ValueError):list(parse_pcapng(b'\x0a\x0d\x0d\x0a\x1c\0\0\0'))

if __name__=='__main__':unittest.main()
