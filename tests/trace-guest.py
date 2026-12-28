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
