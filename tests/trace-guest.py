#!/usr/bin/env python3
"""Add transient serial tracing only to the VM diagnostic checkout."""
from pathlib import Path
def insert(name, old, new):
    path = Path('src/core') / name
    data = path.read_text()
    assert old in data, old
    path.write_text(data.replace(old,new,1))
insert("mystrings.c","    if (!NewString) {\n        Print(L\"Error! Unable to allocate memory in MergeStrings()!\\n\");",
'''    static UINTN total_merges;
    ++total_merges;
    if (!NewString || (total_merges & (total_merges-1)) == 0)
        Print(L"MERGE count=%ld first=%ld second=%ld delta=%lx alloc=%lx\\\\n",total_merges,Length1,Length2,(UINTN)__builtin_return_address(0)-(UINTN)MergeStrings,(UINTN)NewString);
    if (!NewString) {'''.replace('\\\\n','\\n'))
insert("config.c",'Entry = AddStanzaEntries(&File, Volume, TokenList[1]);',
    'Print(L"DIAG manual entry %s\\n",TokenList[1]); Entry = AddStanzaEntries(&File, Volume, TokenList[1]); Print(L"DIAG manual entry returned\\n");')
insert("config.c",'SetLoaderDefaults(Entry, TokenList[1], CurrentVolume);',
    'Print(L"DIAG defaults %s\\n",TokenList[1]); SetLoaderDefaults(Entry, TokenList[1], CurrentVolume); Print(L"DIAG defaults returned\\n");')
insert("common_v2.c",'    wanted=*bytes;*bytes=0;',
    '    if(!(f->position%1048576))Print(L"DIAG V2 read offset=%ld length=%ld size=%ld\\n",f->position,*bytes,f->size);\n    wanted=*bytes;*bytes=0;')

insert("main.c","    if (BootV2MountVolumes())\n        ", '    MemCheck(L"before v2");\n    if (BootV2MountVolumes())\n        ')
insert("main.c","    ScanForBootloaders(FALSE);",'    MemCheck(L"before scan");\n    ScanForBootloaders(FALSE);\n    MemCheck(L"after scan");')
insert("main.c","VOID ", "VOID ")
insert("main.c",'#include "global.h"','#include "global.h"\nextern VOID MemCheck(CHAR16 *msg);')
insert("config.c",'    if (FileExists(SelfDir, FileName)) {','    Print(L"TRACE FileExists(%s)=%d\\n",FileName,(int)FileExists(SelfDir,FileName));\n    if (FileExists(SelfDir, FileName)) {')
insert("scan.c",'    HiddenTags = ReadHiddenTags(L"HiddenTags");','    extern VOID MemCheck(CHAR16 *msg);MemCheck(L"hidden");\n    HiddenTags = ReadHiddenTags(L"HiddenTags");')
insert("scan.c",'        switch(GlobalConfig.ScanFor[i]) {','        MemCheck(L"option");\n        switch(GlobalConfig.ScanFor[i]) {')
insert("common_v2_uefi_storage.c","static void *allocate(void *ctx, size_t bytes)",'''static UINTN allocated, freed, largest, total;
VOID MemCheck(CHAR16 *msg) {
    static unsigned char area[65536] __attribute__((aligned(8)));
    UINTN bytes=sizeof area, key=0, desc=0, avail=0;
    UINT32 version=0;
    EFI_STATUS status;
    VOID *p=NULL;
    status=boot_call5_wrapper(BS->GetMemoryMap,&bytes,(EFI_MEMORY_DESCRIPTOR *)area,&key,&desc,&version);
    if(status==EFI_SUCCESS&&desc>=sizeof(EFI_MEMORY_DESCRIPTOR))
        for(UINTN off=0;off+desc<=bytes;off+=desc){
            EFI_MEMORY_DESCRIPTOR *d=(EFI_MEMORY_DESCRIPTOR *)(area+off);
            if(d->Type==EfiConventionalMemory)avail+=d->NumberOfPages;
        }
    status=boot_call3_wrapper(BS->AllocatePool,EfiLoaderData,64,&p);
    Print(L"TRACE %s alloc=%ld freed=%ld largest=%ld total=%ld pages=%ld pool=%r p=%lx\\\\n",msg,allocated,freed,largest,total,avail,status,(UINTN)p);
    if(status==EFI_SUCCESS)FreePool(p);
}
static void *allocate(void *ctx, size_t bytes)'''.replace('\\\\n','\\n'))
insert("common_v2_uefi_storage.c","{ (void)ctx; return AllocatePool(bytes); }","{ (void)ctx; ++allocated; if(bytes>largest)largest=bytes;total+=bytes;return AllocatePool(bytes); }")
insert("common_v2_uefi_storage.c","{ (void)ctx; FreePool(p); }","{ (void)ctx; ++freed; FreePool(p); }")
