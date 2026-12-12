#include <CoreLib/DBSync.h>

static void test_state(void) {
    DBSyncState state={0}; UInt32 mask=0,priority=0;
    UInt32 first=DBSyncBegin(&state,3,4,100);
    assert(first!=0 && DBSyncBegin(&state,1,1,101)==0);
    assert(!DBSyncComplete(&state,first+1,0,&mask,&priority));
    assert(state.PendingMask==3);
    assert(DBSyncComplete(&state,first,2,&mask,&priority));
    assert(mask==2 && priority==4 && state.PendingMask==0);
    UInt32 second=DBSyncBegin(&state,7,2,200);
    assert(!DBSyncRecover(&state,299,100,true,&mask,&priority));
    assert(DBSyncRecover(&state,300,100,true,&mask,&priority));
    assert(mask==7 && priority==2);
    UInt32 third=DBSyncBegin(&state,1,1,301);
    assert(third!=second);
    assert(!DBSyncComplete(&state,second,0,&mask,&priority));
    assert(state.PendingMask==1);
    assert(DBSyncComplete(&state,third,0,&mask,&priority));
    assert(mask==0 && priority==0);
    DBSyncBegin(&state,8,2,500);
    assert(DBSyncRecover(&state,501,100,false,&mask,&priority));
    assert(mask==8 && priority==2);
    state.Sequence=UINT32_MAX;
    assert(DBSyncBegin(&state,1,1,600)==1);
}

/* Same calls and order used by WorldSvr ServerSyncDB / OnWorldDBSync. */
static void test_success(void) {
    DBSyncState state={0}; UInt32 mask=3,priority=1;
    UInt32 sequence=DBSyncSend(&state,&mask,&priority,10);
    assert(sequence && mask==0 && priority==0);
    assert(DBSyncSend(&state,&mask,&priority,11)==0);
    assert(DBSyncAcknowledge(&state,&mask,&priority,sequence,0));
    assert(mask==0 && priority==0 && state.PendingMask==0);
}

static void test_failure(void) {
    DBSyncState state={0}; UInt32 mask=1|4,priority=2;
    UInt32 sequence=DBSyncSend(&state,&mask,&priority,10);
    assert(DBSyncAcknowledge(&state,&mask,&priority,sequence,4|8));
    assert(mask==4 && priority==2);
    assert(DBSyncSend(&state,&mask,&priority,20)==sequence+1);
}

static void test_changes_while_pending(void) {
    DBSyncState state={0}; UInt32 mask=1,priority=1;
    UInt32 sequence=DBSyncSend(&state,&mask,&priority,10);
    mask|=2; priority|=4;
    assert(DBSyncSend(&state,&mask,&priority,11)==0);
    assert(mask==2 && priority==4);
    assert(DBSyncAcknowledge(&state,&mask,&priority,sequence,1));
    assert(mask==(1|2) && priority==(1|4));
}

static void test_delayed_reply(void) {
    DBSyncState state={0}; UInt32 mask=1,priority=1;
    UInt32 first=DBSyncSend(&state,&mask,&priority,0);
    assert(!DBSyncUpdate(&state,&mask,&priority,99,100,true));
    assert(DBSyncUpdate(&state,&mask,&priority,100,100,true));
    assert(mask==1);
    UInt32 second=DBSyncSend(&state,&mask,&priority,100);
    assert(!DBSyncAcknowledge(&state,&mask,&priority,first,1));
    assert(mask==0 && state.PendingMask==1);
    assert(DBSyncAcknowledge(&state,&mask,&priority,second,0));
    assert(mask==0 && state.PendingMask==0);
}

static void test_reconnect(void) {
    DBSyncState state={0}; UInt32 mask=8|16,priority=2;
    UInt32 first=DBSyncSend(&state,&mask,&priority,10);
    mask|=32;
    assert(DBSyncUpdate(&state,&mask,&priority,11,100,false));
    assert(mask==(8|16|32) && priority==2);
    assert(!DBSyncUpdate(&state,&mask,&priority,12,100,false));
    UInt32 second=DBSyncSend(&state,&mask,&priority,50);
    assert(second!=first);
    assert(!DBSyncAcknowledge(&state,&mask,&priority,first,0));
    assert(DBSyncAcknowledge(&state,&mask,&priority,second,0));
    assert(mask==0 && state.PendingMask==0);
}

static void test_data_length(void) {
    Int32 blocks[]={116,1414,15364,1284,1188,164,640}; Int32 length=-1;
    assert(DBSyncGetDataLength(0,blocks,7,&length) && length==0);
    assert(DBSyncGetDataLength(1|4,blocks,7,&length) && length==116+15364);
    assert(DBSyncGetDataLength(0x7F,blocks,7,&length) && length==20170);
    assert(!DBSyncGetDataLength(1<<7,blocks,7,&length));
    assert(!DBSyncGetDataLength(0x80000001u,blocks,7,&length));
}

int main(int argc, char **argv) {
    if (argc < 2 || strcmp(argv[1], "state") == 0) test_state();
    if (argc < 2 || strcmp(argv[1], "success") == 0) test_success();
    if (argc < 2 || strcmp(argv[1], "failure") == 0) test_failure();
    if (argc < 2 || strcmp(argv[1], "pending") == 0) test_changes_while_pending();
    if (argc < 2 || strcmp(argv[1], "delayed") == 0) test_delayed_reply();
    if (argc < 2 || strcmp(argv[1], "reconnect") == 0) test_reconnect();
    if (argc < 2 || strcmp(argv[1], "length") == 0) test_data_length();
    return 0;
}
