#include "RuntimeDataLib/RuntimeDataLib.h"
#include "CoreLib/Encryption.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>

Bool RTRuntimeDataContextLoadArchive(RTRuntimeDataContextRef context,Archive* archive);

int main(int argc,char** argv) {
    RTRuntimeDataContextRef context=RTRuntimeDataContextCreate();
    Archive archive;ArchiveLoadEmpty(&archive);
    if (argc==2) {
        UInt8* source=NULL;Int32 length=0;
        assert(EncryptionDecryptFile(argv[1],&source,&length));
        assert(RTRuntimeDataParseStellarForce(&archive,(CString)source,length));free(source);
        assert(RTRuntimeDataContextLoadArchive(context,&archive));
        assert(context->StellarCrystalColorCount==85 && context->StellarCrystalMaterialCount==5);
        assert(context->StellarCrystalOptionCount==850 && context->StellarJewelLevelCount==7);
        assert(context->StellarCrystalCraftCount==50 && context->StellarForceBuffCount==1);
        assert(context->StellarForceLimitCount==1 && context->StellarBuffSlotCount==15 && context->StellarBuffOptionCount==1053);
        assert(fabs(context->StellarCrystalOptionList[0].Value-0.5)<0.00001);
        assert(context->StellarForceLimitList[0].MaxLevel==250);
    } else {
        CString source="<stellar_Force><Crystal_Option><Crystal_Option CrystalGrade=\"0\" OptID=\"1\" OptLev=\"2\" "
            "ForceCode=\"113\" Value=\"1.12\" ValueType=\"1\" JewelGrade=\"2\"/></Crystal_Option>"
            "<Buff_Slot><Buff_Slot BuffSlotNum=\"0\" STForceLvSum=\"45\" SkillCost=\"20\" SlotCost=\"100\"/></Buff_Slot></stellar_force>";
        assert(RTRuntimeDataParseStellarForce(&archive,source,(Int32)strlen(source)));
        assert(RTRuntimeDataContextLoadArchive(context,&archive));
        assert(context->StellarCrystalOptionCount==1 && context->StellarBuffSlotCount==1);
        assert(fabs(context->StellarCrystalOptionList[0].Value-1.12)<0.00001);
        assert(context->StellarCrystalOptionList[0].OptionLevel==2);
        assert(context->StellarBuffSlotList[0].RequiredLevelSum==45 && context->StellarBuffSlotList[0].OpenCost==100);
        ArchiveUnload(&archive);ArchiveLoadEmpty(&archive);
        assert(!RTRuntimeDataParseStellarForce(&archive,"<other/>",8));
    }
    ArchiveUnload(&archive);RTRuntimeDataContextDestroy(context);
    puts("stellar force: decimal options, costs and explicit in-memory root repair: OK");return 0;
}
